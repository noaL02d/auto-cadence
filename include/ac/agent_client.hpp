#pragma once

#include <filesystem>
#include <string>

#include "ac/error.hpp"
#include "ac/json.hpp"

namespace ac {

namespace fs = std::filesystem;

// Thin client for the optional ac-agent.exe Win32/UIA helper. The agent is a
// separate process so the core stays portable and can be tested without Windows.
class AgentClient {
public:
    explicit AgentClient(fs::path path = {});
    AgentClient(const AgentClient&) = default;
    AgentClient& operator=(const AgentClient&) = default;

    static fs::path locate();

    bool available() const;
    const fs::path& path() const { return path_; }

    // Returns a null Json on failure and fills *error. On success the agent's
    // stdout is parsed as JSON; plain text is wrapped as {"text": "..."}.
    Json call(const std::string& command, const Json& args, int timeoutMs, Error* error);

private:
    fs::path path_;
};

}  // namespace ac
