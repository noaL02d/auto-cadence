#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "ac/error.hpp"
#include "ac/json.hpp"
#include "ac/model.hpp"

namespace ac {

namespace fs = std::filesystem;

class LocatorStore;

enum class DriverKind { Console, Desktop, Vision, Cli, Mock };

std::string to_string(DriverKind kind);
bool driver_kind_from_string(const std::string& text, DriverKind& kind);

struct DriverProbe {
    enum class Status { Available, Degraded, Unavailable };
    Status status = Status::Unavailable;
    std::string detail;

    bool usable() const { return status != Status::Unavailable; }
    std::string text() const;
};

struct DriverRequest {
    std::string capabilityId;
    std::string app;
    std::string action;
    std::string locator;
    std::string sessionId;
    Json args = Json::object();
    Json with = Json::object();
    Json session = Json::object();
    const Capability* capability = nullptr;
    const AppProfile* appProfile = nullptr;
    const LocatorStore* locators = nullptr;
    fs::path runDir;
    fs::path artifactsDir;
    fs::path strategiesDir;
    int timeoutMs = 30000;
    bool mock = false;
};

struct DriverAttempt {
    std::string driver;
    std::string kind;
    std::string locator;
    std::string status;  // ok, failed, skipped
    std::string message;
    double confidence = 0.0;
    long long durationMs = 0;
    std::string screenshotHash;

    Json to_json() const;
};

struct DriverResult {
    bool ok = false;
    std::string message;
    Json outputs = Json::object();
    std::vector<DriverAttempt> attempts;
    double confidence = 1.0;
    std::string sessionId;
    std::string state;
    Error error;

    Json to_json() const;
};

class IDriver {
public:
    virtual ~IDriver() = default;
    virtual std::string id() const = 0;
    virtual DriverKind kind() const = 0;
    virtual DriverProbe probe(const AppProfile* app) = 0;
    virtual DriverResult execute(const DriverRequest& request) = 0;
    virtual Json health(const AppProfile* app) = 0;
};

class DriverRegistry {
public:
    void add(std::unique_ptr<IDriver> driver);
    IDriver* find(const std::string& id) const;
    DriverProbe probe(const std::string& id, const AppProfile* app) const;
    std::vector<IDriver*> all() const;
    bool empty() const { return drivers_.empty(); }

private:
    std::vector<std::unique_ptr<IDriver>> drivers_;
};

}  // namespace ac
