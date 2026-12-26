#include "../../components/nh_status/status_adapter.h"

#include <cassert>
#include <fstream>
#include <iterator>
#include <string>

using namespace nh_status;

static std::string read(const std::string &path) {
    std::ifstream in(path.c_str(), std::ios::binary);
    assert(in);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

static Result send(Adapter &a, const char *topic, const std::string &data) {
    return a.receive(topic, data.data(), data.size());
}

int main(int argc, char **argv) {
    assert(argc == 2);
    const std::string dir = argv[1];
    const std::string fresh = read(dir + "/watchtower_fresh.json");
    const std::string stale = read(dir + "/watchtower_stale.json");
    const std::string uncertain = read(dir + "/watchtower_clock_uncertain.json");
    const std::string unavailable = read(dir + "/watchtower_unavailable.json");
    const std::string aggregate = read(dir + "/status_aggregate.json");
    Adapter a;
    assert(!a.connected() && !a.watchtower().available && !a.aggregate().available);
    assert(send(a, WATCHTOWER_TOPIC, fresh) == Result::Unavailable);
    a.set_transport(true, true);
    assert(send(a, WATCHTOWER_TOPIC, fresh) == Result::Accepted);
    assert(a.watchtower().service_reported && a.watchtower().healthy);
    assert(a.watchtower().workers.at("snapshot").health_reported);
    assert(a.watchtower().workers.at("snapshot").healthy);
    const Channel &c = a.watchtower().nodes.at("sentinel").channels.at("mesh_tcp");
    assert(c.reported == Freshness::Fresh && c.firmware == "v7.1.1");
    assert(c.freshness(1700000001, true) == Freshness::Fresh);
    assert(c.freshness(1700000121, true) == Freshness::Stale);
    assert(c.freshness(1700000001, false) == Freshness::ClockUncertain);
    assert(c.freshness(1699999990, true) == Freshness::ClockUncertain);
    assert(send(a, AGGREGATE_TOPIC, aggregate) == Result::Accepted);
    assert(a.aggregate().nodes.at("sentinel").observed);
    assert(a.aggregate().nodes.at("sentinel").firmware == "v7.1.1");
    assert(a.watchtower().workers.at("snapshot").healthy);
    assert(a.watchtower().nodes.at("sentinel").channels.at("mesh_tcp").reported == Freshness::Fresh);
    assert(send(a, WATCHTOWER_TOPIC, stale) == Result::Accepted);
    assert(a.watchtower().nodes.at("sentinel").channels.at("mesh_tcp").freshness(1700000100, true) == Freshness::Stale);
    assert(send(a, WATCHTOWER_TOPIC, uncertain) == Result::Accepted);
    assert(a.watchtower().nodes.at("sentinel").channels.at("mesh_tcp").freshness(1700000000, true) == Freshness::ClockUncertain);
    assert(send(a, WATCHTOWER_TOPIC, R"({"schema":"NH-WATCHTOWER-1","nodes":{"x":{"state":"observed","channels":{"mesh_tcp":{}}}}})") == Result::Accepted);
    assert(a.watchtower().nodes.at("x").channels.at("mesh_tcp").freshness(1700000000, true) == Freshness::Unavailable);
    assert(send(a, WATCHTOWER_TOPIC, unavailable) == Result::Accepted);
    assert(a.watchtower().nodes.at("sentinel").state == "unobserved");
    assert(a.watchtower().nodes.at("sentinel").channels.empty());
    assert(send(a, AGGREGATE_TOPIC, R"({"schema":"NH-STATUS-AGGREGATE-1","nodes":{"x":{"last_transport_error":{"at":1}}}})") == Result::Accepted);
    assert(!a.aggregate().nodes.at("x").observed);
    assert(send(a, WATCHTOWER_TOPIC, R"({"schema":"UNKNOWN","nodes":{}})") == Result::InvalidPayload);
    assert(!a.watchtower().available && a.aggregate().available);
    assert(send(a, WATCHTOWER_TOPIC, "{") == Result::InvalidPayload);
    assert(send(a, WATCHTOWER_TOPIC, aggregate) == Result::InvalidPayload);
    assert(send(a, WATCHTOWER_TOPIC, fresh + " garbage") == Result::InvalidPayload);
    assert(send(a, WATCHTOWER_TOPIC, fresh + std::string("\0", 1)) == Result::InvalidPayload);
    assert(send(a, WATCHTOWER_TOPIC, std::string(65537, 'x')) == Result::InvalidPayload);
    assert(send(a, WATCHTOWER_TOPIC, R"({"schema":"NH-WATCHTOWER-1","nodes":{"x":{}}})") == Result::InvalidPayload);
    assert(send(a, WATCHTOWER_TOPIC, fresh) == Result::Accepted);
    assert(send(a, "night-heron/sentinel/command", fresh) == Result::UnknownTopic);
    assert(a.watchtower().available);
    a.set_transport(true, false);
    assert(!a.connected() && a.watchtower().available && !a.watchtower().current_connection);
    a.set_transport(true, true);
    assert(!a.watchtower().current_connection);
    assert(send(a, WATCHTOWER_TOPIC, fresh) == Result::Accepted);
    a.set_transport(false, false);
    assert(!a.watchtower().available && !a.aggregate().available);
}
