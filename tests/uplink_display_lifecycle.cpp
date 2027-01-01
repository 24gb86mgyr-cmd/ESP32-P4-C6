// A2-01 / A2-02 host regression. No LVGL, no TLS, no radio.
// g++ -std=c++17 -Wall -Wextra -Werror -Isrc tests/uplink_display_lifecycle.cpp -o /tmp/uplink-lifecycle
#include "../src/nh_port/UplinkMirror.h"
#include "../src/nh_port/UplinkServerMailbox.h"
#include <cassert>
#include <cstring>
using namespace NHLink;
using namespace NHUplink;
constexpr uint64_t id = 42;

static void active(ServerMailbox& m) {
    uint32_t ip = 0;
    assert(m.request(1));
    assert(m.claim(ip) && ip == 1);
    assert(m.publishOffer(id, 123456));
    assert(m.acceptOffer(id));
    assert(m.approve(id));
    assert(m.readySent(id));
}

static Record line(char c) {
    Record row{};
    row.kind = RecordKind::Display;
    row.session = id;
    row.display.op = DisplayOp::Line;
    row.display.row = 1;
    row.display.length = 1;
    row.display.text[0] = c;
    return row;
}

int main() {
    // Queued display rows do not survive mirror revocation, and the session stays up.
    {
        ServerMailbox m;
        active(m);
        assert(m.pushDisplay(line('A')));
        assert(m.pushDisplay(line('B')));
        Record input{};
        input.kind = RecordKind::Input;
        input.session = id;
        input.event = {Kind::Text, 1, uint8_t('H')};
        assert(m.push(input));
        m.revokeDisplay();
        assert(m.snapshot().phase == ServerPhase::Active);
        assert(m.queued() == 1);
        Record got{};
        uint32_t epoch = 0;
        assert(!m.popDisplay(got, epoch));
        assert(m.pop(got) && got.kind == RecordKind::Input);
    }
    // A row already popped is not live after revocation, so the worker must not send it.
    {
        ServerMailbox m;
        active(m);
        assert(m.pushDisplay(line('Q')));
        Record got{};
        uint32_t epoch = 0;
        assert(m.popDisplay(got, epoch) && got.display.text[0] == 'Q');
        m.revokeDisplay();
        assert(!m.displayLive(epoch));
        assert(m.snapshot().phase == ServerPhase::Active);
    }
    // Close still invalidates a dequeued row, and a new session does not inherit it.
    {
        ServerMailbox m;
        active(m);
        assert(m.pushDisplay(line('S')));
        Record got{};
        uint32_t epoch = 0;
        assert(m.popDisplay(got, epoch));
        m.cancel();
        assert(!m.displayLive(epoch));
        assert(!m.popDisplay(got));
    }
    // Send claim rejects a revoked row, then accepts only a later row.
    {
        ServerMailbox m;
        active(m);
        assert(m.pushDisplay(line('A')));
        m.revokeDisplay();
        Record got{};
        assert(!m.claimForSend(got));
        assert(m.pushDisplay(line('B')));
        assert(m.claimForSend(got) && got.display.text[0] == 'B');
        assert(!m.hasDisplay());
    }
    // One worker writes a claimed row before it can write a Clear queued
    // during that write. The queue then yields Clear, then the new row.
    {
        ServerMailbox m;
        active(m);
        assert(m.pushDisplay(line('S')));
        Record inflight{};
        assert(m.claimForSend(inflight) && inflight.display.text[0] == 'S');
        m.revokeDisplay();
        Record clear = line('x');
        clear.display.op = DisplayOp::Clear;
        clear.display.row = 0;
        clear.display.length = 0;
        clear.display.text[0] = 0;
        assert(m.pushDisplay(clear));
        assert(m.pushDisplay(line('F')));
        Record got{};
        assert(m.claimForSend(got) && got.display.op == DisplayOp::Clear);
        assert(m.claimForSend(got) && got.display.text[0] == 'F');
        assert(!m.claimForSend(got));
    }
    // Disconnect kills a dequeued epoch. The next session does not revive it.
    {
        ServerMailbox m;
        active(m);
        assert(m.pushDisplay(line('S')));
        Record got{};
        uint32_t epoch = 0;
        assert(m.popDisplay(got, epoch));
        m.cancel();
        assert(!m.displayLive(epoch));
        m.workerClosed();
        assert(m.acknowledgeClosed());
        active(m);
        assert(!m.displayLive(epoch));
        assert(m.pushDisplay(line('N')));
        assert(m.claimForSend(got) && got.display.text[0] == 'N');
    }
    // Empty terminal capture clears output rows and leaves the status row.
    {
        Mirror mirror;
        mirror.authorize(true);
        Display out{};
        while (mirror.take(out)) {}
        assert(mirror.setStatus("MODULE 01 TERMINAL", 18));
        assert(mirror.take(out) && out.row == 0);
        assert(mirror.capture("HIZ> HELP\n", strlen("HIZ> HELP\n")));
        assert(mirror.take(out) && out.row == 1);
        assert(mirror.capture(nullptr, 0));
        bool saw = false;
        while (mirror.take(out)) {
            assert(out.row != 0);
            if (out.row == 1) { saw = true; assert(out.length == 0); }
        }
        assert(saw);
        const char* status = nullptr;
        uint8_t n = 0;
        assert(mirror.rowText(0, status, n));
        assert(n == 18 && !strcmp(status, "MODULE 01 TERMINAL"));
        assert(!mirror.capture("", 0));
        assert(!mirror.capture(nullptr, 0));
    }
    puts("PASS display lifecycle: revocation, dequeued drop, empty terminal clear");
    return 0;
}
