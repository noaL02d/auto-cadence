#pragma once

#include <memory>
#include <string>
#include <vector>

#include "ac/driver.hpp"
#include "ac/model.hpp"
#include "ac/session.hpp"

namespace ac {

// An app runtime implements capabilities that need more than a single driver
// action (for example: compile a router strategy, run a process, parse results).
class AppRuntime {
public:
    virtual ~AppRuntime() = default;
    virtual std::string app() const = 0;
    virtual bool handles(const std::string& capability_id) const = 0;
    virtual DriverResult execute(const Capability& capability, const AppProfile* app,
                                 const DriverRequest& request, DriverRegistry& drivers,
                                 SessionManager& sessions) = 0;
};

class AppRuntimeRegistry {
public:
    void add(std::unique_ptr<AppRuntime> runtime);
    AppRuntime* find(const std::string& app) const;
    std::vector<AppRuntime*> all() const;

private:
    std::vector<std::unique_ptr<AppRuntime>> runtimes_;
};

AppRuntimeRegistry make_default_runtimes();

}  // namespace ac
