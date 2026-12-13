#include "rdm/core/uuid.hpp"

#include <array>
#include <cstdint>
#include <iomanip>
#include <random>
#include <sstream>

namespace rdm::core {

std::string GenerateUuidV4() {
    std::random_device rd;
    std::array<std::uint32_t, 4> seed_data{rd(), rd(), rd(), rd()};
    std::seed_seq seq(seed_data.begin(), seed_data.end());
    std::mt19937_64 rng(seq);

    std::uint64_t high = rng();
    std::uint64_t low = rng();

    // Set UUID version 4 (0100) and RFC 4122 variant (10xx)
    high = (high & 0xFFFFFFFFFFFF0FFFULL) | 0x0000000000004000ULL;
    low = (low & 0x3FFFFFFFFFFFFFFFULL) | 0x8000000000000000ULL;

    std::ostringstream oss;
    oss << std::hex << std::setfill('0')
        << std::setw(8) << static_cast<std::uint32_t>(high >> 32) << '-'
        << std::setw(4) << static_cast<std::uint16_t>((high >> 16) & 0xFFFFU) << '-'
        << std::setw(4) << static_cast<std::uint16_t>(high & 0xFFFFU) << '-'
        << std::setw(4) << static_cast<std::uint16_t>(low >> 48) << '-'
        << std::setw(12) << (low & 0x0000FFFFFFFFFFFFULL);
    return oss.str();
}

}  // namespace rdm::core
