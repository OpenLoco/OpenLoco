#include "Graphics/TrueTypeFontFace.h"
#include <OpenLoco/Core/FileSystem.hpp>
#include <OpenLoco/Graphics/Font.h>
#include <OpenLoco/Graphics/Glyph.h>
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
        const auto dir = getFontsDirectory() / "ttf";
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
            EXPECT_TRUE(fs::is_regular_file(getFontsDirectory() / "ttf" / (std::string(style) + ".ttf"))) << style;
            EXPECT_TRUE(fs::is_regular_file(getFontsDirectory() / "otf" / (std::string(style) + ".otf"))) << style;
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
}
