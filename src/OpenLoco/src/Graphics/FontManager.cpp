#include "Graphics/FontManager.h"
#include "Config.h"
#include "Environment.h"
#include "Graphics/TrueTypeFontFace.h"
#include "Logging.h"
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <unordered_set>

using namespace OpenLoco::Diagnostics;

namespace OpenLoco::Gfx
{
    namespace
    {
        constexpr std::array<float, 4> kStyleSizes = { 7.0f, 11.0f, 11.0f, 20.0f };

        constexpr std::array<const char*, 4> kBundledStyleFiles = {
            "mini",
            "light",
            "bold",
            "serif",
        };

        class NullFontFace final : public FontFace
        {
        public:
            const Glyph& getGlyph(Font, char32_t) const override
            {
                static const Glyph empty;
                return empty;
            }

            int16_t getAdvance(Font, char32_t) const override
            {
                return 0;
            }

            uint16_t getLineHeight(Font style) const override
            {
                if (style == Font::small)
                {
                    return 6;
                }
                if (style == Font::large)
                {
                    return 18;
                }
                return 10;
            }

            uint16_t getSmallerLineHeight(Font style) const override
            {
                if (style == Font::small)
                {
                    return 3;
                }
                if (style == Font::large)
                {
                    return 9;
                }
                return 5;
            }

            bool hasGlyph(Font, char32_t) const override
            {
                return false;
            }
        };

        fs::path getFontDirectory(Environment::PathId id)
        {
            try
            {
                return Environment::getPathNoWarning(id);
            }
            catch (const std::exception&)
            {
                return {};
            }
        }

        std::string makeDisplayName(const fs::path& path)
        {
            auto name = path.stem().u8string();
            for (auto& c : name)
            {
                if (c == '-' || c == '_')
                {
                    c = ' ';
                }
            }
            return name;
        }

        std::string toLower(std::string value)
        {
            std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            return value;
        }

        bool isFontFile(const fs::path& path)
        {
            const auto extension = toLower(path.extension().u8string());
            return extension == ".ttf" || extension == ".otf";
        }

        fs::path findStyleFile(const fs::path& familyDir, const char* styleName)
        {
            for (const auto* subDir : { "", "ttf", "otf" })
            {
                for (const auto* extension : { ".ttf", ".otf" })
                {
                    auto candidate = familyDir / subDir / (std::string(styleName) + extension);
                    std::error_code ec;
                    if (fs::is_regular_file(candidate, ec))
                    {
                        return candidate;
                    }
                }
            }
            return {};
        }

        TrueTypeFontSources makeBundledSources(const fs::path& familyDir)
        {
            TrueTypeFontSources sources{};
            for (size_t i = 0; i < sources.size(); ++i)
            {
                sources[i].path = findStyleFile(familyDir, kBundledStyleFiles[i]);
                sources[i].pointSize = kStyleSizes[i];
                sources[i].bold = false;
            }
            return sources;
        }

        TrueTypeFontSources makeSingleFileSources(const fs::path& path)
        {
            TrueTypeFontSources sources{};
            for (size_t i = 0; i < sources.size(); ++i)
            {
                sources[i].path = path;
                sources[i].pointSize = kStyleSizes[i];
                sources[i].bold = i == 2;
            }
            return sources;
        }

        bool hasAllSources(const TrueTypeFontSources& sources)
        {
            return std::all_of(sources.begin(), sources.end(), [](const TrueTypeFontStyleSource& source) {
                return !source.path.empty();
            });
        }

        fs::path findFontFileInDirectory(const fs::path& directory, const std::string& fileName)
        {
            if (directory.empty())
            {
                return {};
            }

            std::error_code ec;
            if (!fs::is_directory(directory, ec))
            {
                return {};
            }

            const auto direct = directory / fileName;
            if (fs::is_regular_file(direct, ec))
            {
                return direct;
            }

            fs::recursive_directory_iterator it(directory, ec);
            const fs::recursive_directory_iterator end;
            while (!ec && it != end)
            {
                const auto& entry = *it;
                if (entry.is_regular_file(ec) && entry.path().filename() == fileName)
                {
                    return entry.path();
                }
                it.increment(ec);
            }
            return {};
        }

        fs::path findBundledFamilyDirectory(const fs::path& fontsDir, const std::string& familyName)
        {
            if (fontsDir.empty())
            {
                return {};
            }

            const auto candidate = fontsDir / familyName;
            std::error_code ec;
            if (fs::is_directory(candidate, ec) && hasAllSources(makeBundledSources(candidate)))
            {
                return candidate;
            }

            if (hasAllSources(makeBundledSources(fontsDir)))
            {
                return fontsDir;
            }

            return {};
        }
    }

    FontManager& FontManager::get()
    {
        static FontManager instance;
        return instance;
    }

    void FontManager::initialize()
    {
        std::lock_guard<std::mutex> lock(_mutex);
        initializeLocked();
    }

    void FontManager::initializeLocked()
    {
        if (_initialized)
        {
            return;
        }

        _initialized = true;

        if (!TTF_Init())
        {
            Logging::warn("Failed to initialise SDL_ttf: {}", SDL_GetError());
            _ttfInitialized = false;
        }
        else
        {
            _ttfInitialized = true;
        }

        refreshAvailableFontsLocked();

        _fontScale = std::clamp(Config::get().fontScale, kMinFontScale, kMaxFontScale);
        _fontOffset.x = std::clamp(Config::get().fontOffsetX, kMinFontOffset, kMaxFontOffset);
        _fontOffset.y = std::clamp(Config::get().fontOffsetY, kMinFontOffset, kMaxFontOffset);

        const auto& configuredFont = Config::get().font;
        if (!configuredFont.empty() && setActiveFontLocked(configuredFont))
        {
            return;
        }

        if (_activeFont == nullptr)
        {
            loadFallbackFont();
        }
    }

    void FontManager::shutdown()
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _activeFont.reset();
        _availableFonts.clear();
        _activeFileName.clear();
        _activeDisplayName.clear();

        if (_ttfInitialized)
        {
            TTF_Quit();
            _ttfInitialized = false;
        }

        _initialized = false;
    }

    void FontManager::ensureInitializedLocked() const
    {
        if (!_initialized)
        {
            const_cast<FontManager*>(this)->initializeLocked();
        }
    }

    std::vector<FontDescriptor> FontManager::discoverFonts(const fs::path& bundledDir, const fs::path& userDir)
    {
        std::vector<FontDescriptor> fonts;

        std::unordered_set<std::string> seen;
        std::unordered_set<std::string> familyDirs;

        const auto addFamily = [&](const fs::path& familyDir, const std::string& name) {
            if (!hasAllSources(makeBundledSources(familyDir)))
            {
                return;
            }
            if (!seen.insert(name).second)
            {
                return;
            }

            FontDescriptor descriptor;
            descriptor.fileName = name;
            descriptor.displayName = name;
            descriptor.path = familyDir;
            descriptor.isBundledFamily = true;
            fonts.push_back(std::move(descriptor));

            familyDirs.insert(familyDir.lexically_normal().u8string());
            for (const auto* subDir : { "ttf", "otf" })
            {
                familyDirs.insert((familyDir / subDir).lexically_normal().u8string());
            }
        };

        if (!bundledDir.empty())
        {
            // A flat layout (ttf/ and otf/ directly under the fonts folder) is the default family.
            addFamily(bundledDir, kDefaultFontFileName);

            // Otherwise each subdirectory that provides a full set of styles is a family.
            std::error_code ec;
            fs::directory_iterator it(bundledDir, ec);
            const fs::directory_iterator end;
            while (!ec && it != end)
            {
                const auto& entry = *it;
                if (entry.is_directory(ec))
                {
                    const auto familyDir = entry.path();
                    addFamily(familyDir, familyDir.filename().u8string());
                }
                it.increment(ec);
            }
        }

        const auto addFontsFromDirectory = [&](const fs::path& directory, bool isUserFont) {
            if (directory.empty())
            {
                return;
            }

            std::error_code ec;
            if (!fs::is_directory(directory, ec))
            {
                return;
            }

            fs::recursive_directory_iterator it(directory, ec);
            const fs::recursive_directory_iterator end;
            while (!ec && it != end)
            {
                const auto& entry = *it;
                if (entry.is_directory(ec))
                {
                    if (familyDirs.contains(entry.path().lexically_normal().u8string()))
                    {
                        it.disable_recursion_pending();
                    }
                }
                else if (entry.is_regular_file(ec) && isFontFile(entry.path()))
                {
                    const auto& path = entry.path();
                    auto fileName = path.filename().u8string();
                    if (seen.insert(fileName).second)
                    {
                        FontDescriptor descriptor;
                        descriptor.fileName = fileName;
                        descriptor.displayName = makeDisplayName(path);
                        descriptor.path = path;
                        descriptor.isUserFont = isUserFont;
                        fonts.push_back(std::move(descriptor));
                    }
                }
                it.increment(ec);
            }
        };

        addFontsFromDirectory(bundledDir, false);
        addFontsFromDirectory(userDir, true);

        std::sort(fonts.begin(), fonts.end(), [](const FontDescriptor& lhs, const FontDescriptor& rhs) {
            if (lhs.isBundledFamily != rhs.isBundledFamily)
            {
                return lhs.isBundledFamily;
            }
            if (lhs.isUserFont != rhs.isUserFont)
            {
                return !lhs.isUserFont;
            }
            return lhs.displayName < rhs.displayName;
        });

        return fonts;
    }

    void FontManager::refreshAvailableFonts()
    {
        std::lock_guard<std::mutex> lock(_mutex);
        refreshAvailableFontsLocked();
    }

    void FontManager::refreshAvailableFontsLocked()
    {
        _availableFonts = discoverFonts(
            getFontDirectory(Environment::PathId::fonts),
            getFontDirectory(Environment::PathId::userFonts));
    }

    std::vector<FontDescriptor> FontManager::getAvailableFonts() const
    {
        std::lock_guard<std::mutex> lock(_mutex);
        ensureInitializedLocked();
        return _availableFonts;
    }

    bool FontManager::setActiveFont(const std::string& fileName)
    {
        std::lock_guard<std::mutex> lock(_mutex);
        ensureInitializedLocked();
        return setActiveFontLocked(fileName);
    }

    bool FontManager::setActiveFontLocked(const std::string& fileName)
    {
        if (fileName.empty())
        {
            loadFallbackFont();
            return false;
        }

        for (const auto& descriptor : _availableFonts)
        {
            if (descriptor.fileName == fileName)
            {
                if (tryLoadFont(descriptor))
                {
                    return true;
                }
                break;
            }
        }

        const auto bundledDir = getFontDirectory(Environment::PathId::fonts);
        if (const auto familyDir = findBundledFamilyDirectory(bundledDir, fileName); !familyDir.empty())
        {
            FontDescriptor descriptor;
            descriptor.fileName = fileName;
            descriptor.displayName = fileName;
            descriptor.path = familyDir;
            descriptor.isBundledFamily = true;
            if (tryLoadFont(descriptor))
            {
                return true;
            }
        }

        if (const auto bundledPath = findFontFileInDirectory(bundledDir, fileName); !bundledPath.empty())
        {
            if (tryLoadFontFile(bundledPath, fileName, makeDisplayName(bundledPath)))
            {
                return true;
            }
        }

        const auto userDir = getFontDirectory(Environment::PathId::userFonts);
        if (const auto userPath = findFontFileInDirectory(userDir, fileName); !userPath.empty())
        {
            if (tryLoadFontFile(userPath, fileName, makeDisplayName(userPath)))
            {
                return true;
            }
        }

        Logging::warn("Failed to load font '{}', falling back to default font", fileName);
        loadFallbackFont();
        return false;
    }

    std::shared_ptr<const FontFace> FontManager::getActiveFont() const
    {
        std::lock_guard<std::mutex> lock(_mutex);
        ensureInitializedLocked();
        if (_activeFont == nullptr)
        {
            const_cast<FontManager*>(this)->loadFallbackFont();
        }
        return _activeFont;
    }

    void FontManager::setFontScale(float scale)
    {
        std::lock_guard<std::mutex> lock(_mutex);
        ensureInitializedLocked();

        scale = std::clamp(scale, kMinFontScale, kMaxFontScale);
        if (scale == _fontScale)
        {
            return;
        }

        _fontScale = scale;
        reloadActiveFontLocked();
    }

    float FontManager::getFontScale() const
    {
        std::lock_guard<std::mutex> lock(_mutex);
        ensureInitializedLocked();
        return _fontScale;
    }

    void FontManager::setFontOffset(int32_t x, int32_t y)
    {
        std::lock_guard<std::mutex> lock(_mutex);
        ensureInitializedLocked();

        _fontOffset.x = std::clamp(x, kMinFontOffset, kMaxFontOffset);
        _fontOffset.y = std::clamp(y, kMinFontOffset, kMaxFontOffset);
    }

    FontOffset FontManager::getFontOffset() const
    {
        std::lock_guard<std::mutex> lock(_mutex);
        ensureInitializedLocked();
        return _fontOffset;
    }

    void FontManager::reloadActiveFontLocked()
    {
        const auto activeFileName = _activeFileName;
        if (activeFileName.empty() || !setActiveFontLocked(activeFileName))
        {
            loadFallbackFont();
        }
    }

    std::string FontManager::getActiveFontFileName() const
    {
        std::lock_guard<std::mutex> lock(_mutex);
        ensureInitializedLocked();
        return _activeFileName;
    }

    std::string FontManager::getActiveFontDisplayName() const
    {
        std::lock_guard<std::mutex> lock(_mutex);
        ensureInitializedLocked();
        return _activeDisplayName;
    }

    bool FontManager::tryLoadFont(const FontDescriptor& descriptor)
    {
        if (!_ttfInitialized)
        {
            return false;
        }

        if (descriptor.isBundledFamily)
        {
            const auto sources = makeBundledSources(descriptor.path);
            if (!hasAllSources(sources))
            {
                return false;
            }

            auto face = TrueTypeFontFace::create(sources, _fontScale);
            if (face == nullptr)
            {
                return false;
            }

            _activeFont = std::shared_ptr<FontFace>(std::move(face));
            _activeFileName = descriptor.fileName;
            _activeDisplayName = descriptor.displayName;
            return true;
        }

        return tryLoadFontFile(descriptor.path, descriptor.fileName, descriptor.displayName);
    }

    bool FontManager::tryLoadFontFile(const fs::path& path, const std::string& fileName, const std::string& displayName)
    {
        if (!_ttfInitialized)
        {
            return false;
        }

        std::error_code ec;
        if (!fs::is_regular_file(path, ec))
        {
            return false;
        }

        auto face = TrueTypeFontFace::create(makeSingleFileSources(path), _fontScale);
        if (face == nullptr)
        {
            return false;
        }

        _activeFont = std::shared_ptr<FontFace>(std::move(face));
        _activeFileName = fileName;
        _activeDisplayName = displayName;
        return true;
    }

    void FontManager::loadFallbackFont()
    {
        for (const auto& descriptor : _availableFonts)
        {
            if (descriptor.fileName == kDefaultFontFileName)
            {
                if (tryLoadFont(descriptor))
                {
                    return;
                }
                break;
            }
        }

        const auto bundledDir = getFontDirectory(Environment::PathId::fonts);
        if (const auto familyDir = findBundledFamilyDirectory(bundledDir, kDefaultFontFileName); !familyDir.empty())
        {
            const auto sources = makeBundledSources(familyDir);
            if (hasAllSources(sources))
            {
                if (auto face = TrueTypeFontFace::create(sources, _fontScale))
                {
                    _activeFont = std::shared_ptr<FontFace>(std::move(face));
                    _activeFileName = kDefaultFontFileName;
                    _activeDisplayName = kDefaultFontFileName;
                    return;
                }
            }
        }

        Logging::warn("Unable to load default font '{}', using null font face", kDefaultFontFileName);
        _activeFont = std::make_shared<NullFontFace>();
        _activeFileName.clear();
        _activeDisplayName.clear();
    }
}
