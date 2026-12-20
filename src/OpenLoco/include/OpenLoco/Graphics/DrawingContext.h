#pragma once

#include "Font.h"
#include "Glyph.h"
#include "Graphics/Gfx.h"
#include "Graphics/PaletteMap.h"
#include "Localisation/FormatArguments.hpp"
#include "Types.hpp"
#include <OpenLoco/Core/EnumFlags.hpp>
#include <OpenLoco/Engine/Ui/Rect.hpp>
#include <OpenLoco/ZoomLevel.hpp>
#include <cstdint>

namespace OpenLoco::Gfx
{
    enum class RectInsetFlags : uint8_t
    {
        fillTransparent = 1U << 2, // ? unused
        borderNone = 1U << 3,      // ? unused
        fillNone = 1U << 4,
        borderInset = 1U << 5,
        fillDarker = 1U << 6,
        colourLight = 1U << 7,
        none = 0U
    };
    OPENLOCO_ENABLE_ENUM_OPERATORS(RectInsetFlags);

    enum class RectFlags : uint32_t
    {
        crossHatching = 1U << 24,
        transparent = 1U << 25,   // Changes colour parameter from PaletteIndex_t to ExtColour
        selectPattern = 1U << 26, // unused
        g1Pattern = 1U << 27,     // unused
        none = 0U
    };
    OPENLOCO_ENABLE_ENUM_OPERATORS(RectFlags);

    class DrawingContext
    {
    public:
        virtual ~DrawingContext() = default;

        virtual void pushRenderTarget(const RenderTarget& rt) = 0;

        virtual void popRenderTarget() = 0;

        virtual const RenderTarget& currentRenderTarget() const = 0;

        virtual bool pushClip(const Ui::Rect& rect) = 0;

        virtual void popClip() = 0;

        virtual void clear(uint8_t paletteId) = 0;

        virtual void fillRect(int32_t left, int32_t top, int32_t right, int32_t bottom, uint8_t colour, RectFlags flags) = 0;

        void fillRect(const Ui::Point& origin, const Ui::Size& size, uint8_t colour, RectFlags flags)
        {
            fillRect(origin.x, origin.y, origin.x + size.width - 1, origin.y + size.height - 1, colour, flags);
        }

        virtual void drawRect(int32_t x, int32_t y, int32_t dx, int32_t dy, uint8_t colour, RectFlags flags) = 0;

        void drawRect(const Ui::Point& origin, const Ui::Size& size, uint8_t colour, RectFlags flags)
        {
            drawRect(origin.x, origin.y, size.width, size.height, colour, flags);
        }

        virtual void fillRectInset(int32_t left, int32_t top, int32_t right, int32_t bottom, AdvancedColour colour, RectInsetFlags flags) = 0;

        void fillRectInset(const Ui::Point& origin, const Ui::Size& size, AdvancedColour colour, RectInsetFlags flags)
        {
            fillRectInset(origin.x, origin.y, origin.x + size.width - 1, origin.y + size.height - 1, colour, flags);
        }

        virtual void drawRectInset(int32_t x, int32_t y, int32_t dx, int32_t dy, AdvancedColour colour, RectInsetFlags flags) = 0;

        void drawRectInset(const Ui::Point& origin, const Ui::Size& size, AdvancedColour colour, RectInsetFlags flags)
        {
            drawRectInset(origin.x, origin.y, size.width, size.height, colour, flags);
        }

        virtual void drawLine(const Ui::Point& a, const Ui::Point& b, PaletteIndex_t colour) = 0;

        virtual void drawCircle(const Ui::Point& centre, int32_t radius, int32_t lineWidth, PaletteIndex_t colour) = 0;

        virtual void drawImage(ZoomLevel zoom, const Ui::Point& pos, const ImageId& image) = 0;

        void drawImage(ZoomLevel zoom, int32_t x, int32_t y, uint32_t image)
        {
            drawImage(zoom, Ui::Point(x, y), ImageId::fromUInt32(image));
        }

        void drawImage(ZoomLevel zoom, const Ui::Point& pos, uint32_t image)
        {
            drawImage(zoom, pos, ImageId::fromUInt32(image));
        }

        virtual void drawImageMasked(ZoomLevel zoom, const Ui::Point& pos, const ImageId& image, const ImageId& maskImage) = 0;

        virtual void drawImageSolid(const Ui::Point& pos, const ImageId& image, PaletteIndex_t paletteIndex) = 0;

        virtual void drawImagePaletteSet(const Ui::Point& pos, const ImageId& image, PaletteMap::View palette, const G1Element* noiseImage) = 0;

        virtual void drawGlyph(const Ui::Point& pos, const Glyph& glyph, PaletteIndex_t colour) = 0;
        virtual void drawGlyphOutlined(const Ui::Point& pos, const Glyph& glyph, PaletteIndex_t mainColour, PaletteIndex_t outlineColour) = 0;
    };
}
