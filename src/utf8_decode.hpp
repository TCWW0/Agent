#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace my_agent::detail {

struct DecodedCodePoint {
    std::uint32_t value{0};
    std::size_t width{0};
};

inline bool is_continuation(unsigned char byte) noexcept {
    return (byte & 0xc0U) == 0x80U;
}

inline bool decode_utf8_at(
    std::string_view text, std::size_t index, DecodedCodePoint& decoded) noexcept {
    if (index >= text.size()) {
        return false;
    }

    const std::size_t remaining = text.size() - index;
    const auto first = static_cast<unsigned char>(text[index]);
    if (first < 0x80U) {
        decoded = DecodedCodePoint{.value = first, .width = 1};
        return true;
    }

    if (first >= 0xc2U && first <= 0xdfU && remaining >= 2) {
        const auto second = static_cast<unsigned char>(text[index + 1]);
        if (is_continuation(second)) {
            decoded = DecodedCodePoint{
                .value = static_cast<unsigned char>(first & 0x1fU) << 6 | (second & 0x3fU),
                .width = 2,
            };
            return true;
        }
    }

    if (first >= 0xe0U && first <= 0xefU && remaining >= 3) {
        const auto second = static_cast<unsigned char>(text[index + 1]);
        const auto third = static_cast<unsigned char>(text[index + 2]);
        const bool boundary_ok = first != 0xe0U || second >= 0xa0U;
        const bool surrogate_ok = first != 0xedu || second < 0xa0U;
        if (boundary_ok && surrogate_ok
            && is_continuation(second) && is_continuation(third)) {
            decoded = DecodedCodePoint{
                .value = static_cast<std::uint32_t>(first & 0x0fU) << 12
                    | static_cast<std::uint32_t>(second & 0x3fU) << 6
                    | (third & 0x3fU),
                .width = 3,
            };
            return true;
        }
    }

    if (first >= 0xf0U && first <= 0xf4U && remaining >= 4) {
        const auto second = static_cast<unsigned char>(text[index + 1]);
        const auto third = static_cast<unsigned char>(text[index + 2]);
        const auto fourth = static_cast<unsigned char>(text[index + 3]);
        const bool boundary_ok = first != 0xf0U || second >= 0x90U;
        const bool max_ok = first != 0xf4U || second <= 0x8fU;
        if (boundary_ok && max_ok
            && is_continuation(second)
            && is_continuation(third)
            && is_continuation(fourth)) {
            decoded = DecodedCodePoint{
                .value = static_cast<std::uint32_t>(first & 0x07U) << 18
                    | static_cast<std::uint32_t>(second & 0x3fU) << 12
                    | static_cast<std::uint32_t>(third & 0x3fU) << 6
                    | (fourth & 0x3fU),
                .width = 4,
            };
            return true;
        }
    }
    return false;
}

} // namespace my_agent::detail
