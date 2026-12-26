#pragma once

#include "Font.h"
#include "ImageId.h"
#include <OpenLoco/Core/EnumFlags.hpp>
#include <OpenLoco/Engine/Ui/Rect.hpp>
#include <OpenLoco/Types.hpp>
#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace OpenLoco
{
    using PaletteIndex_t = uint8_t;
    struct AdvancedColour;
    enum class ExtColour : uint8_t;
}

namespace OpenLoco::Gfx
{
    class SoftwareDrawingEngine;
}

namespace OpenLoco::Gfx
{
    struct RenderTarget;

    namespace G1ExpectedCount
    {
        constexpr uint32_t kDisc = 0x101A; // And GOG
        constexpr uint32_t kTemporaryObjects = 0x1000;
        constexpr uint32_t kSteam = 0x0F38;
        constexpr uint32_t kObjects = 0x40000 - kTemporaryObjects;

        // After loading a save we have the following images expected:
        // 0x00000-0x01019: Disc (or GOG or Steam) images (Note: Steam is missing some images but will be padded up to the disc count during load)
        // 0x0101A-0x02019: Temporary objects (used during loading and for object selection windows)
        // 0x0201A-0x41019: Regular objects (loaded from object files)
    }
#pragma pack(push, 1)

    struct G1Header
    {
        uint32_t numEntries;
        uint32_t totalSize;
    };

    enum class G1ElementFlags : uint16_t
    {
        none = 0U,
        hasTransparency = 1U << 0,   // Image data contains transparent sections (when not set data is plain bmp)
        unk1 = 1U << 1,              // Unknown function not used on any entry
        isRLECompressed = 1U << 2,   // Image data is encoded using CS's form of run length encoding
        isR8G8B8Palette = 1U << 3,   // Image data is a sequence of palette entries R8G8B8
        hasZoomSprites = 1U << 4,    // Use a different sprite for higher zoom levels
        noZoomDraw = 1U << 5,        // Does not get drawn at higher zoom levels (only zoom 0)
        duplicatePrevious = 1U << 6, // Duplicates the previous element but with adjusted x/y offsets
    };
    OPENLOCO_ENABLE_ENUM_OPERATORS(G1ElementFlags);

    struct G1Element32
    {
        uint32_t offset;      // 0x00
        int16_t width;        // 0x04
        int16_t height;       // 0x06
        int16_t xOffset;      // 0x08
        int16_t yOffset;      // 0x0A
        G1ElementFlags flags; // 0x0C
        int16_t zoomOffset;   // 0x0E
    };

    // A version that can be 64-bit when ready...
    struct G1Element
    {
        union
        {
            uint32_t offset32;
            uint8_t* offset = nullptr;
        };
        int16_t width = 0;
        int16_t height = 0;
        int16_t xOffset = 0;
        int16_t yOffset = 0;
        G1ElementFlags flags = G1ElementFlags::none;
        int16_t zoomOffset = 0;

        G1Element() = default;
        G1Element(const G1Element32& src)
            : offset32(src.offset)
            , width(src.width)
            , height(src.height)
            , xOffset(src.xOffset)
            , yOffset(src.yOffset)
            , flags(src.flags)
            , zoomOffset(src.zoomOffset)
        {
        }

        constexpr bool hasFlags(G1ElementFlags flagsToTest) const
        {
            return (flags & flagsToTest) != G1ElementFlags::none;
        }
    };

    struct PaletteEntry
    {
        uint8_t b;
        uint8_t g;
        uint8_t r;
        uint8_t a;
    };
#pragma pack(pop)

    struct ImageExtents
    {
        uint8_t width;
        uint8_t heightNegative;
        uint8_t heightPositive;
    };

    namespace ImageIdFlags
    {
        constexpr uint32_t remap = 1U << 29;
        constexpr uint32_t translucent = 1U << 30;
        constexpr uint32_t remap2 = 1U << 31;
    }

    void loadG1();
    void initialise();

    // TODO: Move the recolour functions into Colour.h
    [[nodiscard]] constexpr uint32_t recolour(uint32_t image)
    {
        return ImageIdFlags::remap | image;
    }

    [[nodiscard]] constexpr uint32_t recolour(uint32_t image, ExtColour colour)
    {
        return ImageIdFlags::remap | (enumValue(colour) << 19) | image;
    }
    [[nodiscard]] constexpr uint32_t recolour(uint32_t image, Colour colour)
    {
        return recolour(image, Colours::toExt(colour));
    }

    [[nodiscard]] constexpr uint32_t recolour2(uint32_t image, Colour colour1, Colour colour2)
    {
        return ImageIdFlags::remap | ImageIdFlags::remap2 | (enumValue(colour1) << 19) | (enumValue(colour2) << 24) | image;
    }

    [[nodiscard]] constexpr uint32_t recolour2(uint32_t image, ColourScheme colourScheme)
    {
        return recolour2(image, colourScheme.primary, colourScheme.secondary);
    }

    [[nodiscard]] constexpr uint32_t recolourTranslucent(uint32_t image, ExtColour colour)
    {
        return ImageIdFlags::translucent | (enumValue(colour) << 19) | image;
    }

    [[nodiscard]] ImageId applyGhostToImage(uint32_t imageIndex);
    [[nodiscard]] ImageId applyColouredGhostToImage(uint32_t imageIndex, Colour companyColour);
    [[nodiscard]] constexpr uint32_t getImageIndex(uint32_t imageId) { return imageId & 0x7FFFF; }

    // Invalidates the entire screen.
    void invalidateScreen();

    // Invalidate a region of the screen.
    void invalidateRegion(int32_t left, int32_t top, int32_t right, int32_t bottom);

    // Renders all invalidated regions the next frame.
    void render();

    // Renders a region of the screen.
    void render(Ui::Rect rect);
    void render(int16_t left, int16_t top, int16_t right, int16_t bottom);

    // Moves the pixels on screen.
    void movePixelsOnScreen(int16_t dstX, int16_t dstY, int16_t width, int16_t height, int16_t deltaX, int16_t deltaY);

    // Renders all invalidated regions and processes new messages.
    void renderAndUpdate();

    G1Element* getG1Element(uint32_t id);

    Gfx::SoftwareDrawingEngine& getDrawingEngine();
    void disposeDrawingEngine();

    void loadCurrency();
    void loadDefaultPalette();
    void loadPalette(uint32_t imageIndex, uint8_t modifier);
    std::span<const PaletteEntry> getRgbaPalette();

    ImageExtents getImagesMaxExtent(const ImageId baseImageId, const size_t numImages);

    int16_t getCharacterWidth(Font font, char32_t character);
    void setCharacterWidth(Font font, char32_t character, int16_t width);
    ImageId getImageForCharacter(Font font, char32_t character);
}
