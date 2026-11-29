#pragma once

#include <string>
#include <vector>

#include "ac/driver.hpp"
#include "ac/model.hpp"

namespace ac {

struct ChainEntry {
    CapabilityDriverSpec spec;
    IDriver* driver = nullptr;
    DriverProbe probe;
};

struct DriverChain {
    std::vector<ChainEntry> entries;
    std::string selected;
    std::vector<std::string> warnings;

    bool has_usable() const;
};

// Resolve candidate drivers by priority and probe only (no side effects).
DriverChain resolve_driver_chain(const Capability& capability, const AppProfile* app,
                                 const DriverRegistry& drivers, bool mock_only);

}  // namespace ac
