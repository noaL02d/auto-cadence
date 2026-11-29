#include "ac/session.hpp"

#include "ac/util.hpp"

namespace ac {

Json Session::to_json() const {
    Json out = Json::object();
    out["id"] = id;
    out["app"] = app;
    out["state"] = state;
    if (!driver.empty()) out["driver"] = driver;
    out["updatedAt"] = updatedAt;
    out["data"] = data;
    return out;
}

SessionManager::SessionManager(fs::path runDir) : run_dir_(std::move(runDir)) {}

Session& SessionManager::create(const std::string& app, const Json& driver_session,
                                const std::string& state, const std::string& driver) {
    Session session;
    session.id = driver_session.get_string("__session");
    if (session.id.empty()) session.id = "sess-" + util::random_hex(5);
    session.app = app;
    session.state = driver_session.get_string("state", state);
    session.driver = driver;
    session.updatedAt = util::now_iso8601();
    session.data = driver_session;
    session.data["__session"] = session.id;
    auto it = sessions_.find(session.id);
    if (it != sessions_.end()) {
        it->second = session;
    } else {
        sessions_[session.id] = session;
    }
    persist();
    return sessions_[session.id];
}

void SessionManager::update(const std::string& id, const std::string& state, const Json& patch) {
    auto it = sessions_.find(id);
    if (it == sessions_.end()) return;
    it->second.state = state;
    it->second.updatedAt = util::now_iso8601();
    if (patch.is_object()) {
        for (const auto& [key, value] : patch.fields()) it->second.data[key] = value;
    }
    persist();
}

Session* SessionManager::find(const std::string& id) {
    auto it = sessions_.find(id);
    return it == sessions_.end() ? nullptr : &it->second;
}

const Session* SessionManager::find(const std::string& id) const {
    auto it = sessions_.find(id);
    return it == sessions_.end() ? nullptr : &it->second;
}

std::vector<const Session*> SessionManager::all() const {
    std::vector<const Session*> out;
    out.reserve(sessions_.size());
    for (const auto& [id, session] : sessions_) out.push_back(&session);
    return out;
}

bool SessionManager::field(const Json& session_value, const std::string& field, Json& out) const {
    const std::string id = session_value.get_string("__session");
    if (id.empty()) return false;
    const Session* session = find(id);
    if (!session) return false;
    if (field == "state") {
        out = Json(session->state);
        return true;
    }
    if (field == "app") {
        out = Json(session->app);
        return true;
    }
    if (field == "id") {
        out = Json(session->id);
        return true;
    }
    if (session->data.contains(field)) {
        out = session->data[field];
        return true;
    }
    return false;
}

bool SessionManager::call(const Json& session_value, const std::string& method,
                          const std::vector<Json>&, const std::vector<std::string>&, Json& out) {
    const std::string id = session_value.get_string("__session");
    if (id.empty()) return false;
    const Session* session = find(id);
    if (!session) return false;
    if (method == "ready" || method == "is_ready") {
        out = Json(session->state == "ready" || session->state == "design-loaded" ||
                   session->state == "main-window");
        return true;
    }
    if (method == "state") {
        out = Json(session->state);
        return true;
    }
    return false;
}

Json SessionManager::snapshot() const {
    Json sessions = Json::array();
    for (const auto& [id, session] : sessions_) sessions.push(session.to_json());
    Json out = Json::object();
    out["sessions"] = std::move(sessions);
    out["updatedAt"] = util::now_iso8601();
    return out;
}

void SessionManager::persist() {
    if (run_dir_.empty()) return;
    try {
        util::atomic_write(run_dir_ / "session.json", snapshot().dump(2) + "\n");
    } catch (const std::exception&) {
        // Session persistence is diagnostic; do not mask the primary failure.
    }
}

}  // namespace ac
