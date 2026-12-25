// The coloured fill of text::render_styled, shared by text.mm and text_freetype.cpp.
#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

#include "text.h"

namespace text {
// img = fill (white text, premultiplied) in the style's colours, over img
inline void tint_over(std::vector<uint32_t> &img, const std::vector<uint32_t> &fill, int w, int h, int pad, const Style &st) {
    for (int y = 0; y < h; y++) {
        // (the first colour down to 30% of the line, the second from 85%)
        const float t = std::clamp(((y - pad + 0.5f) / std::max(1, h - 2 * pad) - 0.3f) / 0.55f, 0.0f, 1.0f);
        const unsigned c[3] = {(unsigned)(st.top.r + (st.bottom.r - st.top.r) * t), (unsigned)(st.top.g + (st.bottom.g - st.top.g) * t),
                               (unsigned)(st.top.b + (st.bottom.b - st.top.b) * t)};
        for (int x = 0; x < w; x++) {
            const unsigned a = fill[(size_t)y * w + x] >> 24;
            if (!a) continue;
            uint32_t &d = img[(size_t)y * w + x];
            uint32_t v = 0;
            for (int i = 0; i < 4; i++) v |= std::min(255u, (i < 3 ? c[i] : 255) * a / 255 + (d >> (8 * i) & 255) * (255 - a) / 255) << (8 * i);
            d = v;
        }
    }
}
}  // namespace text
