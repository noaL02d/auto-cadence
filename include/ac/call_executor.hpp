#pragma once

#include "ac/app_runtime.hpp"
#include "ac/driver.hpp"
#include "ac/registry.hpp"
#include "ac/run_context.hpp"
#include "ac/scope.hpp"

namespace ac {

class CallExecutor {
public:
    CallExecutor(const CapabilityRegistry& capabilities, const AppRegistry& apps,
                 DriverRegistry& drivers, AppRuntimeRegistry& runtimes, SessionManager& sessions,
                 RunRecorder& recorder);

    DriverResult execute(const Node& node, const Json& args, Scope& scope, RunContext& context);

private:
    Json with_defaults(const Capability& capability, Json args) const;
    bool check_preconditions(const Capability& capability, const Json& args, Scope& scope,
                             RunContext& context, Error& error);
    bool verify(const Capability& capability, const Json& outputs, Scope& scope,
                RunContext& context, Error& error);
    Json merge_with(const CapabilityDriverSpec& spec, const Json& args) const;
    DriverRequest build_request(const Node& node, const Capability& capability,
                                const AppProfile* app, const CapabilityDriverSpec& spec,
                                const Json& args, RunContext& context) const;

    const CapabilityRegistry& capabilities_;
    const AppRegistry& apps_;
    DriverRegistry& drivers_;
    AppRuntimeRegistry& runtimes_;
    SessionManager& sessions_;
    RunRecorder& recorder_;
};

}  // namespace ac
