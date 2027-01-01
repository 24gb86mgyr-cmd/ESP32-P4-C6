#pragma once
#include "LinkWire.h"
#include <mutex>

namespace NHUplink {
// One connection, one worker, one foreground owner. No I/O or endpoint call
// under lock. Closed is acknowledged only after the worker disposed of TLS.
enum class ServerPhase : uint8_t {
    Idle, Requested, Authenticating, Offered, Pending, Approved, Active, Closing, Closed
};
struct ServerSnapshot {
    ServerPhase phase = ServerPhase::Idle;
    uint64_t session = 0;
    uint32_t comparison = 0;
    uint32_t address = 0; // IPv4 in network byte order
};
class ServerMailbox {
    static constexpr unsigned Capacity = 16;
    mutable std::mutex lock_;
    ServerSnapshot state_{};
    NHLink::Record ring_[Capacity]{};
    unsigned head_=0, count_=0;
    // Outbound mirror rows are advisory and bounded; the oldest is replaced
    // when the worker cannot keep up. They never carry input authority.
    static constexpr unsigned DisplayCapacity = 8;
    NHLink::Display out_[DisplayCapacity]{};
    unsigned outHead_=0, outCount_=0;
    uint32_t displayEpoch_=1;
    void bumpDisplayLocked() {
        if (++displayEpoch_==0) ++displayEpoch_;
    }
    void clearDisplayLocked() {
        for (auto &row:out_) row=NHLink::Display{};
        outHead_=outCount_=0;
        bumpDisplayLocked();
    }
    void clearQueue() {
        for (auto &record:ring_) record=NHLink::Record{};
        head_=count_=0;
        clearDisplayLocked();
    }
    void closeLocked() {
        clearQueue();
        if (state_.phase!=ServerPhase::Idle && state_.phase!=ServerPhase::Closed)
            state_.phase=ServerPhase::Closing;
    }
public:
    ServerSnapshot snapshot() const {
        std::lock_guard<std::mutex> g(lock_); return state_;
    }
    bool request(uint32_t address) {
        std::lock_guard<std::mutex> g(lock_);
        if (!address || state_.phase!=ServerPhase::Idle) return false;
        state_={ServerPhase::Requested,0,0,address};
        return true;
    }
    bool claim(uint32_t &address) {
        std::lock_guard<std::mutex> g(lock_);
        if (state_.phase!=ServerPhase::Requested) return false;
        address=state_.address;state_.phase=ServerPhase::Authenticating;return true;
    }
    bool publishOffer(uint64_t id,uint32_t comparison) {
        std::lock_guard<std::mutex> g(lock_);
        if (state_.phase!=ServerPhase::Authenticating || !id || comparison>999999) return false;
        state_.session=id;state_.comparison=comparison;state_.phase=ServerPhase::Offered;
        return true;
    }
    bool acceptOffer(uint64_t id) {
        std::lock_guard<std::mutex> g(lock_);
        if (!id || id!=state_.session || state_.phase!=ServerPhase::Offered) return false;
        state_.phase=ServerPhase::Pending;return true;
    }
    bool approve(uint64_t id) {
        std::lock_guard<std::mutex> g(lock_);
        if (!id || id!=state_.session || state_.phase!=ServerPhase::Pending) return false;
        state_.phase=ServerPhase::Approved;return true;
    }
    bool readySent(uint64_t id) {
        std::lock_guard<std::mutex> g(lock_);
        if (!id || id!=state_.session || state_.phase!=ServerPhase::Approved) return false;
        state_.phase=ServerPhase::Active;return true;
    }
    bool pushBatch(const NHLink::Record *records, unsigned n) {
        std::lock_guard<std::mutex> g(lock_);
        if (state_.phase!=ServerPhase::Active || !records || n>Capacity-count_) {
            closeLocked();return false;
        }
        for(unsigned i=0;i<n;++i) {
            const auto &r=records[i];
            if(r.session!=state_.session || !NHLink::validRecord(r) ||
               !NHLink::from(r.kind,NHLink::Sender::ADV) || r.kind==NHLink::RecordKind::End) {
                closeLocked();return false;
            }
        }
        for(unsigned i=0;i<n;++i) {
            ring_[(head_+count_)%Capacity]=records[i];++count_;
        }
        return true;
    }
    bool push(const NHLink::Record &r) { return pushBatch(&r,1); }
    bool pushDisplay(const NHLink::Record &r) {
        std::lock_guard<std::mutex> g(lock_);
        if (state_.phase!=ServerPhase::Active || r.kind!=NHLink::RecordKind::Display ||
            r.session!=state_.session || !NHLink::validRecord(r) ||
            !NHLink::from(r.kind,NHLink::Sender::P4)) return false;
        if (outCount_==DisplayCapacity) {
            out_[outHead_]=NHLink::Display{};outHead_=(outHead_+1)%DisplayCapacity;--outCount_;
        }
        out_[(outHead_+outCount_)%DisplayCapacity]=r.display;++outCount_;
        return true;
    }
    // Drop queued mirror rows without closing the session or the input ring.
    // The epoch invalidates a row already popped but not yet sent.
    void revokeDisplay() {
        std::lock_guard<std::mutex> g(lock_);
        if (state_.phase!=ServerPhase::Active) return;
        clearDisplayLocked();
    }
    bool displayLive(uint32_t epoch) const {
        std::lock_guard<std::mutex> g(lock_);
        return state_.phase==ServerPhase::Active && epoch==displayEpoch_;
    }
    bool hasDisplay() const {
        std::lock_guard<std::mutex> g(lock_);
        return state_.phase==ServerPhase::Active && outCount_>0;
    }
    // Pop one row and accept it only if revocation has not moved the epoch.
    // A rejected row is discarded. The caller must not transmit it.
    bool claimForSend(NHLink::Record &r) {
        uint32_t epoch=0;
        if (!popDisplay(r, epoch)) return false;
        if (!displayLive(epoch)) { r=NHLink::Record{}; return false; }
        return true;
    }
    bool popDisplay(NHLink::Record &r, uint32_t &epoch) {
        std::lock_guard<std::mutex> g(lock_);
        if (state_.phase!=ServerPhase::Active || !outCount_) return false;
        r=NHLink::Record{};r.kind=NHLink::RecordKind::Display;r.session=state_.session;
        r.display=out_[outHead_];out_[outHead_]=NHLink::Display{};
        outHead_=(outHead_+1)%DisplayCapacity;--outCount_;
        epoch=displayEpoch_;
        return true;
    }
    // Inbound input waiting for the foreground. The worker uses this to keep
    // mirror egress subordinate to keyboard traffic.
    unsigned queued() const {
        std::lock_guard<std::mutex> g(lock_);
        return state_.phase==ServerPhase::Active ? count_ : 0;
    }
    // Worker-only drain; the foreground never blocks on outbound mirror rows.
    bool popDisplay(NHLink::Record &r) {
        return claimForSend(r);
    }
    bool pop(NHLink::Record &r) {
        std::lock_guard<std::mutex> g(lock_);
        // Fault/END/overflow always invalidates pending records before pop.
        if (state_.phase!=ServerPhase::Active || !count_) return false;
        r=ring_[head_];ring_[head_]=NHLink::Record{};
        head_=(head_+1)%Capacity;--count_;return true;
    }
    void cancel() {
        std::lock_guard<std::mutex> g(lock_);closeLocked();
    }
    // Worker-only; called after closing every fd and freeing TLS context.
    void workerClosed() {
        std::lock_guard<std::mutex> g(lock_);
        if (state_.phase==ServerPhase::Idle) return;
        clearQueue();state_.phase=ServerPhase::Closed;
    }
    bool acknowledgeClosed() {
        std::lock_guard<std::mutex> g(lock_);
        if (state_.phase!=ServerPhase::Closed) return false;
        state_=ServerSnapshot{};return true;
    }
};
}
