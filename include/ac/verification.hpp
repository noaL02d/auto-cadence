#pragma once

#include <functional>

#include "ac/driver.hpp"

namespace ac {

class AgentClient;

struct VerificationCase {
    fs::path file;
    std::string id;
    std::vector<std::string> checks;
    Json data;
};

VerificationCase load_verification_case(const fs::path& file);
fs::path pack_file(const fs::path& root, const std::string& name);
Json load_verification_recipe(const Capability& capability);
bool is_verification(const Capability& capability);
bool rejected_verdict(const Json& outputs);
class DesktopLease {
public:
    explicit DesktopLease(int timeout_ms);
    ~DesktopLease();
    DesktopLease(const DesktopLease&) = delete;
    DesktopLease& operator=(const DesktopLease&) = delete;
private:
    void* mutex_ = nullptr;
};
Json assess_verification(const Json& metrics, const Json& limits);
Json parse_verification_metrics(const fs::path& file, const Json& mapping);
DriverResult execute_verification(const DriverRequest& request, AgentClient* agent);

// The GUI process runner is injected so its failure paths can be tested without Cadence.
using DesktopCall = std::function<Json(const std::string&, const Json&, int, Error*)>;
Json execute_desktop_recipe(const DesktopCall& call, const Json& recipe, const AppProfile& app,
                            const Json& values, const fs::path& output, int timeout_ms,
                            DriverResult& result, const LocatorStore* locators = nullptr);

}  // namespace ac
