// SPDX-License-Identifier: MIT
// Production NH dispatch order, shared by nhPortCommand() and the host tests.
// Each command reaches exactly one owner; the first owner that accepts it stops
// the chain. Owners are injected so Arduino/Wi-Fi/FreeRTOS stay in NhPort.cpp.
#pragma once
#include "NhCore.h"
#include "NhSharedDict.h"
#include <cstring>

namespace NHP4 {
enum class Owner { Unknown, Netinfo, Core, Forecast, Bridge };

template <class Netinfo, class MetricsFor, class Forecast, class Bridge>
Owner dispatch(Core &core, const char *cmd, Reply &out, Netinfo netinfo,
               MetricsFor metricsFor, Forecast forecast, Bridge bridge) {
    if (!strcmp(cmd, "NH NETINFO")) { netinfo(); return Owner::Netinfo; }
    if (core.execute(cmd, metricsFor(cmd), out)) return Owner::Core;
    if (forecast(cmd, out)) return Owner::Forecast;
    if (bridge(cmd, out)) return Owner::Bridge;
    out.add("ERR unknown NH command; use NH HELP\n");
    return Owner::Unknown;
}
}
