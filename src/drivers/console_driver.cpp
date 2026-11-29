#include "ac/drivers.hpp"

#include <memory>

namespace ac {

DriverProbe ConsoleDriver::probe(const AppProfile* app) {
#ifdef _WIN32
    if (!client_.available()) {
        return DriverProbe{DriverProbe::Status::Unavailable, "ac-agent.exe is not available"};
    }
    bool has_channel = false;
    if (app) {
        for (const auto& [name, enabled] : app->channels) {
            if (enabled) has_channel = true;
        }
    }
    if (!has_channel) {
        return DriverProbe{DriverProbe::Status::Unavailable, "app exposes no console channel"};
    }
    return DriverProbe{DriverProbe::Status::Degraded,
                       "console transport is a placeholder in this build; desktop fallback is preferred"};
#else
    (void)app;
    return DriverProbe{DriverProbe::Status::Unavailable, "console driver requires Windows"};
#endif
}

DriverResult ConsoleDriver::execute(const DriverRequest& request) {
    DriverResult result;
    result.error = Error{"console", "N001",
                         "console driver is not implemented in this build; use the desktop driver"};
    result.message = result.error.message;
    result.attempts.push_back(DriverAttempt{"console", "console", request.locator, "failed",
                                            result.message, 0.0, 0, ""});
    return result;
}

Json ConsoleDriver::health(const AppProfile* app) {
    Json out = Json::object();
    out["driver"] = "console";
    out["available"] = probe(app).usable();
    return out;
}

DriverProbe VisionDriver::probe(const AppProfile*) {
    return DriverProbe{DriverProbe::Status::Unavailable,
                       "vision driver is not built; enable the MaaFramework integration"};
}

DriverResult VisionDriver::execute(const DriverRequest& request) {
    DriverResult result;
    result.error = Error{"vision", "N002", "vision driver is not built"};
    result.message = result.error.message;
    result.attempts.push_back(DriverAttempt{"vision", "vision", request.locator, "failed",
                                            result.message, 0.0, 0, ""});
    return result;
}

Json VisionDriver::health(const AppProfile*) {
    Json out = Json::object();
    out["driver"] = "vision";
    out["available"] = false;
    return out;
}

DriverRegistry make_default_drivers(const std::filesystem::path& agentPath) {
    AgentClient client(agentPath);
    DriverRegistry registry;
    registry.add(std::make_unique<MockDriver>());
    registry.add(std::make_unique<CliDriver>());
    registry.add(std::make_unique<DesktopDriver>(client));
    registry.add(std::make_unique<ConsoleDriver>(client));
    registry.add(std::make_unique<VisionDriver>());
    return registry;
}

}  // namespace ac
