#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "ac/json.hpp"
#include "ac/registry.hpp"

namespace ac {

struct FileCapabilityRef {
    std::string capability;
    std::string param;
};

bool capability_accepts_extension(const Capability& capability, const std::string& extension);

std::vector<FileCapabilityRef> capabilities_accepting(const CapabilityRegistry& registry,
                                                      const std::string& extension);

std::string file_modified_iso(const std::filesystem::file_time_type& time);
std::string human_size(std::uintmax_t bytes);

Json file_info_json(const std::filesystem::path& path, bool with_hash,
                    const CapabilityRegistry& registry);

}  // namespace ac
