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

        fs::path findBundledStyleFile(const fs::path& fontsDir, const char* styleName)
        {
            for (const auto* subDir : { "ttf", "otf" })
            {
                for (const auto* extension : { ".ttf", ".otf" })
                {
                    auto candidate = fontsDir / subDir / (std::string(styleName) + extension);
                    std::error_code ec;
                    if (fs::is_regular_file(candidate, ec))
                    {
                        return candidate;
                    }
                }
            }
            return {};
        }

        TrueTypeFontSources makeBundledSources(const fs::path& fontsDir)
        {
            TrueTypeFontSources sources{};
            for (size_t i = 0; i < sources.size(); ++i)
            {
                sources[i].path = findBundledStyleFile(fontsDir, kBundledStyleFiles[i]);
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
    }

    FontManager& FontManager::get()
    {
        static FontManager instance;
        return instance;
    }

    void FontManager::initialize()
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

        refreshAvailableFonts();

        const auto& configuredFont = Config::get().font;
        if (!configuredFont.empty() && setActiveFont(configuredFont))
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

    void FontManager::ensureInitialized() const
    {
        if (!_initialized)
        {
            const_cast<FontManager*>(this)->initialize();
        }
    }

    void FontManager::refreshAvailableFonts()
    {
        _availableFonts.clear();

        const auto bundledDir = getFontDirectory(Environment::PathId::fonts);
        if (!bundledDir.empty() && hasAllSources(makeBundledSources(bundledDir)))
        {
            FontDescriptor descriptor;
            descriptor.fileName = kDefaultFontFileName;
            descriptor.displayName = kDefaultFontFileName;
            descriptor.path = bundledDir;
            descriptor.isBundledFamily = true;
            _availableFonts.push_back(std::move(descriptor));
        }

        std::unordered_set<std::string> seen;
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

            fs::directory_iterator it(directory, ec);
            const fs::directory_iterator end;
            while (!ec && it != end)
            {
                const auto& entry = *it;
                if (entry.is_regular_file(ec) && isFontFile(entry.path()))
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
                        _availableFonts.push_back(std::move(descriptor));
                    }
                }
                it.increment(ec);
            }
        };

        addFontsFromDirectory(bundledDir, false);
        addFontsFromDirectory(getFontDirectory(Environment::PathId::userFonts), true);

        std::sort(_availableFonts.begin(), _availableFonts.end(), [](const FontDescriptor& lhs, const FontDescriptor& rhs) {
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
    }

    const std::vector<FontDescriptor>& FontManager::getAvailableFonts() const
    {
        ensureInitialized();
        return _availableFonts;
    }

    bool FontManager::setActiveFont(const std::string& fileName)
    {
        ensureInitialized();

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
        if (!bundledDir.empty())
        {
            const auto bundledPath = bundledDir / fileName;
            if (tryLoadFontFile(bundledPath, fileName, makeDisplayName(bundledPath)))
            {
                return true;
            }
        }

        const auto userDir = getFontDirectory(Environment::PathId::userFonts);
        if (!userDir.empty())
        {
            const auto userPath = userDir / fileName;
            if (tryLoadFontFile(userPath, fileName, makeDisplayName(userPath)))
            {
                return true;
            }
        }

        Logging::warn("Failed to load font '{}', falling back to default font", fileName);
        loadFallbackFont();
        return false;
    }

    const FontFace& FontManager::getActiveFont() const
    {
        ensureInitialized();
        if (_activeFont == nullptr)
        {
            const_cast<FontManager*>(this)->loadFallbackFont();
        }
        return *_activeFont;
    }

    std::string FontManager::getActiveFontFileName() const
    {
        ensureInitialized();
        return _activeFileName;
    }

    std::string FontManager::getActiveFontDisplayName() const
    {
        ensureInitialized();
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

            auto face = TrueTypeFontFace::create(sources);
            if (face == nullptr)
            {
                return false;
            }

            _activeFont = std::move(face);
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

        auto face = TrueTypeFontFace::create(makeSingleFileSources(path));
        if (face == nullptr)
        {
            return false;
        }

        _activeFont = std::move(face);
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
        if (!bundledDir.empty())
        {
            const auto sources = makeBundledSources(bundledDir);
            if (hasAllSources(sources))
            {
                if (auto face = TrueTypeFontFace::create(sources))
                {
                    _activeFont = std::move(face);
                    _activeFileName = kDefaultFontFileName;
                    _activeDisplayName = kDefaultFontFileName;
                    return;
                }
            }
        }

        Logging::warn("Unable to load default font '{}', using null font face", kDefaultFontFileName);
        _activeFont = std::make_unique<NullFontFace>();
        _activeFileName.clear();
        _activeDisplayName.clear();
    }
}
