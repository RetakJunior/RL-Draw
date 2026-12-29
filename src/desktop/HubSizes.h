// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>

namespace RL {
struct HubSize {
    const char *title;
    int width, height, dpi;
};
inline constexpr std::array<HubSize, 9> hubSizes {{
    {"HD", 1280, 720, 96}, {"Full HD", 1920, 1080, 96},
    {"QHD", 2560, 1440, 96}, {"4K UHD", 3840, 2160, 96},
    {"Kare", 2048, 2048, 300}, {"A4", 2480, 3508, 300},
    {"A3", 3508, 4961, 300}, {"Manga B4 JIS", 6071, 8598, 600},
    {"Webtoon", 800, 12800, 96}
}};
}
