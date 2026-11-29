#include "ac/driver_chain.hpp"

#include <algorithm>

namespace ac {

bool DriverChain::has_usable() const {
    for (const auto& entry : entries) {
        if (entry.probe.usable()) return true;
    }
    return false;
}

DriverChain resolve_driver_chain(const Capability& capability, const AppProfile* app,
                                 const DriverRegistry& drivers, bool mock_only) {
    DriverChain chain;
    std::vector<CapabilityDriverSpec> specs = capability.drivers;
    std::stable_sort(specs.begin(), specs.end(),
                     [](const CapabilityDriverSpec& a, const CapabilityDriverSpec& b) {
                         return a.priority < b.priority;
                     });

    bool selected_available = false;
    for (const auto& spec : specs) {
        if (mock_only && spec.kind != "mock") continue;
        ChainEntry entry;
        entry.spec = spec;
        entry.driver = drivers.find(spec.id);
        if (!entry.driver) {
            entry.probe = DriverProbe{DriverProbe::Status::Unavailable, "driver not registered"};
        } else {
            entry.probe = entry.driver->probe(app);
        }
        if (spec.kind == "mock" && !mock_only) {
            // Mock is a contract-test double, never a silent production fallback.
            chain.entries.push_back(std::move(entry));
            chain.warnings.push_back("mock driver is available only when --mock is set");
            continue;
        }
        if (entry.probe.status == DriverProbe::Status::Available && !selected_available) {
            chain.selected = spec.id;
            selected_available = true;
        } else if (chain.selected.empty() &&
                   entry.probe.status == DriverProbe::Status::Degraded) {
            chain.selected = spec.id;
        }
        if (!entry.probe.usable()) {
            chain.warnings.push_back("driver " + spec.id + " unavailable: " + entry.probe.detail);
        } else if (entry.probe.status == DriverProbe::Status::Degraded) {
            chain.warnings.push_back("driver " + spec.id + " degraded: " + entry.probe.detail);
        }
        chain.entries.push_back(std::move(entry));
    }
    if (chain.entries.empty()) {
        chain.warnings.push_back(mock_only ? "capability has no mock driver"
                                           : "capability has no drivers");
    } else if (chain.selected.empty()) {
        chain.warnings.push_back("no usable driver for capability " + capability.id);
    }
    return chain;
}

}  // namespace ac
