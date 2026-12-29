#pragma once

#include "Font.h"
#include "Glyph.h"
#include <cstdint>

namespace OpenLoco::Gfx
{
    class FontFace
    {
    public:
        virtual ~FontFace() = default;

        virtual const Glyph& getGlyph(Font style, char32_t codepoint) const = 0;
        virtual int16_t getAdvance(Font style, char32_t codepoint) const = 0;
        virtual uint16_t getLineHeight(Font style) const = 0;
        virtual uint16_t getSmallerLineHeight(Font style) const = 0;
        virtual bool hasGlyph(Font style, char32_t codepoint) const = 0;
    };
}
