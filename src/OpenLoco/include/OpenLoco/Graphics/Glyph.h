#pragma once

#include <cstdint>
#include <vector>

namespace OpenLoco::Gfx
{
    // Precomputed 1px outline around a glyph. Bitmap values:
    // 0 = transparent, 1 = outline, 2 = glyph.
    struct OutlinedGlyph
    {
        int16_t width = 0;
        int16_t height = 0;
        int16_t xOffset = 0;
        int16_t yOffset = 0;
        std::vector<uint8_t> bitmap;
    };

    struct Glyph
    {
        int16_t width = 0;
        int16_t height = 0;
        int16_t xOffset = 0;
        int16_t yOffset = 0;
        int16_t advance = 0;
        std::vector<uint8_t> bitmap;
        OutlinedGlyph outlined;
    };
}
