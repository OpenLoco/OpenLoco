#include "Graphics/TrueTypeFontFace.h"
#include <OpenLoco/Core/FileSystem.hpp>
#include <OpenLoco/Graphics/Font.h>
#include <OpenLoco/Graphics/FontManager.h>
#include <OpenLoco/Graphics/Glyph.h>
#include <OpenLoco/Localisation/Conversion.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <algorithm>
#include <gtest/gtest.h>
#include <string>

using namespace OpenLoco::Gfx;

namespace
{
    fs::path getFontsDirectory()
    {
        return fs::path(OPENLOCO_PROJECT_PATH) / "data" / "fonts";
    }

    TrueTypeFontSources makeConstructionSources()
    {
        const auto dir = getFontsDirectory() / "Construction";
        return { {
            { dir / "mini.ttf", 7.0f, false },
            { dir / "light.ttf", 11.0f, false },
            { dir / "bold.ttf", 11.0f, false },
            { dir / "serif.ttf", 20.0f, false },
        } };
    }

    class TrueTypeFontFaceTest : public ::testing::Test
    {
    protected:
        static void SetUpTestSuite()
        {
            ASSERT_TRUE(TTF_Init()) << SDL_GetError();
        }

        static void TearDownTestSuite()
        {
            TTF_Quit();
        }
    };

    TEST_F(TrueTypeFontFaceTest, BundledFontsArePresent)
    {
        for (const auto* style : { "mini", "light", "bold", "serif" })
        {
            EXPECT_TRUE(fs::is_regular_file(getFontsDirectory() / "Construction" / (std::string(style) + ".ttf"))) << style;
        }
    }

    TEST_F(TrueTypeFontFaceTest, RasterisesMonochromeGlyphs)
    {
        auto face = TrueTypeFontFace::create(makeConstructionSources());
        ASSERT_NE(face, nullptr);

        const auto& glyph = face->getGlyph(Font::medium_normal, U'A');
        EXPECT_GT(glyph.width, 0);
        EXPECT_GT(glyph.height, 0);
        EXPECT_GT(glyph.advance, 0);
        ASSERT_EQ(glyph.bitmap.size(), static_cast<size_t>(glyph.width) * static_cast<size_t>(glyph.height));

        for (const auto value : glyph.bitmap)
        {
            ASSERT_TRUE(value == 0 || value == 1);
        }
        EXPECT_NE(std::count(glyph.bitmap.begin(), glyph.bitmap.end(), uint8_t{ 1 }), 0);
    }

    TEST_F(TrueTypeFontFaceTest, StylesUseTheirOwnSizes)
    {
        auto face = TrueTypeFontFace::create(makeConstructionSources());
        ASSERT_NE(face, nullptr);

        const auto smallHeight = face->getGlyph(Font::small, U'A').height;
        const auto mediumHeight = face->getGlyph(Font::medium_normal, U'A').height;
        const auto largeHeight = face->getGlyph(Font::large, U'A').height;

        EXPECT_LT(smallHeight, mediumHeight);
        EXPECT_LT(mediumHeight, largeHeight);
    }

    TEST_F(TrueTypeFontFaceTest, BoldIsWiderThanNormal)
    {
        auto face = TrueTypeFontFace::create(makeConstructionSources());
        ASSERT_NE(face, nullptr);

        EXPECT_GT(face->getAdvance(Font::medium_bold, U'A'), face->getAdvance(Font::medium_normal, U'A'));
    }

    TEST_F(TrueTypeFontFaceTest, MissingGlyphFallsBackToQuestionMark)
    {
        auto face = TrueTypeFontFace::create(makeConstructionSources());
        ASSERT_NE(face, nullptr);

        const auto& missing = face->getGlyph(Font::medium_normal, 0x10FFFF);
        const auto& question = face->getGlyph(Font::medium_normal, U'?');
        EXPECT_EQ(missing.bitmap, question.bitmap);
        EXPECT_EQ(missing.advance, question.advance);
    }

    TEST(ConversionTest, ConvertsLocoCharactersToUtf8)
    {
        using namespace OpenLoco::Localisation;

        EXPECT_EQ(convertLocoToUtf8(LocoChar::tick), "\xE2\x9C\x93"); // ✓
        EXPECT_EQ(convertLocoToUtf8(LocoChar::up), "\xE2\x96\xB2"); // ▲
        EXPECT_EQ(convertLocoToUtf8(LocoChar::down), "\xE2\x96\xBC"); // ▼
        EXPECT_EQ(convertLocoToUtf8(LocoChar::left), "\xE2\x97\x80"); // ◀
        EXPECT_EQ(convertLocoToUtf8(LocoChar::right), "\xE2\x96\xB6"); // ▶
        EXPECT_EQ(convertLocoToUtf8(LocoChar::cross), "\xE2\x9D\x8C"); // ❌
        EXPECT_EQ(convertLocoToUtf8(LocoChar::railway), "\xF0\x9F\x9B\xA4"); // 🛤
        EXPECT_EQ(convertLocoToUtf8('A'), "A");
    }

    TEST(ConversionTest, ConvertsLocoStringsToUtf8)
    {
        using namespace OpenLoco::Localisation;

        const std::string locoString = { 'A', static_cast<char>(LocoChar::tick), 'B' };
        EXPECT_EQ(convertLocoToUtf8(locoString), "A\xE2\x9C\x93" "B");
    }

    TEST_F(TrueTypeFontFaceTest, ScaleChangesGlyphAndLineMetrics)
    {
        auto normal = TrueTypeFontFace::create(makeConstructionSources(), 1.0f);
        auto large = TrueTypeFontFace::create(makeConstructionSources(), 1.5f);
        ASSERT_NE(normal, nullptr);
        ASSERT_NE(large, nullptr);

        EXPECT_GT(large->getGlyph(Font::medium_normal, U'A').height, normal->getGlyph(Font::medium_normal, U'A').height);
        EXPECT_GT(large->getAdvance(Font::medium_normal, U'A'), normal->getAdvance(Font::medium_normal, U'A'));
        EXPECT_GT(large->getLineHeight(Font::medium_normal), normal->getLineHeight(Font::medium_normal));
        EXPECT_GT(large->getSmallerLineHeight(Font::medium_normal), normal->getSmallerLineHeight(Font::medium_normal));
    }

    TEST(FontManagerTest, DiscoversBundledFamilies)
    {
        const auto fonts = FontManager::discoverFonts(getFontsDirectory(), {});

        EXPECT_TRUE(std::any_of(fonts.begin(), fonts.end(), [](const FontDescriptor& descriptor) {
            return descriptor.isBundledFamily && descriptor.fileName == "Construction";
        }));
    }

    TEST(FontManagerTest, DiscoversUserFontsInSubdirectories)
    {
        const auto tempDir = fs::temp_directory_path() / "openloco-font-test";
        std::error_code ec;
        fs::remove_all(tempDir, ec);
        fs::create_directories(tempDir / "MyFont", ec);
        fs::copy_file(getFontsDirectory() / "Construction" / "light.ttf", tempDir / "MyFont" / "MyFont.ttf", fs::copy_options::overwrite_existing, ec);

        const auto fonts = FontManager::discoverFonts({}, tempDir);

        EXPECT_TRUE(std::any_of(fonts.begin(), fonts.end(), [](const FontDescriptor& descriptor) {
            return descriptor.isUserFont && descriptor.fileName == "MyFont.ttf";
        }));

        fs::remove_all(tempDir, ec);
    }
}
