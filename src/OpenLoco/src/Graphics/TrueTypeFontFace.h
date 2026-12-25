#pragma once

#include "Graphics/FontFace.h"
#include <OpenLoco/Core/FileSystem.hpp>
#include <array>
#include <memory>
#include <mutex>
#include <unordered_map>

struct TTF_Font;

namespace OpenLoco::Gfx
{
    struct TrueTypeFontStyleSource
    {
        fs::path path;
        float pointSize = 0.0f;
        bool bold = false;
    };

    using TrueTypeFontSources = std::array<TrueTypeFontStyleSource, 4>;

    class TrueTypeFontFace final : public FontFace
    {
    public:
        static std::unique_ptr<TrueTypeFontFace> create(const TrueTypeFontSources& sources, float scale = 1.0f);
        ~TrueTypeFontFace() override;

        const Glyph& getGlyph(Font style, char32_t codepoint) const override;
        int16_t getAdvance(Font style, char32_t codepoint) const override;
        uint16_t getLineHeight(Font style) const override;
        uint16_t getSmallerLineHeight(Font style) const override;
        bool hasGlyph(Font style, char32_t codepoint) const override;

    private:
        TrueTypeFontFace() = default;

        TTF_Font* getFont(Font style) const;
        Glyph rasterize(Font style, char32_t codepoint) const;
        static OutlinedGlyph buildOutlinedGlyph(const Glyph& glyph);

        std::array<TTF_Font*, 4> _fonts{};
        std::array<int, 4> _baselineOffsets{};
        mutable std::array<std::unordered_map<char32_t, Glyph>, 4> _glyphCache;
        mutable std::mutex _mutex;
        float _scale = 1.0f;
    };
}
