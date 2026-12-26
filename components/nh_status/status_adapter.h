#pragma once

#include <cstddef>
#include <map>
#include <string>

namespace nh_status {

extern const char WATCHTOWER_TOPIC[];
extern const char AGGREGATE_TOPIC[];

enum class Freshness { Unavailable, Fresh, Stale, ClockUncertain };
enum class Result { Accepted, Unavailable, UnknownTopic, InvalidPayload };

struct Channel {
    Freshness reported = Freshness::Unavailable;
    double received_at = -1;
    double fresh_for_s = -1;
    std::string firmware;
    std::string profile;

    // Freshness is evaluated against a trusted wall clock, not MQTT receipt time.
    Freshness freshness(double now, bool clock_trusted) const;
};

struct Node {
    std::string state = "unobserved";
    std::map<std::string, Channel> channels;
};

struct Worker {
    std::string phase;
    std::string error;
    bool health_reported = false;
    bool healthy = false;
    double age_s = -1;
};

struct Watchtower {
    bool available = false;
    bool current_connection = false;
    bool service_reported = false;
    bool health_reported = false;
    bool healthy = false;
    std::string version;
    double generated_at = -1;
    std::map<std::string, Node> nodes;
    std::map<std::string, Worker> workers;
};

struct AggregateNode {
    bool observed = false;
    std::string firmware;
    std::string profile;
};

struct Aggregate {
    bool available = false;
    bool current_connection = false;
    std::map<std::string, AggregateNode> nodes;
};

class Adapter {
public:
    void set_transport(bool configured, bool connected);
    Result receive(const char *topic, const char *payload, size_t length);
    const Watchtower &watchtower() const { return watchtower_; }
    const Aggregate &aggregate() const { return aggregate_; }
    bool connected() const { return configured_ && connected_; }

private:
    bool configured_ = false;
    bool connected_ = false;
    Watchtower watchtower_;
    Aggregate aggregate_;
};

}  // namespace nh_status
