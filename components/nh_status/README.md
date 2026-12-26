# Read-only status seam

This isolated component is not wired into the firmware and includes no MQTT
transport. It has no publish or command APIs. Inputs must come only from the
two exact retained topics `night-heron/nexus/watchtower` and
`night-heron/sentinel/status`, over authenticated, certificate-verified MQTT
with hostname verification. It never opens a connection or subscribes.
`Adapter` defaults to unavailable; call
`set_transport(configured, connected)` and then `receive` with one exact topic
and a complete payload. It rejects topic/schema mismatches and invalid payloads.
The caller must serialize access, assemble fragmented messages, and copy any
snapshot needed beyond the next update. A disconnect preserves last-known data
but clears `current_connection`; removing configuration clears it.

The carousel must distinguish transport connectivity, per-topic availability,
and `current_connection`. Worker health and `Channel::reported` describe the
WATCHTOWER snapshot, not an indefinitely current value. Evaluate channel
`freshness(now, clock_trusted)` against a trustworthy Unix clock, and gate
current display on the topic's connection state. A missing channel is
unobserved. Aggregate nodes are separate and have no freshness or health.

Future transport integration requires authenticated MQTT over verified TLS,
hostname checking, and a broker ACL granting read access only to the two exact
topic constants. No credentials or insecure fallback belong in this component.
The target currently has no MQTT integration; adding a transport or wiring it
into the shared build requires separate work.

Host test (requires the cJSON development package):

```sh
g++ -std=c++11 -Wall -Wextra -Werror -I/usr/include/cjson \
  components/nh_status/status_adapter.cpp tests/nh_status/status_adapter_test.cpp \
  -lcjson -o /tmp/nh-status-test
/tmp/nh-status-test tests/nh_status/fixtures
```

Fixtures are from Night-Heron revision
`a301155ffa3436cfcfc23b6cf10eb012181bf98d`; the clock-uncertain case is
derived from its WATCHTOWER producer's `envelope` contract.
