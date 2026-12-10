#include "Graphics/SpriteMipMap.h"

#include "Graphics/Gfx.h"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <limits>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <unordered_map>
#include <vector>

namespace OpenLoco::Gfx::SpriteMipMap
{
    namespace
    {
        // Sprites larger than this are not mip mapped: they are not the map/scenery sprites this is
        // for and generating their whole chain would be needlessly expensive.
        constexpr int32_t kMaxSourcePixels = 512 * 512;

        // The drawing palette only defines plain colours for indices 0x0A..0xF5 (see
        // Gfx::loadDefaultPalette). Everything outside that is either transparent or a recolour
        // section that PaletteMap remaps for the primary (0x07..0x09 and 0xF6..0xFE) and secondary
        // (0xCA..0xD5) colours, so their palette entries are not the colours those indices are
        // actually drawn in and must not be blended.
        constexpr PaletteIndex_t kFirstPlainIndex = 0x0A;
        constexpr PaletteIndex_t kLastPlainIndex = 0xF5;
        constexpr PaletteIndex_t kSecondaryRemapFirst = 0xCA;
        constexpr PaletteIndex_t kSecondaryRemapLast = 0xD5;

        // The colour lookup is indexed by 5 bits per channel.
        constexpr uint8_t kColourBits = 5;
        constexpr size_t kNearestColourCount = 1U << (kColourBits * 3);

        struct Level
        {
            G1Element element{};
            std::vector<PaletteIndex_t> pixels;
        };

        struct Entry
        {
            // Identity of the source element the mip maps were generated from. If the G1 element at
            // this index is later replaced (e.g. a different object is loaded into the same slot)
            // these no longer match and the mip maps must not be used.
            uint8_t* sourceData = nullptr;
            int16_t sourceWidth = 0;
            int16_t sourceHeight = 0;

            std::vector<std::unique_ptr<Level>> levels; // levels[i] is the sprite downscaled by 2^(i + 1)
        };

        std::shared_mutex _mutex;
        std::unordered_map<uint32_t, std::unique_ptr<Entry>> _cache;
        // Entries that were replaced by a regeneration. They are kept alive until clear() so that a
        // parallel viewport column that is still drawing from one cannot read freed memory.
        std::vector<std::unique_ptr<Entry>> _retired;

        std::once_flag _paletteFilterOnce;
        PaletteFilter _paletteFilter;

        const PaletteFilter& paletteFilter()
        {
            std::call_once(_paletteFilterOnce, [] { _paletteFilter = PaletteFilter(getRgbaPalette()); });
            return _paletteFilter;
        }

        bool entryMatches(const Entry& entry, const G1Element& source)
        {
            return entry.sourceData == source.offset
                && entry.sourceWidth == source.width
                && entry.sourceHeight == source.height;
        }

        const G1Element* elementAtLevel(const Entry& entry, const uint8_t level)
        {
            if (entry.levels.empty())
            {
                return nullptr;
            }
            // Levels past the point where the sprite is a single pixel all resolve to that pixel.
            const auto index = std::min<size_t>(level - 1, entry.levels.size() - 1);
            return &entry.levels[index]->element;
        }

        // Decodes a G1 element into a flat buffer of palette indices. RLE images are expanded and
        // everything that is not covered by a run stays transparent.
        bool decode(const G1Element& source, std::vector<PaletteIndex_t>& out)
        {
            const auto width = static_cast<int32_t>(source.width);
            const auto height = static_cast<int32_t>(source.height);
            if (width <= 0 || height <= 0 || width * height > kMaxSourcePixels)
            {
                return false;
            }
            if (source.offset == nullptr)
            {
                return false;
            }

            // The palette image (and friends) are not index images, do not touch them.
            if (source.hasFlags(G1ElementFlags::isR8G8B8Palette))
            {
                return false;
            }

            out.assign(static_cast<size_t>(width) * height, PaletteIndex::transparent);

            if (source.hasFlags(G1ElementFlags::isRLECompressed))
            {
                const auto* src0 = source.offset;
                for (auto y = 0; y < height; y++)
                {
                    const auto lineOffset = static_cast<uint16_t>(src0[y * 2]) | (static_cast<uint16_t>(src0[y * 2 + 1]) << 8);
                    const auto* run = src0 + lineOffset;
                    auto* line = out.data() + static_cast<size_t>(y) * width;
                    auto isEndOfLine = false;
                    while (!isEndOfLine)
                    {
                        auto dataSize = *run++;
                        const auto firstPixelX = *run++;
                        isEndOfLine = (dataSize & 0x80) != 0;
                        dataSize &= 0x7F;
                        for (auto i = 0; i < dataSize; i++)
                        {
                            const auto x = firstPixelX + i;
                            const auto value = *run++;
                            if (x < width)
                            {
                                line[x] = value;
                            }
                        }
                    }
                }
            }
            else
            {
                std::memcpy(out.data(), source.offset, static_cast<size_t>(width) * height);
            }
            return true;
        }


        // The most common pixel of a block, used when the block cannot be blended. Ties go to the
        // first pixel in scan order so the result is deterministic.
        PaletteIndex_t mostCommonPixel(const PaletteIndex_t (&block)[4], const bool zeroIsTransparent)
        {
            PaletteIndex_t best = PaletteIndex::transparent;
            int32_t bestCount = 0;
            for (auto i = 0; i < 4; i++)
            {
                const auto value = block[i];
                if (zeroIsTransparent && value == PaletteIndex::transparent)
                {
                    continue;
                }

                int32_t count = 0;
                for (auto j = 0; j < 4; j++)
                {
                    if (block[j] == value)
                    {
                        count++;
                    }
                }
                if (count > bestCount)
                {
                    bestCount = count;
                    best = value;
                }
            }
            return best;
        }

        // Bilinear sample of the block averaged over its opaque pixels and resolved back to the
        // closest palette index. Returns false when the block cannot be blended, either because it
        // contains an index with no plain colour (which would lose its recolouring) or because it is
        // entirely transparent.
        bool blendBlock(const PaletteIndex_t (&block)[4], const bool zeroIsTransparent, const PaletteFilter& filter, PaletteIndex_t& out)
        {
            int32_t r = 0;
            int32_t g = 0;
            int32_t b = 0;
            int32_t count = 0;
            for (auto i = 0; i < 4; i++)
            {
                const auto value = block[i];
                if (zeroIsTransparent && value == PaletteIndex::transparent)
                {
                    continue;
                }
                if (!PaletteFilter::isBlendable(value))
                {
                    return false;
                }

                const auto& colour = filter.getColour(value);
                r += colour.r;
                g += colour.g;
                b += colour.b;
                count++;
            }

            if (count == 0)
            {
                return false;
            }

            out = filter.getNearest(
                static_cast<uint8_t>(r / count),
                static_cast<uint8_t>(g / count),
                static_cast<uint8_t>(b / count));
            return true;
        }


        std::unique_ptr<Entry> generate(const G1Element& source, const PaletteFilter& filter)
        {
            const auto geometry = getLevelGeometry(source);
            if (geometry.empty())
            {
                // A sprite that is already a single pixel has no mip maps, and scaling it gives the
                // same result, so there is nothing to decode.
                return nullptr;
            }

            std::vector<PaletteIndex_t> current;
            if (!decode(source, current))
            {
                return nullptr;
            }

            auto entry = std::make_unique<Entry>();
            entry->sourceData = source.offset;
            entry->sourceWidth = source.width;
            entry->sourceHeight = source.height;

            // RLE images always encode transparency through the encoding itself.
            const auto zeroIsTransparent = source.hasFlags(G1ElementFlags::hasTransparency)
                || source.hasFlags(G1ElementFlags::isRLECompressed);

            auto srcWidth = static_cast<int32_t>(source.width);
            auto srcHeight = static_cast<int32_t>(source.height);

            for (const auto& levelGeometry : geometry)
            {
                auto level = std::make_unique<Level>();
                level->pixels.resize(static_cast<size_t>(levelGeometry.width) * levelGeometry.height);
                downsample(current, srcWidth, srcHeight, level->pixels, levelGeometry.width, levelGeometry.height, zeroIsTransparent, filter);

                level->element.width = static_cast<int16_t>(levelGeometry.width);
                level->element.height = static_cast<int16_t>(levelGeometry.height);
                level->element.xOffset = static_cast<int16_t>(levelGeometry.xOffset);
                level->element.yOffset = static_cast<int16_t>(levelGeometry.yOffset);
                // The mip map is a plain image with explicit transparency; it must never be treated
                // as RLE compressed or as having pre-rendered zoom sprites of its own.
                level->element.flags = zeroIsTransparent ? G1ElementFlags::hasTransparency : G1ElementFlags::none;
                level->element.offset = level->pixels.data();
                level->element.zoomOffset = 0;

                current = level->pixels;
                entry->levels.push_back(std::move(level));

                srcWidth = levelGeometry.width;
                srcHeight = levelGeometry.height;
            }

            return entry;
        }
    }


    bool PaletteFilter::isBlendable(const PaletteIndex_t index)
    {
        if (index < kFirstPlainIndex || index > kLastPlainIndex)
        {
            return false;
        }
        if (index >= kSecondaryRemapFirst && index <= kSecondaryRemapLast)
        {
            return false;
        }
        return true;
    }

    PaletteFilter::PaletteFilter(std::span<const PaletteEntry> palette)
    {
        if (palette.size() < 256)
        {
            return;
        }
        std::copy_n(palette.begin(), 256, _palette.begin());

        for (auto i = 0; i < 256; i++)
        {
            const auto index = static_cast<PaletteIndex_t>(i);
            if (isBlendable(index))
            {
                _blendable.push_back(index);
            }
        }
        if (_blendable.empty())
        {
            return;
        }

        // Precompute the closest palette entry for every colour the lookup can be asked about. The
        // 5 bit channels are expanded back to 8 bits so the distance is measured in the same space as
        // the blended colours.
        constexpr auto kChannelMax = (1U << kColourBits) - 1U;
        _nearest.resize(kNearestColourCount);
        for (size_t packed = 0; packed < kNearestColourCount; packed++)
        {
            const auto r = static_cast<uint8_t>(((packed >> (kColourBits * 2)) & kChannelMax) * 255U / kChannelMax);
            const auto g = static_cast<uint8_t>(((packed >> kColourBits) & kChannelMax) * 255U / kChannelMax);
            const auto b = static_cast<uint8_t>((packed & kChannelMax) * 255U / kChannelMax);

            auto best = PaletteIndex::transparent;
            auto bestDistance = std::numeric_limits<int32_t>::max();
            for (const auto index : _blendable)
            {
                const auto& colour = _palette[index];
                const auto dr = static_cast<int32_t>(colour.r) - r;
                const auto dg = static_cast<int32_t>(colour.g) - g;
                const auto db = static_cast<int32_t>(colour.b) - b;
                const auto distance = dr * dr + dg * dg + db * db;
                if (distance < bestDistance)
                {
                    bestDistance = distance;
                    best = index;
                }
            }
            _nearest[packed] = best;
        }
    }

    PaletteIndex_t PaletteFilter::getNearest(const uint8_t r, const uint8_t g, const uint8_t b) const
    {
        if (_nearest.empty())
        {
            return PaletteIndex::transparent;
        }
        const auto packed = (static_cast<size_t>(r >> (8 - kColourBits)) << (kColourBits * 2))
            | (static_cast<size_t>(g >> (8 - kColourBits)) << kColourBits)
            | static_cast<size_t>(b >> (8 - kColourBits));
        return _nearest[packed];
    }


    std::vector<MipLevelGeometry> getLevelGeometry(const G1Element& source)
    {
        std::vector<MipLevelGeometry> geometry;

        auto width = static_cast<int32_t>(source.width);
        auto height = static_cast<int32_t>(source.height);
        auto level = 0;

        while (width > 1 || height > 1)
        {
            level++;
            width = std::max(1, width >> 1);
            height = std::max(1, height >> 1);
            geometry.push_back(MipLevelGeometry{
                width,
                height,
                source.xOffset >> level,
                source.yOffset >> level,
            });
        }

        return geometry;
    }

    void downsample(
        std::span<const PaletteIndex_t> src,
        const int32_t srcWidth,
        const int32_t srcHeight,
        std::span<PaletteIndex_t> dst,
        const int32_t dstWidth,
        const int32_t dstHeight,
        const bool zeroIsTransparent,
        const PaletteFilter& paletteFilter)
    {
        assert(srcWidth > 0 && srcHeight > 0);
        assert(dstWidth > 0 && dstHeight > 0);
        assert(src.size() >= static_cast<size_t>(srcWidth) * srcHeight);
        assert(dst.size() >= static_cast<size_t>(dstWidth) * dstHeight);

        for (auto y = 0; y < dstHeight; y++)
        {
            const auto sy0 = std::min(y * 2, srcHeight - 1);
            const auto sy1 = std::min(sy0 + 1, srcHeight - 1);
            for (auto x = 0; x < dstWidth; x++)
            {
                const auto sx0 = std::min(x * 2, srcWidth - 1);
                const auto sx1 = std::min(sx0 + 1, srcWidth - 1);

                const PaletteIndex_t block[4] = {
                    src[static_cast<size_t>(sy0) * srcWidth + sx0],
                    src[static_cast<size_t>(sy0) * srcWidth + sx1],
                    src[static_cast<size_t>(sy1) * srcWidth + sx0],
                    src[static_cast<size_t>(sy1) * srcWidth + sx1],
                };

                auto& out = dst[static_cast<size_t>(y) * dstWidth + x];
                if (!paletteFilter.isValid() || !blendBlock(block, zeroIsTransparent, paletteFilter, out))
                {
                    out = mostCommonPixel(block, zeroIsTransparent);
                }
            }
        }
    }


    void generateRange(const uint32_t firstIndex, const uint32_t count)
    {
        const auto& filter = paletteFilter();

        std::unique_lock lock(_mutex);
        for (uint32_t i = 0; i < count; i++)
        {
            const auto index = firstIndex + i;
            const auto* source = getG1Element(index);
            if (source == nullptr)
            {
                continue;
            }

            auto& entryPtr = _cache[index];
            if (entryPtr != nullptr && entryMatches(*entryPtr, *source))
            {
                // Already generated from this exact element, nothing to do.
                continue;
            }
            if (entryPtr != nullptr)
            {
                // Keep the old entry alive: a parallel viewport column may still be drawing from it.
                _retired.push_back(std::move(entryPtr));
            }

            entryPtr = generate(*source, filter);
            if (entryPtr == nullptr)
            {
                // Remember that this sprite cannot be mip mapped (unused slot, palette image, too
                // large, ...) so that a lookup can tell it apart from a sprite that was not loaded.
                entryPtr = std::make_unique<Entry>();
                entryPtr->sourceData = source->offset;
                entryPtr->sourceWidth = source->width;
                entryPtr->sourceHeight = source->height;
            }
        }
    }

    const G1Element* get(const uint32_t imageIndex, const uint8_t level)
    {
        if (level == 0)
        {
            return nullptr;
        }

        std::shared_lock lock(_mutex);
        const auto it = _cache.find(imageIndex);
        if (it == _cache.end() || it->second == nullptr)
        {
            return nullptr;
        }

        // The element may have been replaced since the mip maps were generated (e.g. a different
        // object was loaded into the same slot); there is nothing to look up in that case.
        const auto* source = getG1Element(imageIndex);
        if (source == nullptr || !entryMatches(*it->second, *source))
        {
            return nullptr;
        }

        return elementAtLevel(*it->second, level);
    }

    void clear()
    {
        std::unique_lock lock(_mutex);
        _cache.clear();
        _retired.clear();
    }
}

