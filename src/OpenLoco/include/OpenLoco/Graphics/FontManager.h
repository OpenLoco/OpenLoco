#pragma once

#include "FontFace.h"
#include <OpenLoco/Core/FileSystem.hpp>
#include <memory>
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

    class FontManager
    {
    public:
        static constexpr const char* kDefaultFontFileName = "Construction";

        static FontManager& get();

        void initialize();
        void shutdown();

        void refreshAvailableFonts();
        const std::vector<FontDescriptor>& getAvailableFonts() const;

        bool setActiveFont(const std::string& fileName);

        const FontFace& getActiveFont() const;
        std::string getActiveFontFileName() const;
        std::string getActiveFontDisplayName() const;

    private:
        FontManager() = default;

        void ensureInitialized() const;
        bool tryLoadFont(const FontDescriptor& descriptor);
        bool tryLoadFontFile(const fs::path& path, const std::string& fileName, const std::string& displayName);
        void loadFallbackFont();

        mutable bool _initialized = false;
        bool _ttfInitialized = false;
        mutable std::unique_ptr<FontFace> _activeFont;
        mutable std::vector<FontDescriptor> _availableFonts;
        mutable std::string _activeFileName;
        mutable std::string _activeDisplayName;
    };
}
