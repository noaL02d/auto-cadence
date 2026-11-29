#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "ac/command_index.hpp"

namespace ac {
class ApplicationFacade;
}

namespace ac {

class CompletionEngine {
public:
    CompletionEngine(ApplicationFacade& facade, const CommandIndex& index)
        : facade_(facade), index_(index) {}

    std::vector<std::string> candidates(const std::string& line, std::size_t cursor) const;
    std::vector<std::string> candidates(const std::vector<std::string>& words,
                                        const std::string& prefix) const;

private:
    std::vector<std::string> path_candidates(const std::string& prefix) const;
    std::vector<std::string> option_candidates(const Capability* capability) const;

    ApplicationFacade& facade_;
    const CommandIndex& index_;
};

}  // namespace ac
