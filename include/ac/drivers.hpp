#pragma once

#include <filesystem>

#include "ac/agent_client.hpp"
#include "ac/driver.hpp"

namespace ac {

class MockDriver final : public IDriver {
public:
    std::string id() const override { return "mock"; }
    DriverKind kind() const override { return DriverKind::Mock; }
    DriverProbe probe(const AppProfile* app) override;
    DriverResult execute(const DriverRequest& request) override;
    Json health(const AppProfile* app) override;
};

class CliDriver final : public IDriver {
public:
    std::string id() const override { return "cli"; }
    DriverKind kind() const override { return DriverKind::Cli; }
    DriverProbe probe(const AppProfile* app) override;
    DriverResult execute(const DriverRequest& request) override;
    Json health(const AppProfile* app) override;
};

class DesktopDriver final : public IDriver {
public:
    explicit DesktopDriver(AgentClient client) : client_(std::move(client)) {}
    std::string id() const override { return "desktop"; }
    DriverKind kind() const override { return DriverKind::Desktop; }
    DriverProbe probe(const AppProfile* app) override;
    DriverResult execute(const DriverRequest& request) override;
    Json health(const AppProfile* app) override;

private:
    AgentClient client_;
};

class ConsoleDriver final : public IDriver {
public:
    explicit ConsoleDriver(AgentClient client) : client_(std::move(client)) {}
    std::string id() const override { return "console"; }
    DriverKind kind() const override { return DriverKind::Console; }
    DriverProbe probe(const AppProfile* app) override;
    DriverResult execute(const DriverRequest& request) override;
    Json health(const AppProfile* app) override;

private:
    AgentClient client_;
};

class VisionDriver final : public IDriver {
public:
    std::string id() const override { return "vision"; }
    DriverKind kind() const override { return DriverKind::Vision; }
    DriverProbe probe(const AppProfile* app) override;
    DriverResult execute(const DriverRequest& request) override;
    Json health(const AppProfile* app) override;
};

DriverRegistry make_default_drivers(const std::filesystem::path& agentPath = {});

}  // namespace ac
