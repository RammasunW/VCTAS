#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>

namespace jp {
// Recognize the standard JP mission-start loop at the instruction after WAIT.
// Offsets in the main-VM segment are absolute within that segment.
inline std::optional<std::array<float, 3>> MissionMarkerPosition(std::span<const std::uint8_t> main,
                                                               std::uint32_t ip) {
    const auto matches = [&](std::uint32_t at, std::initializer_list<std::uint8_t> bytes) {
        return at <= main.size() && bytes.size() <= main.size() - at &&
            std::equal(bytes.begin(), bytes.end(), main.begin() + at);
    };
    const auto word = [&](std::uint32_t at) {
        return std::uint32_t{main[at]} | (std::uint32_t{main[at + 1]} << 8);
    };
    const auto dword = [&](std::uint32_t at) { return word(at) | (word(at + 2) << 16); };

    const bool zeroWait = ip >= 4 && matches(ip - 4, {1, 0, 4, 0});
    const bool markerWait = ip >= 5 && matches(ip - 5, {1, 0, 2, 0x5c, 0});
    if ((!zeroWait && !markerWait) || ip >= main.size() || main.size() - ip < 20 ||
        !matches(ip, {0xD6, 0, 4, 0, 0x38, 0, 2}) ||
        !matches(ip + 9, {4, 1, 0x4D, 0, 1}) || !matches(ip + 18, {0x4E, 0}))
        return {};
    const auto enabled = word(ip + 7);
    if (enabled % 4 || enabled + 4 > main.size() || dword(enabled) != 1)
        return {};

    // IS_PLAYER_PLAYING and LOCATE_PLAYER_ANY_MEANS_3D, followed by the
    // no-mission and player-control gates and a launch on the success path.
    const auto check = dword(ip + 14);
    if (check != ip + 20 || !matches(check, {0xD6, 0, 4, 0, 0x56, 2, 2, 8, 0, 0x4D, 0, 1}) ||
        !matches(check + 16, {0xD6, 0, 4, 0, 0xF6, 0, 2, 8, 0}))
        return {};
    const auto retry = dword(check + 12);
    const auto wait = ip - (zeroWait ? 4 : 5);
    if (retry <= check + 25 || retry - check > 512 || !matches(retry, {2, 0, 1}) ||
        main.size() - retry < 7 || dword(retry + 3) != wait)
        return {};

    auto arg = check + 25;
    std::array<float, 3> position{};
    for (unsigned i = 0; i < 6; ++i) {
        if (arg >= retry || retry - arg < 5)
            return {};
        std::uint32_t bits;
        switch (main[arg++]) {
        case 2: {
            const auto offset = word(arg);
            if (offset % 4 || offset + 4 > main.size())
                return {};
            bits = dword(offset);
            arg += 2;
            break;
        }
        case 6:
            bits = dword(arg);
            arg += 4;
            break;
        default:
            return {};
        }
        const auto value = std::bit_cast<float>(bits);
        if (!std::isfinite(value) || (i >= position.size() && value <= 0))
            return {};
        if (i < position.size())
            position[i] = value;
    }
    if (retry - arg < 47 || !matches(arg, {4, 0, 0x4D, 0, 1}) || dword(arg + 5) != retry ||
        !matches(arg + 9, {0xD6, 0, 4, 0, 0x38, 0, 2, 0xE4, 4, 4, 0, 0x4D, 0, 1}) ||
        dword(arg + 23) != retry ||
        !matches(arg + 27, {0xD6, 0, 4, 0, 0xEE, 3, 2, 8, 0, 0x4D, 0, 1}) || dword(arg + 39) != retry ||
        !matches(retry - 4, {0x17, 4, 4}))
        return {};
    return position;
}
}
