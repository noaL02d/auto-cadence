#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "ac/json.hpp"

namespace ac {

namespace fs = std::filesystem;

struct Session {
    std::string id;
    std::string app;
    std::string state = "launching";
    std::string driver;
    std::string updatedAt;
    Json data = Json::object();

    Json to_json() const;
};

class SessionManager {
public:
    explicit SessionManager(fs::path runDir = {});

    Session& create(const std::string& app, const Json& driver_session,
                    const std::string& state = "ready", const std::string& driver = "");
    void update(const std::string& id, const std::string& state, const Json& patch = Json());
    Session* find(const std::string& id);
    const Session* find(const std::string& id) const;
    std::vector<const Session*> all() const;

    // Expression hooks: app.state, app.ready(timeout: ...)
    bool field(const Json& session_value, const std::string& field, Json& out) const;
    bool call(const Json& session_value, const std::string& method,
              const std::vector<Json>& args, const std::vector<std::string>& argNames,
              Json& out);

    Json snapshot() const;
    void persist();

private:
    fs::path run_dir_;
    std::map<std::string, Session> sessions_;
};

}  // namespace ac
