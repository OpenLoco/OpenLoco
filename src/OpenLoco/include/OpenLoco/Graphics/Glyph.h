#pragma once

#include <cstdint>
#include <vector>

namespace OpenLoco::Gfx
{
    struct Glyph
    {
        int16_t width = 0;
        int16_t height = 0;
        int16_t xOffset = 0;
        int16_t yOffset = 0;
        int16_t advance = 0;
        std::vector<uint8_t> bitmap;
    };
}
