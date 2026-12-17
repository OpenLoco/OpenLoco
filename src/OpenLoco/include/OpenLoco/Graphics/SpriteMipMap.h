#pragma once

#include "Colour.h"
#include "Gfx.h"
#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace OpenLoco::Gfx::SpriteMipMap
{
    /**
     * Resolves blended colours back to palette indices.
     *
     * Downscaling a block of palette indices produces a colour that is not necessarily one of the
     * block's own indices, so the result has to be snapped back to the palette. Indices that the
     * drawing palette does not define a plain colour for - the transparent index and the recolour
     * sections PaletteMap remaps for the primary and secondary colours - can not take part in this.
     */
    class PaletteFilter
    {
    public:
        PaletteFilter() = default;

        /**
         * Builds the lookup from the drawing palette, which must have an entry for every index as
         * returned by Gfx::getRgbaPalette().
         */
        explicit PaletteFilter(std::span<const PaletteEntry> palette);

        /** Whether the index has a plain colour that downscaling is allowed to blend. */
        static bool isBlendable(PaletteIndex_t index);

        /** Whether a palette was supplied and the lookup is usable. */
        [[nodiscard]] bool isValid() const { return !_nearest.empty(); }

        [[nodiscard]] const PaletteEntry& getColour(PaletteIndex_t index) const { return _palette[index]; }

        /** The blendable palette index whose colour is closest to the given one. */
        [[nodiscard]] PaletteIndex_t getNearest(uint8_t r, uint8_t g, uint8_t b) const;

    private:
        std::array<PaletteEntry, 256> _palette{};
        // RGB555 colour to closest blendable palette index.
        std::vector<PaletteIndex_t> _nearest;
        std::vector<PaletteIndex_t> _blendable;
    };

    /**
     * Downscales an index image by half into @p dst.
     *
     * Each destination pixel is the bilinear sample of the 2x2 source pixels it covers. Because the
     * sample point is the centre of the destination pixel every source pixel gets the same weight,
     * so in practice this is the average colour of the block. A block that is entirely transparent
     * stays transparent, and a block that is only partially transparent is averaged over its opaque
     * pixels so that a block containing a single opaque pixel stays visible (which the transparent
     * corners of the diamond shaped map sprites need).
     *
     * The averaged colour is resolved back to a palette index through @p paletteFilter. Blocks that
     * contain an index with no plain colour (a recolour section) are not blended at all: they keep
     * the most common colour of the block so that the recolouring is not lost. Ties are resolved in
     * favour of the first pixel in scan order, so the result is deterministic.
     *
     * Working on palette indices (rather than RGB) keeps the result palette remappable at draw time.
     * @p zeroIsTransparent mirrors G1ElementFlags::hasTransparency (RLE images are always treated as
     * having transparency).
     */
    void downsample(
        std::span<const PaletteIndex_t> src,
        int32_t srcWidth,
        int32_t srcHeight,
        std::span<PaletteIndex_t> dst,
        int32_t dstWidth,
        int32_t dstHeight,
        bool zeroIsTransparent,
        const PaletteFilter& paletteFilter);

    /**
     * The size and anchor offset of one mip level, relative to the original sprite.
     */
    struct MipLevelGeometry
    {
        int32_t width;
        int32_t height;
        int32_t xOffset;
        int32_t yOffset;
    };

    /**
     * Returns the geometry of every mip level generated for a sprite of the given size and offsets,
     * from the first downscale (level 1) down to a single pixel. The size is halved each step and the
     * offsets are scaled by the same factor so that the sprite stays anchored where it was.
     */
    std::vector<MipLevelGeometry> getLevelGeometry(const G1Element& source);

    /**
     * Returns a G1 element that is the sprite at @p imageIndex downscaled by 2^@p level (level >= 1).
     *
     * Mip maps are generated up front by generateRange() when the G1 elements are loaded, so this
     * only ever looks them up. The returned element is a plain (non RLE) image whose pixel data is
     * owned by the cache and remains valid until the entry is regenerated or clear() is called.
     * Returns nullptr when there is no mip map for the index and level (level 0, an index that was
     * never generated, or an element that has been replaced since), in which case the caller should
     * fall back to scaling the sprite. Levels past the point where the sprite is a single pixel
     * return that single pixel.
     */
    const G1Element* get(uint32_t imageIndex, uint8_t level);

    /**
     * Generates (or regenerates) the mip maps for @p count consecutive G1 elements starting at
     * @p firstIndex. Call this when the elements are loaded - which is before rendering - so that
     * rendering never has to generate anything.
     */
    void generateRange(uint32_t firstIndex, uint32_t count);

    /**
     * Discards every cached mip map. Must be called whenever the G1 elements are replaced wholesale,
     * e.g. when the base g1 is (re)loaded.
     */
    void clear();
}
