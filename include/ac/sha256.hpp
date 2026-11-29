#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace ac {

// Minimal SHA-256 used by `ac file hash` / `file inspect --hash`.
class Sha256 {
public:
    Sha256();
    void update(const void* data, std::size_t size);
    void update(std::string_view text);
    std::string hex_digest();

    static std::string hash_file(const std::filesystem::path& path, std::string* error = nullptr);

private:
    void transform(const std::uint8_t* block);

    std::uint32_t state_[8];
    std::uint64_t bit_count_;
    std::uint8_t buffer_[64];
    std::size_t buffer_size_;
};

}  // namespace ac
