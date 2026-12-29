#pragma once

#include <cstddef>
#include <cstdint>

namespace OpenLoco::Gfx
{
    enum class Font : int16_t
    {
        m1 = -1,
        m2 = -2,

        medium_normal = 0,
        medium_bold = 224,
        small = 448,
        large = 672,
    };

    constexpr size_t getFontStyleIndex(Font font)
    {
        switch (font)
        {
            case Font::small:
                return 0;
            case Font::medium_normal:
                return 1;
            case Font::medium_bold:
            case Font::m1:
            case Font::m2:
                return 2;
            case Font::large:
                return 3;
        }
        return 1;
    }
}
