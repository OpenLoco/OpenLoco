#include "TrueTypeFontFace.h"
#include "Logging.h"
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <algorithm>
#include <cmath>

using namespace OpenLoco::Diagnostics;

namespace OpenLoco::Gfx
{
    std::unique_ptr<TrueTypeFontFace> TrueTypeFontFace::create(const TrueTypeFontSources& sources, float scale)
    {
        auto face = std::unique_ptr<TrueTypeFontFace>(new TrueTypeFontFace());
        face->_scale = scale;

        for (size_t i = 0; i < face->_fonts.size(); ++i)
        {
            const auto& source = sources[i];
            const auto pathString = source.path.u8string();

            auto* font = TTF_OpenFont(reinterpret_cast<const char*>(pathString.c_str()), source.pointSize * scale);
            if (font == nullptr)
            {
                Logging::warn("Failed to open font '{}': {}", pathString, SDL_GetError());
                return nullptr;
            }

            TTF_SetFontHinting(font, TTF_HINTING_MONO);
            TTF_SetFontKerning(font, false);
            if (source.bold)
            {
                TTF_SetFontStyle(font, TTF_STYLE_BOLD);
            }

            face->_fonts[i] = font;
            face->_baselineOffsets[i] = TTF_GetFontAscent(font);
        }

        return face;
    }

    TrueTypeFontFace::~TrueTypeFontFace()
    {
        for (auto*& font : _fonts)
        {
            if (font != nullptr)
            {
                TTF_CloseFont(font);
                font = nullptr;
            }
        }
    }

    TTF_Font* TrueTypeFontFace::getFont(Font style) const
    {
        return _fonts[getFontStyleIndex(style)];
    }

    const Glyph& TrueTypeFontFace::getGlyph(Font style, char32_t codepoint) const
    {
        const auto index = getFontStyleIndex(style);
        auto& cache = _glyphCache[index];

        std::lock_guard<std::mutex> lock(_mutex);
        auto it = cache.find(codepoint);
        if (it != cache.end())
        {
            return it->second;
        }

        auto [insertedIt, _] = cache.emplace(codepoint, rasterize(style, codepoint));
        return insertedIt->second;
    }

    int16_t TrueTypeFontFace::getAdvance(Font style, char32_t codepoint) const
    {
        return getGlyph(style, codepoint).advance;
    }

    uint16_t TrueTypeFontFace::getLineHeight(Font style) const
    {
        uint16_t base = 10;
        if (style == Font::small)
        {
            base = 6;
        }
        else if (style == Font::large)
        {
            base = 18;
        }
        return static_cast<uint16_t>(std::max(1.0f, std::round(base * _scale)));
    }

    uint16_t TrueTypeFontFace::getSmallerLineHeight(Font style) const
    {
        uint16_t base = 5;
        if (style == Font::small)
        {
            base = 3;
        }
        else if (style == Font::large)
        {
            base = 9;
        }
        return static_cast<uint16_t>(std::max(1.0f, std::round(base * _scale)));
    }

    bool TrueTypeFontFace::hasGlyph(Font style, char32_t codepoint) const
    {
        std::lock_guard<std::mutex> lock(_mutex);
        auto* font = getFont(style);
        return font != nullptr && TTF_FontHasGlyph(font, codepoint);
    }

    Glyph TrueTypeFontFace::rasterize(Font style, char32_t codepoint) const
    {
        Glyph glyph;
        auto* font = getFont(style);
        if (font == nullptr)
        {
            return glyph;
        }

        // rasterize is called with _mutex held by getGlyph.

        auto resolvedCodepoint = codepoint;
        if (!TTF_FontHasGlyph(font, resolvedCodepoint))
        {
            resolvedCodepoint = U'?';
            if (!TTF_FontHasGlyph(font, resolvedCodepoint))
            {
                return glyph;
            }
        }

        int minx = 0;
        int maxx = 0;
        int miny = 0;
        int maxy = 0;
        int advance = 0;
        if (!TTF_GetGlyphMetrics(font, resolvedCodepoint, &minx, &maxx, &miny, &maxy, &advance))
        {
            return glyph;
        }

        const auto ascent = _baselineOffsets[getFontStyleIndex(style)];
        glyph.advance = static_cast<int16_t>(advance);
        glyph.xOffset = static_cast<int16_t>(minx);
        glyph.yOffset = static_cast<int16_t>(ascent - maxy);
        glyph.width = static_cast<int16_t>(maxx - minx);
        glyph.height = static_cast<int16_t>(maxy - miny);

        if (glyph.width <= 0 || glyph.height <= 0)
        {
            return glyph;
        }

        SDL_Color fg{ 255, 255, 255, 255 };
        SDL_Surface* surface = TTF_RenderGlyph_Solid(font, resolvedCodepoint, fg);
        if (surface == nullptr)
        {
            return glyph;
        }

        if (!SDL_LockSurface(surface))
        {
            SDL_DestroySurface(surface);
            return glyph;
        }

        const int32_t glyphLeft = std::max(0, minx);
        const int32_t glyphTop = std::max(0, ascent - maxy);
        const int32_t copyWidth = std::min<int32_t>(glyph.width, surface->w - glyphLeft);
        const int32_t copyHeight = std::min<int32_t>(glyph.height, surface->h - glyphTop);

        if (copyWidth > 0 && copyHeight > 0)
        {
            glyph.bitmap.resize(static_cast<size_t>(glyph.width) * static_cast<size_t>(glyph.height), 0);
            const auto* pixels = static_cast<const uint8_t*>(surface->pixels);
            for (int32_t y = 0; y < copyHeight; ++y)
            {
                const auto* src = pixels + (glyphTop + y) * surface->pitch + glyphLeft;
                auto* dst = glyph.bitmap.data() + static_cast<size_t>(y) * static_cast<size_t>(glyph.width);
                for (int32_t x = 0; x < copyWidth; ++x)
                {
                    dst[x] = src[x] != 0 ? 1 : 0;
                }
            }
        }

        SDL_UnlockSurface(surface);
        SDL_DestroySurface(surface);

        glyph.outlined = buildOutlinedGlyph(glyph);
        return glyph;
    }

    OutlinedGlyph TrueTypeFontFace::buildOutlinedGlyph(const Glyph& glyph)
    {
        OutlinedGlyph outlined;
        if (glyph.width <= 0 || glyph.height <= 0 || glyph.bitmap.empty())
        {
            return outlined;
        }

        outlined.width = static_cast<int16_t>(glyph.width + 2);
        outlined.height = static_cast<int16_t>(glyph.height + 2);
        outlined.xOffset = static_cast<int16_t>(glyph.xOffset - 1);
        outlined.yOffset = static_cast<int16_t>(glyph.yOffset - 1);
        outlined.bitmap.assign(static_cast<size_t>(outlined.width) * static_cast<size_t>(outlined.height), 0);

        const auto width = static_cast<size_t>(glyph.width);
        const auto outlinedWidth = static_cast<size_t>(outlined.width);

        for (int32_t y = 0; y < glyph.height; ++y)
        {
            const auto* src = glyph.bitmap.data() + static_cast<size_t>(y) * width;
            for (int32_t x = 0; x < glyph.width; ++x)
            {
                if (src[x] == 0)
                {
                    continue;
                }

                for (int32_t dy = -1; dy <= 1; ++dy)
                {
                    for (int32_t dx = -1; dx <= 1; ++dx)
                    {
                        const auto nx = x + dx + 1;
                        const auto ny = y + dy + 1;
                        auto& dst = outlined.bitmap[static_cast<size_t>(ny) * outlinedWidth + static_cast<size_t>(nx)];
                        if (dx == 0 && dy == 0)
                        {
                            dst = 2;
                        }
                        else if (dst == 0)
                        {
                            dst = 1;
                        }
                    }
                }
            }
        }

        return outlined;
    }
}
