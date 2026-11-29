#include "ac/driver.hpp"

#include <utility>

namespace ac {

std::string to_string(DriverKind kind) {
    switch (kind) {
    case DriverKind::Console: return "console";
    case DriverKind::Desktop: return "desktop";
    case DriverKind::Vision: return "vision";
    case DriverKind::Cli: return "cli";
    case DriverKind::Mock: return "mock";
    }
    return "unknown";
}

bool driver_kind_from_string(const std::string& text, DriverKind& kind) {
    if (text == "console") kind = DriverKind::Console;
    else if (text == "desktop") kind = DriverKind::Desktop;
    else if (text == "vision") kind = DriverKind::Vision;
    else if (text == "cli") kind = DriverKind::Cli;
    else if (text == "mock") kind = DriverKind::Mock;
    else return false;
    return true;
}

std::string DriverProbe::text() const {
    switch (status) {
    case Status::Available: return "available";
    case Status::Degraded: return "degraded";
    case Status::Unavailable: return "unavailable";
    }
    return "unavailable";
}

Json DriverAttempt::to_json() const {
    Json out = Json::object();
    out["driver"] = driver;
    out["kind"] = kind;
    if (!locator.empty()) out["locator"] = locator;
    out["status"] = status;
    if (!message.empty()) out["message"] = message;
    out["confidence"] = confidence;
    out["durationMs"] = durationMs;
    if (!screenshotHash.empty()) out["screenshotHash"] = screenshotHash;
    return out;
}

Json DriverResult::to_json() const {
    Json out = Json::object();
    out["ok"] = ok;
    out["message"] = message;
    out["outputs"] = outputs;
    out["confidence"] = confidence;
    if (!sessionId.empty()) out["sessionId"] = sessionId;
    if (!state.empty()) out["state"] = state;
    if (!error.code.empty()) out["error"] = error.to_json();
    Json attempt_list = Json::array();
    for (const auto& attempt : attempts) attempt_list.push(attempt.to_json());
    out["attempts"] = std::move(attempt_list);
    return out;
}

void DriverRegistry::add(std::unique_ptr<IDriver> driver) {
    if (!driver) return;
    drivers_.push_back(std::move(driver));
}

IDriver* DriverRegistry::find(const std::string& id) const {
    for (const auto& driver : drivers_) {
        if (driver->id() == id) return driver.get();
    }
    return nullptr;
}

DriverProbe DriverRegistry::probe(const std::string& id, const AppProfile* app) const {
    IDriver* driver = find(id);
    if (!driver) return DriverProbe{DriverProbe::Status::Unavailable, "driver not registered"};
    return driver->probe(app);
}

std::vector<IDriver*> DriverRegistry::all() const {
    std::vector<IDriver*> out;
    out.reserve(drivers_.size());
    for (const auto& driver : drivers_) out.push_back(driver.get());
    return out;
}

}  // namespace ac
