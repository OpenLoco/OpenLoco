#include <OpenLoco/Graphics/SpriteMipMap.h>
#include <algorithm>
#include <array>
#include <cstddef>
#include <initializer_list>
#include <gtest/gtest.h>

using namespace OpenLoco;

namespace
{
    using Gfx::SpriteMipMap::PaletteFilter;
    using PaletteIndex_t = OpenLoco::PaletteIndex_t;

    // Returns a buffer filled with the given values, in row major order.
    template<size_t TSize>
    std::array<PaletteIndex_t, TSize> makeBuffer(std::initializer_list<PaletteIndex_t> values)
    {
        std::array<PaletteIndex_t, TSize> buffer{};
        std::copy(values.begin(), values.end(), buffer.begin());
        return buffer;
    }

    constexpr PaletteIndex_t kTransparent = PaletteIndex::transparent;

    // A palette that is only interesting for the three indices below. Every other blendable index
    // gets a colour far away from those so that it can never be the nearest match.
    constexpr PaletteIndex_t kBlackIndex = 0x10;
    constexpr PaletteIndex_t kDarkRedIndex = 0x20;
    constexpr PaletteIndex_t kRedIndex = 0x30;

    const PaletteFilter& testFilter()
    {
        static const auto filter = [] {
            std::array<Gfx::PaletteEntry, 256> palette{};
            for (auto& entry : palette)
            {
                entry = Gfx::PaletteEntry{ .b = 255, .g = 255, .r = 255, .a = 255 };
            }
            palette[kBlackIndex] = Gfx::PaletteEntry{ .b = 0, .g = 0, .r = 0, .a = 255 };
            palette[kDarkRedIndex] = Gfx::PaletteEntry{ .b = 0, .g = 0, .r = 100, .a = 255 };
            palette[kRedIndex] = Gfx::PaletteEntry{ .b = 0, .g = 0, .r = 255, .a = 255 };
            return PaletteFilter{ palette };
        }();
        return filter;
    }

    // A filter with no palette cannot blend and has to fall back to picking a single pixel.
    const PaletteFilter& noFilter()
    {
        static const PaletteFilter filter{};
        return filter;
    }

    TEST(SpriteMipMapTest, blendableIndicesExcludeTransparencyAndRecolourSections)
    {
        // Only indices the drawing palette defines a plain colour for may be blended. The transparent
        // index and the recolour sections PaletteMap remaps would otherwise lose their recolouring or
        // produce garbage.
        EXPECT_FALSE(PaletteFilter::isBlendable(PaletteIndex::transparent));
        EXPECT_FALSE(PaletteFilter::isBlendable(PaletteIndex::primaryRemap0));
        EXPECT_FALSE(PaletteFilter::isBlendable(PaletteIndex::primaryRemap2));
        EXPECT_FALSE(PaletteFilter::isBlendable(PaletteIndex::primaryRemap3));
        EXPECT_FALSE(PaletteFilter::isBlendable(PaletteIndex::primaryRemapB));
        EXPECT_FALSE(PaletteFilter::isBlendable(PaletteIndex::secondaryRemap0));
        EXPECT_FALSE(PaletteFilter::isBlendable(PaletteIndex::secondaryRemapB));
        EXPECT_FALSE(PaletteFilter::isBlendable(PaletteIndex::index_FF));

        // The plain colours surrounding those sections are blendable.
        EXPECT_TRUE(PaletteFilter::isBlendable(0x0A));
        EXPECT_TRUE(PaletteFilter::isBlendable(0xC9));
        EXPECT_TRUE(PaletteFilter::isBlendable(0xD6));
        EXPECT_TRUE(PaletteFilter::isBlendable(0xF5));
    }

    TEST(SpriteMipMapTest, downsampleBlendsTheBlockAndSnapsToTheClosestPaletteColour)
    {
        // Two black and two red pixels average to a colour closer to the dark red palette entry than
        // to either of the two that made it up.
        const auto src = makeBuffer<4>({ kBlackIndex, kBlackIndex, kRedIndex, kRedIndex });
        std::array<PaletteIndex_t, 1> dst{};
        Gfx::SpriteMipMap::downsample(src, 2, 2, dst, 1, 1, true, testFilter());
        EXPECT_EQ(dst[0], kDarkRedIndex);
    }

    TEST(SpriteMipMapTest, downsampleBlendingDoesNotJustPickTheMostCommonPixel)
    {
        // Three black pixels and one red pixel would give black if the most common pixel were picked,
        // but the average of them is closest to the dark red palette entry.
        const auto src = makeBuffer<4>({ kRedIndex, kBlackIndex, kBlackIndex, kBlackIndex });
        std::array<PaletteIndex_t, 1> dst{};
        Gfx::SpriteMipMap::downsample(src, 2, 2, dst, 1, 1, true, testFilter());
        EXPECT_EQ(dst[0], kDarkRedIndex);
    }

    TEST(SpriteMipMapTest, downsampleKeepsABlockWithASingleOpaquePixel)
    {
        // The transparent corners of the diamond shaped map sprites must not eat holes into the
        // image, so a block with a single opaque pixel stays that colour.
        const auto src = makeBuffer<4>({ kDarkRedIndex, kTransparent, kTransparent, kTransparent });
        std::array<PaletteIndex_t, 1> dst{};
        Gfx::SpriteMipMap::downsample(src, 2, 2, dst, 1, 1, true, testFilter());
        EXPECT_EQ(dst[0], kDarkRedIndex);
    }

    TEST(SpriteMipMapTest, downsampleKeepsFullyTransparentBlocksTransparent)
    {
        const auto src = makeBuffer<4>({ kTransparent, kTransparent, kTransparent, kTransparent });
        std::array<PaletteIndex_t, 1> dst{ kDarkRedIndex };
        Gfx::SpriteMipMap::downsample(src, 2, 2, dst, 1, 1, true, testFilter());
        EXPECT_EQ(dst[0], kTransparent);
    }

    TEST(SpriteMipMapTest, downsampleDoesNotBlendRecolourSections)
    {
        // A block containing a recolour section (here a primary remap index) must not be blended, as
        // the palette entry of such an index is not the colour it gets drawn in. The block keeps its
        // most common pixel instead so that the recolouring survives.
        const auto src = makeBuffer<4>({ PaletteIndex::primaryRemap1, PaletteIndex::primaryRemap1, kRedIndex, kBlackIndex });
        std::array<PaletteIndex_t, 1> dst{};
        Gfx::SpriteMipMap::downsample(src, 2, 2, dst, 1, 1, true, testFilter());
        EXPECT_EQ(dst[0], PaletteIndex::primaryRemap1);
    }

    TEST(SpriteMipMapTest, downsampleFallsBackToTheMostCommonPixelWithoutAPalette)
    {
        const auto src = makeBuffer<4>({ 5, 5, 5, kTransparent });
        std::array<PaletteIndex_t, 1> dst{};
        Gfx::SpriteMipMap::downsample(src, 2, 2, dst, 1, 1, true, noFilter());
        EXPECT_EQ(dst[0], 5);
    }

    TEST(SpriteMipMapTest, downsampleTreatsZeroAsAColourWhenTransparencyIsNotUsed)
    {
        // An opaque image may legitimately use index 0, in which case it must not be turned into a hole
        const auto src = makeBuffer<4>({ 0, 0, 3, 3 });
        std::array<PaletteIndex_t, 1> dst{};
        Gfx::SpriteMipMap::downsample(src, 2, 2, dst, 1, 1, false, noFilter());
        EXPECT_EQ(dst[0], 0);
    }

    TEST(SpriteMipMapTest, downsampleHandlesNonSquareAndOddSizes)
    {
        // 3x2 -> 1x1 (both dimensions are halved and rounded down, clamped to at least one)
        const auto src = makeBuffer<6>({ 1, 1, 2, 1, 1, 2 });
        std::array<PaletteIndex_t, 1> dst{};
        Gfx::SpriteMipMap::downsample(src, 3, 2, dst, 1, 1, true, noFilter());
        EXPECT_EQ(dst[0], 1);

        // 2x4 -> 1x2, sampling the clamped right hand column
        const auto src2 = makeBuffer<8>({
            0, 4,
            0, 4,
            0, 4,
            0, 4,
        });
        std::array<PaletteIndex_t, 2> dst2{};
        Gfx::SpriteMipMap::downsample(src2, 2, 4, dst2, 1, 2, true, noFilter());
        EXPECT_EQ(dst2[0], 4);
        EXPECT_EQ(dst2[1], 4);
    }

    TEST(SpriteMipMapTest, downsampleHandlesEachBlockOfATwoByTwoGridIndependently)
    {
        // 4x4 -> 2x2 where every block has an unambiguous majority
        const auto src = makeBuffer<16>({
            1, 1, 5, 5,
            1, 1, 5, 5,
            7, 7, 9, 9,
            7, 7, 9, 9,
        });
        std::array<PaletteIndex_t, 4> dst{};
        Gfx::SpriteMipMap::downsample(src, 4, 4, dst, 2, 2, true, noFilter());
        EXPECT_EQ(dst[0], 1);
        EXPECT_EQ(dst[1], 5);
        EXPECT_EQ(dst[2], 7);
        EXPECT_EQ(dst[3], 9);
    }

    TEST(SpriteMipMapTest, downsampleResolvesTiesInFavourOfTheFirstPixel)
    {
        // A block with no majority resolves deterministically to the first pixel in scan order so
        // that the result never depends on iteration order.
        const auto src = makeBuffer<4>({ 4, 6, 6, 4 });
        std::array<PaletteIndex_t, 1> dst{};
        Gfx::SpriteMipMap::downsample(src, 2, 2, dst, 1, 1, true, noFilter());
        EXPECT_EQ(dst[0], 4);
    }

    TEST(SpriteMipMapTest, levelGeometryScalesSizeAndOffsetsTogether)
    {
        // Regression test: the offsets have to be scaled by the same factor as the size. They used
        // to be left untouched for the first level, which drew every zoomed out sprite (and its
        // attached shadow) offset by half its anchor and made them look chopped up.
        Gfx::G1Element source{};
        source.width = 64;
        source.height = 32;
        source.xOffset = 8;
        source.yOffset = -40;

        const auto geometry = Gfx::SpriteMipMap::getLevelGeometry(source);
        ASSERT_EQ(geometry.size(), 6);

        EXPECT_EQ(geometry[0].width, 32);
        EXPECT_EQ(geometry[0].height, 16);
        EXPECT_EQ(geometry[0].xOffset, 4);
        EXPECT_EQ(geometry[0].yOffset, -20);

        EXPECT_EQ(geometry[1].width, 16);
        EXPECT_EQ(geometry[1].height, 8);
        EXPECT_EQ(geometry[1].xOffset, 2);
        EXPECT_EQ(geometry[1].yOffset, -10);

        // The last level is a single pixel and keeps only a single pixel's worth of offset.
        EXPECT_EQ(geometry.back().width, 1);
        EXPECT_EQ(geometry.back().height, 1);
        EXPECT_EQ(geometry.back().xOffset, 0);
        EXPECT_EQ(geometry.back().yOffset, -1);
    }

    TEST(SpriteMipMapTest, levelGeometryStopsAtASinglePixel)
    {
        // A sprite that is already a single pixel has no levels.
        Gfx::G1Element single{};
        single.width = 1;
        single.height = 1;
        EXPECT_TRUE(Gfx::SpriteMipMap::getLevelGeometry(single).empty());

        // A one pixel wide sprite keeps shrinking along its other axis.
        Gfx::G1Element tall{};
        tall.width = 1;
        tall.height = 8;
        const auto geometry = Gfx::SpriteMipMap::getLevelGeometry(tall);
        ASSERT_EQ(geometry.size(), 3);
        EXPECT_EQ(geometry[0].width, 1);
        EXPECT_EQ(geometry[0].height, 4);
        EXPECT_EQ(geometry[1].width, 1);
        EXPECT_EQ(geometry[1].height, 2);
        EXPECT_EQ(geometry[2].width, 1);
        EXPECT_EQ(geometry[2].height, 1);
    }
}
