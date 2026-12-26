#include "status_adapter.h"

#include <cmath>
#include <cstring>
#include <memory>
#include <string>

#include "cJSON.h"

namespace nh_status {
const char WATCHTOWER_TOPIC[] = "night-heron/nexus/watchtower";
const char AGGREGATE_TOPIC[] = "night-heron/sentinel/status";

namespace {
using Json = std::unique_ptr<cJSON, decltype(&cJSON_Delete)>;

const cJSON *item(const cJSON *obj, const char *name) {
    return cJSON_GetObjectItemCaseSensitive(obj, name);
}

std::string text(const cJSON *obj, const char *name) {
    const cJSON *v = item(obj, name);
    return cJSON_IsString(v) ? v->valuestring : "";
}

double number(const cJSON *obj, const char *name) {
    const cJSON *v = item(obj, name);
    return cJSON_IsNumber(v) && std::isfinite(v->valuedouble) && v->valuedouble >= 0
        ? v->valuedouble : -1;
}

Freshness parse_freshness(const std::string &value) {
    if (value == "fresh") return Freshness::Fresh;
    if (value == "stale") return Freshness::Stale;
    if (value == "clock_uncertain") return Freshness::ClockUncertain;
    return Freshness::Unavailable;
}

bool parse_watchtower(const cJSON *root, Watchtower &out) {
    const cJSON *nodes = item(root, "nodes");
    if (!cJSON_IsObject(nodes)) return false;
    out.available = true;
    out.current_connection = true;
    out.generated_at = number(root, "generated_at");
    out.service_reported = text(root, "service") == "nexus";
    if (out.service_reported) {
        out.version = text(root, "version");
        const cJSON *ok = item(root, "ok");
        out.health_reported = cJSON_IsBool(ok);
        out.healthy = cJSON_IsTrue(ok);
    }
    const cJSON *workers = item(root, "workers");
    if (workers && !cJSON_IsObject(workers)) return false;
    const cJSON *worker = nullptr;
    cJSON_ArrayForEach(worker, workers) {
        if (!worker->string || !cJSON_IsObject(worker)) return false;
        Worker w;
        w.phase = text(worker, "phase");
        w.error = text(worker, "error");
        w.age_s = number(worker, "age_s");
        const cJSON *healthy = item(worker, "healthy");
        w.health_reported = cJSON_IsBool(healthy);
        w.healthy = cJSON_IsTrue(healthy);
        out.workers[worker->string] = w;
    }
    const cJSON *node = nullptr;
    cJSON_ArrayForEach(node, nodes) {
        if (!node->string || !cJSON_IsObject(node)) return false;
        const cJSON *channels = item(node, "channels");
        if (!cJSON_IsObject(channels)) return false;
        Node n;
        const std::string state = text(node, "state");
        if (state == "observed" && channels->child) n.state = state;
        const cJSON *channel = nullptr;
        cJSON_ArrayForEach(channel, channels) {
            if (!channel->string || !cJSON_IsObject(channel)) return false;
            Channel c;
            c.reported = parse_freshness(text(channel, "freshness"));
            c.received_at = number(channel, "received_at");
            c.fresh_for_s = number(channel, "fresh_for_s");
            const cJSON *data = item(channel, "data");
            if (cJSON_IsObject(data)) {
                c.firmware = text(data, "firmware");
                c.profile = text(data, "profile");
            }
            n.channels[channel->string] = c;
        }
        out.nodes[node->string] = n;
    }
    return true;
}

bool parse_aggregate(const cJSON *root, Aggregate &out) {
    const cJSON *nodes = item(root, "nodes");
    if (!cJSON_IsObject(nodes)) return false;
    out.available = true;
    out.current_connection = true;
    const cJSON *node = nullptr;
    cJSON_ArrayForEach(node, nodes) {
        if (!node->string || !cJSON_IsObject(node)) return false;
        AggregateNode n;
        n.observed = number(node, "observed_at") >= 0;
        n.firmware = text(node, "fw");
        n.profile = text(node, "profile");
        out.nodes[node->string] = n;
    }
    return true;
}
}  // namespace

Freshness Channel::freshness(double now, bool clock_trusted) const {
    if (reported == Freshness::Unavailable) return reported;
    if (!clock_trusted || !std::isfinite(now) || now < 0 ||
        received_at < 0 || fresh_for_s < 0 || received_at > now + 5)
        return Freshness::ClockUncertain;
    if (reported == Freshness::ClockUncertain) return reported;
    if (reported == Freshness::Stale || now - received_at > fresh_for_s)
        return Freshness::Stale;
    return Freshness::Fresh;
}

void Adapter::set_transport(bool configured, bool connected) {
    if (!configured) {
        watchtower_ = Watchtower{};
        aggregate_ = Aggregate{};
    } else if (!configured_ || !connected_ || !connected) {
        watchtower_.current_connection = false;
        aggregate_.current_connection = false;
    }
    configured_ = configured;
    connected_ = configured && connected;
}

Result Adapter::receive(const char *topic, const char *payload, size_t length) {
    if (!topic) return Result::UnknownTopic;
    const bool watchtower = std::strcmp(topic, WATCHTOWER_TOPIC) == 0;
    const bool aggregate = std::strcmp(topic, AGGREGATE_TOPIC) == 0;
    if (!watchtower && !aggregate) return Result::UnknownTopic;
    if (!connected()) return Result::Unavailable;
    if (watchtower) watchtower_ = Watchtower{};
    else aggregate_ = Aggregate{};
    if (!payload || !length || length > 65536 || std::memchr(payload, '\0', length))
        return Result::InvalidPayload;
    std::string input(payload, length);
    const char *end = nullptr;
    Json root(cJSON_ParseWithLengthOpts(input.c_str(), input.size() + 1, &end, true), cJSON_Delete);
    if (!root || !cJSON_IsObject(root.get())) return Result::InvalidPayload;
    const std::string schema = text(root.get(), "schema");
    if (watchtower && schema == "NH-WATCHTOWER-1") {
        Watchtower parsed;
        if (!parse_watchtower(root.get(), parsed)) return Result::InvalidPayload;
        watchtower_ = std::move(parsed);
        return Result::Accepted;
    }
    if (aggregate && schema == "NH-STATUS-AGGREGATE-1") {
        Aggregate parsed;
        if (!parse_aggregate(root.get(), parsed)) return Result::InvalidPayload;
        aggregate_ = std::move(parsed);
        return Result::Accepted;
    }
    return Result::InvalidPayload;
}
}  // namespace nh_status
