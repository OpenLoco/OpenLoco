#pragma once

#include "FontFace.h"
#include <OpenLoco/Core/FileSystem.hpp>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace OpenLoco::Gfx
{
    struct FontDescriptor
    {
        std::string fileName;
        std::string displayName;
        fs::path path;
        bool isUserFont = false;
        bool isBundledFamily = false;
    };

    struct FontOffset
    {
        int32_t x = 0;
        int32_t y = 0;
    };

    class FontManager
    {
    public:
        static constexpr const char* kDefaultFontFileName = "Construction";
        static constexpr float kMinFontScale = 0.5f;
        static constexpr float kMaxFontScale = 1.5f;
        static constexpr int32_t kMinFontOffset = -20;
        static constexpr int32_t kMaxFontOffset = 20;

        static FontManager& get();

        void initialize();
        void shutdown();

        void refreshAvailableFonts();
        std::vector<FontDescriptor> getAvailableFonts() const;

        static std::vector<FontDescriptor> discoverFonts(const fs::path& bundledDir, const fs::path& userDir);

        bool setActiveFont(const std::string& fileName);

        void setFontScale(float scale);
        float getFontScale() const;

        void setFontOffset(int32_t x, int32_t y);
        FontOffset getFontOffset() const;

        std::shared_ptr<const FontFace> getActiveFont() const;
        std::string getActiveFontFileName() const;
        std::string getActiveFontDisplayName() const;

    private:
        FontManager() = default;

        void ensureInitializedLocked() const;
        void initializeLocked();
        void refreshAvailableFontsLocked();
        bool setActiveFontLocked(const std::string& fileName);
        bool tryLoadFont(const FontDescriptor& descriptor);
        bool tryLoadFontFile(const fs::path& path, const std::string& fileName, const std::string& displayName);
        void loadFallbackFont();
        void reloadActiveFontLocked();

        mutable bool _initialized = false;
        bool _ttfInitialized = false;
        mutable std::mutex _mutex;
        mutable std::shared_ptr<FontFace> _activeFont;
        mutable std::vector<FontDescriptor> _availableFonts;
        mutable std::string _activeFileName;
        mutable std::string _activeDisplayName;
        float _fontScale = 1.0f;
        FontOffset _fontOffset;
    };
}
