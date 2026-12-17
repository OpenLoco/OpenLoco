#include "Ui/RendererPlugins.h"
#include "Config.h"
#include "Graphics/Gfx.h"
#include "Graphics/PaletteMap.h"
#include "Graphics/RenderTarget.h"
#include "Graphics/SoftwareDrawingContext.h"
#include "Logging.h"
#include "Map/SurfaceElement.h"
#include "Map/TileElementEntry.h"
#include "Map/TileManager.h"
#include "Paint/Paint.h"
#include "Ui.h"
#include "Ui/RendererPluginApi.h"
#include "Ui/ViewportInteraction.h"
#include "Ui/Window.h"
#include "Ui/WindowManager.h"
#include "Viewport.hpp"

#include <OpenLoco/Platform/Platform.h>
#include <SDL3/SDL_loadso.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

using namespace OpenLoco::Diagnostics;

namespace OpenLoco::Ui::RendererPlugins
{
    namespace
    {
        constexpr int32_t kMaxImageSize = 1024;

        // ---------- The host ----------

        const Gfx::G1Element* imageElement(uint32_t image)
        {
            const auto* g1 = Gfx::getG1Element(ImageId::fromUInt32(image).getIndex());
            if (g1 == nullptr || g1->width <= 0 || g1->height <= 0 || g1->width > kMaxImageSize || g1->height > kMaxImageSize || g1->offset == nullptr)
            {
                return nullptr;
            }
            return g1;
        }

        // As PaletteMap::getForImage blends it
        void setBlending(uint32_t image, OpenLocoRendererImageInfo& info)
        {
            const auto id = ImageId::fromUInt32(image);
            if (id.isBlended())
            {
                info.flags = OPENLOCO_RENDERER_IMAGE_BLENDED | (id.hasPrimary() ? OPENLOCO_RENDERER_IMAGE_BLEND_SOURCE : 0);
                if (const auto map = Gfx::PaletteMap::getForColour(id.getTranslucency()); map.has_value())
                {
                    info.blend_maps = map->data();
                    info.blend_maps_size = static_cast<uint32_t>(map->size());
                }
            }
        }

        uint32_t getFullImage(uint32_t image, OpenLocoRendererImageInfo* info)
        {
            const auto* g1 = imageElement(image);
            if (g1 == nullptr || info == nullptr)
            {
                return 0;
            }
            *info = {};
            info->width = g1->width;
            info->height = g1->height;
            info->x_offset = g1->xOffset;
            info->y_offset = g1->yOffset;
            setBlending(image, *info);
            return 1;
        }

        // As the frame draws it at the zoom, pos in view units
        void drawAt(Gfx::RenderTarget& rt, ZoomLevel zoom, Ui::Point pos, uint32_t image, uint32_t mask)
        {
            Gfx::SoftwareDrawingContext drawingCtx;
            const auto id = ImageId::fromUInt32(image);
            drawingCtx.pushRenderTarget(rt);
            if (mask != 0)
            {
                drawingCtx.drawImageMasked(zoom, pos, id, ImageId::fromUInt32(mask));
            }
            else if (id.isBlended())
            {
                // Its own indices: where it covers and which map remaps there
                drawingCtx.drawImage(zoom, pos, ImageId(id.getIndex()));
            }
            else
            {
                drawingCtx.drawImage(zoom, pos, id);
            }
            drawingCtx.popRenderTarget();
        }

        // The zoomed pixels it can cover from (x >> zoom, y >> zoom), two to spare each side for rounding
        struct ZoomedBox
        {
            int32_t left, top, width, height;
        };

        std::optional<ZoomedBox> zoomedBox(uint32_t image, uint32_t zoom, int32_t x, int32_t y)
        {
            const auto* g1 = imageElement(image);
            if (g1 == nullptr || zoom < 1 || zoom > 3)
            {
                return std::nullopt;
            }
            const int32_t left = x + g1->xOffset, top = y + g1->yOffset;
            const int32_t spare = 2, round = (1 << zoom) - 1;
            const int32_t x0 = ((left - round) >> zoom) - spare, x1 = ((left + g1->width + round) >> zoom) + spare;
            const int32_t y0 = ((top - round) >> zoom) - spare, y1 = ((top + g1->height + round) >> zoom) + spare;
            return ZoomedBox{ x0 - (x >> zoom), y0 - (y >> zoom), x1 - x0, y1 - y0 };
        }

        void drawZoomed(uint32_t image, uint32_t mask, uint32_t zoom, int32_t x, int32_t y, const ZoomedBox& box, uint8_t* pixels, uint32_t pitch)
        {
            Gfx::RenderTarget rt{};
            rt.bits = pixels;
            rt.x = (x >> zoom) + box.left;
            rt.y = (y >> zoom) + box.top;
            rt.width = box.width;
            rt.height = box.height;
            rt.pitch = static_cast<int32_t>(pitch) - box.width;
            drawAt(rt, static_cast<ZoomLevel>(zoom), { x, y }, image, mask);
        }

        uint32_t getZoomedImage(uint32_t image, uint32_t mask, uint32_t zoom, int32_t x, int32_t y, OpenLocoRendererImageInfo* info)
        {
            const auto box = zoomedBox(image, zoom, x, y);
            if (!box.has_value() || info == nullptr)
            {
                return 0;
            }
            // Drawn to find whether the zoom draws any of it
            std::vector<uint8_t> pixels(static_cast<size_t>(box->width) * box->height);
            drawZoomed(image, mask, zoom, x, y, *box, pixels.data(), static_cast<uint32_t>(box->width));
            if (std::all_of(pixels.begin(), pixels.end(), [](uint8_t index) { return index == 0; }))
            {
                return 0;
            }
            *info = {};
            info->width = static_cast<int16_t>(box->width);
            info->height = static_cast<int16_t>(box->height);
            info->x_offset = static_cast<int16_t>(box->left);
            info->y_offset = static_cast<int16_t>(box->top);
            setBlending(image, *info);
            return 1;
        }

        void drawZoomedImage(uint32_t image, uint32_t mask, uint32_t zoom, int32_t x, int32_t y, uint8_t* pixels, uint32_t pitch)
        {
            const auto box = zoomedBox(image, zoom, x, y);
            if (!box.has_value() || pixels == nullptr || pitch < static_cast<uint32_t>(box->width))
            {
                return;
            }
            drawZoomed(image, mask, zoom, x, y, *box, pixels, pitch);
        }

        void drawFullImage(uint32_t image, uint32_t mask, uint8_t* pixels, uint32_t pitch)
        {
            const auto* g1 = imageElement(image);
            if (g1 == nullptr || pixels == nullptr || pitch < static_cast<uint32_t>(g1->width))
            {
                return;
            }
            Gfx::RenderTarget rt{};
            rt.bits = pixels;
            rt.x = g1->xOffset;
            rt.y = g1->yOffset;
            rt.width = g1->width;
            rt.height = g1->height;
            rt.pitch = static_cast<int32_t>(pitch) - g1->width;
            drawAt(rt, ZoomLevel::full, { 0, 0 }, image, mask);
        }

        uint32_t getImage(uint32_t image, uint32_t mask, uint32_t zoom, int32_t x, int32_t y, OpenLocoRendererImageInfo* info)
        {
            return zoom == 0 ? getFullImage(image, info) : getZoomedImage(image, mask, zoom, x, y, info);
        }

        void drawImage(uint32_t image, uint32_t mask, uint32_t zoom, int32_t x, int32_t y, uint8_t* pixels, uint32_t pitch)
        {
            if (zoom == 0)
            {
                drawFullImage(image, mask, pixels, pitch);
            }
            else
            {
                drawZoomedImage(image, mask, zoom, x, y, pixels, pitch);
            }
        }

        // The surface's height at a world position, as drawn: its corners' heights, the tile folded along the diagonal
        // whose ends are level (the lower, for a valley). TileManager::getHeight estimates within a tile (on the raised
        // half of a corner-down slope it is a step high).
        int32_t getLandHeight(int32_t x, int32_t y)
        {
            const auto pos = World::Pos2{ static_cast<coord_t>(x), static_cast<coord_t>(y) };
            if ((unsigned)pos.x >= (World::kMapWidth - 1) || (unsigned)pos.y >= (World::kMapHeight - 1))
            {
                return World::TileManager::getHeight(pos).landHeight;
            }
            const auto* surface = World::TileManager::get(pos).surface();
            if (surface == nullptr)
            {
                return World::TileManager::getHeight(pos).landHeight;
            }
            // South (0, 0), east (32, 0), north (32, 32) and west (0, 32)
            constexpr uint8_t kCorners[4] = { World::SurfaceSlope::CornerUp::south, World::SurfaceSlope::CornerUp::east,
                                              World::SurfaceSlope::CornerUp::north, World::SurfaceSlope::CornerUp::west };
            int32_t h[4];
            for (int i = 0; i < 4; i++)
            {
                h[i] = World::TileManager::getSurfaceCornerDownHeight(*surface, kCorners[i]) * World::kSmallZStep;
            }
            const float fx = (pos.x & 31) / 32.0f, fy = (pos.y & 31) / 32.0f;
            const auto level = [&](int a, int b) { return std::make_pair(std::abs(h[a] - h[b]), h[a] + h[b]); };
            float height;
            if (level(1, 3) < level(0, 2))
            {
                // Folded along east-west: the south half and the north half
                height = fx + fy <= 1.0f ? h[0] + (h[1] - h[0]) * fx + (h[3] - h[0]) * fy
                                         : h[2] + (h[3] - h[2]) * (1.0f - fx) + (h[1] - h[2]) * (1.0f - fy);
            }
            else
            {
                // Folded along south-north: the east half and the west half
                height = fx >= fy ? h[1] + (h[0] - h[1]) * (1.0f - fx) + (h[2] - h[1]) * fy
                                  : h[3] + (h[2] - h[3]) * fx + (h[0] - h[3]) * (1.0f - fy);
            }
            return static_cast<int32_t>(std::lround(height));
        }

        const OpenLocoRendererPlugin* _activePlugin = nullptr; // the plugin whose renderer is created

        uint32_t getOptionChoiceForPlugin(const char* optionId)
        {
            const auto* plugin = _activePlugin;
            if (plugin == nullptr || optionId == nullptr)
            {
                return 0;
            }
            for (uint32_t i = 0; plugin->options != nullptr && i < plugin->option_count; i++)
            {
                const auto& option = plugin->options[i];
                if (option.id == nullptr || option.choice_count < 2 || std::strcmp(option.id, optionId) != 0)
                {
                    continue;
                }
                const auto& saved = Config::get().rendererOptions;
                const auto it = saved.find(std::string(plugin->id) + "." + optionId);
                if (it != saved.end() && it->second >= 0 && static_cast<uint32_t>(it->second) < option.choice_count)
                {
                    return static_cast<uint32_t>(it->second);
                }
                return std::min(option.default_choice, option.choice_count - 1);
            }
            return 0;
        }

        void getPalette(uint8_t* rgba)
        {
            if (rgba == nullptr)
            {
                return;
            }
            const auto palette = Gfx::getRgbaPalette();
            for (size_t i = 0; i < 256; i++)
            {
                const auto entry = i < palette.size() ? palette[i] : Gfx::PaletteEntry{};
                rgba[i * 4 + 0] = entry.r;
                rgba[i * 4 + 1] = entry.g;
                rgba[i * 4 + 2] = entry.b;
                rgba[i * 4 + 3] = i == 0 ? 0 : 0xFF;
            }
        }

        const OpenLocoRendererHost kHost = { sizeof(OpenLocoRendererHost), getImage, drawImage, getLandHeight, getOptionChoiceForPlugin, getPalette };

        // ---------- Finding plugins ----------

        // Every library in the renderers folder that answers the API, kept loaded
        std::vector<const OpenLocoRendererPlugin*> discover()
        {
            std::vector<const OpenLocoRendererPlugin*> plugins;
            std::vector<std::filesystem::path> files;
            std::error_code ec;
            for (auto it = std::filesystem::directory_iterator(Platform::getUserDirectory() / "renderers", ec); !ec && it != std::filesystem::directory_iterator(); it.increment(ec))
            {
                const auto extension = it->path().extension();
                if (extension == ".dylib" || extension == ".so" || extension == ".dll")
                {
                    files.push_back(it->path());
                }
            }
            std::sort(files.begin(), files.end());

            for (const auto& file : files)
            {
                const auto path = file.u8string();
                const auto reject = [&](const char* reason) {
                    Logging::warn("Not using renderer plugin {}: {}", path.c_str(), reason);
                };
                auto* library = SDL_LoadObject(reinterpret_cast<const char*>(path.c_str()));
                if (library == nullptr)
                {
                    reject(SDL_GetError());
                    continue;
                }
                const auto entry = reinterpret_cast<OpenLocoRendererPluginFn>(SDL_LoadFunction(library, OPENLOCO_RENDERER_PLUGIN_SYMBOL));
                const auto* api = entry != nullptr ? entry(OPENLOCO_RENDERER_API_VERSION) : nullptr;
                if (api == nullptr || api->struct_size < sizeof(OpenLocoRendererPlugin) || api->id == nullptr || api->name == nullptr || api->create == nullptr || api->destroy == nullptr || api->update == nullptr
                    || api->wants_viewport == nullptr || api->get_overscan == nullptr || api->draw_viewport == nullptr || api->last_error == nullptr)
                {
                    reject("not a renderer plugin for this version of the game");
                    SDL_UnloadObject(library);
                    continue;
                }
                const bool known = std::any_of(plugins.begin(), plugins.end(), [&](const auto* p) { return std::strcmp(p->id, api->id) == 0; });
                if (known)
                {
                    reject("another plugin has its id");
                    SDL_UnloadObject(library);
                    continue;
                }
                Logging::info("Renderer plugin '{}' ({}) from {}", api->name, api->id, path.c_str());
                plugins.push_back(api);
            }
            return plugins;
        }

        const std::vector<const OpenLocoRendererPlugin*>& plugins()
        {
            static const std::vector<const OpenLocoRendererPlugin*> plugins = discover();
            return plugins;
        }

        double now()
        {
            using namespace std::chrono;
            return duration<double>(steady_clock::now().time_since_epoch()).count();
        }

        const Viewport* mainViewport()
        {
            const auto* main = WindowManager::getMainWindow();
            return main != nullptr ? main->viewports[0] : nullptr;
        }

        // view_x, view_y: its top-left pixel as the game paints it
        OpenLocoRendererView makeView(const Viewport& viewport)
        {
            OpenLocoRendererView view{};
            view.struct_size = sizeof(view);
            view.rotation = static_cast<uint32_t>(viewport.getRotation());
            view.zoom = static_cast<int8_t>(viewport.zoom);
            view.view_x = viewport.zoom.applyTo(viewport.zoom.applyInversedTo(viewport.viewX));
            view.view_y = viewport.zoom.applyTo(viewport.zoom.applyInversedTo(viewport.viewY));
            view.width = static_cast<uint32_t>(viewport.width);
            view.height = static_cast<uint32_t>(viewport.height);
            return view;
        }

        // ---------- The chosen plugin's renderer ----------

        constexpr uint32_t kMaxFailures = 60; // failed draws in a row before the game stops using the plugin

        class Active
        {
            const OpenLocoRendererPlugin* _api = nullptr;
            void* _renderer = nullptr;
            std::string _id; // Config::rendererPlugin
            uint32_t _imageGeneration = 0;
            uint32_t _failures = 0; // in a row
            bool _wantsViewport = false;
            bool _shown = false; // the plugin drew the last frame
            std::vector<OpenLocoRendererPaintedImage> _images;
            std::vector<OpenLocoRendererColumn> _columns;

            // The game's view replaces the plugin's last frame
            void showGame()
            {
                if (_shown)
                {
                    Gfx::invalidateScreen();
                }
                _shown = false;
            }

            void askWantsViewport()
            {
                _wantsViewport = _renderer != nullptr && _api->wants_viewport(_renderer) != 0;
                if (!_wantsViewport)
                {
                    showGame();
                }
            }

            void follow()
            {
                const auto& id = Config::get().rendererPlugin;
                if (id == _id)
                {
                    return;
                }
                stop();
                _id = id;
                _failures = 0;
                for (const auto& plugin : plugins())
                {
                    if (plugin->id == id)
                    {
                        _api = plugin;
                        _activePlugin = plugin;
                        _renderer = _api->create(&kHost);
                        if (_renderer == nullptr)
                        {
                            Logging::warn("Renderer plugin {} didn't start", id);
                            _api = nullptr;
                            _activePlugin = nullptr;
                        }
                    }
                }
            }

        public:
            void stop(bool applyPendingRotation = true)
            {
                if (_renderer != nullptr)
                {
                    const auto rotation = _api->destroy(_renderer);
                    if (applyPendingRotation && rotation != 0)
                    {
                        WindowManager::rotateMainView(rotation);
                    }
                }
                _api = nullptr;
                _renderer = nullptr;
                _activePlugin = nullptr;
                _wantsViewport = false;
                showGame();
            }

            void update()
            {
                if (_failures >= kMaxFailures)
                {
                    Logging::warn("Renderer plugin {} failed {} frames in a row: using the game's renderer", _id, kMaxFailures);
                    stop();
                    _failures = 0;
                }
                follow();
                if (_renderer != nullptr)
                {
                    const auto* viewport = mainViewport();
                    const auto view = viewport != nullptr ? makeView(*viewport) : OpenLocoRendererView{};
                    const auto rotation = _api->update(_renderer, viewport != nullptr ? &view : nullptr, now());
                    if (rotation != 0)
                    {
                        WindowManager::rotateMainView(rotation);
                    }
                }
                askWantsViewport();
            }

            bool beginRotation(int32_t direction)
            {
                if (_renderer == nullptr || _api->begin_rotation == nullptr || mainViewport() == nullptr)
                {
                    return false;
                }
                const bool deferred = _api->begin_rotation(_renderer, direction, now()) != 0;
                askWantsViewport();
                return deferred;
            }

            const Viewport* drawnViewport() const
            {
                return _wantsViewport ? mainViewport() : nullptr;
            }

            Ui::Point getOverscan(const Viewport& viewport)
            {
                int32_t x = 0, y = 0;
                if (_renderer != nullptr)
                {
                    _api->get_overscan(_renderer, static_cast<uint32_t>(viewport.width), static_cast<uint32_t>(viewport.height), &x, &y);
                }
                return { std::clamp(x, 0, viewport.width), std::clamp(y, 0, viewport.height) };
            }

            bool drawViewport(const Viewport& viewport, const Paint::PaintRecordedColumn* columns, size_t columnCount, const Gfx::RenderTarget& rt, PaletteIndex_t backing)
            {
                _shown = false;
                if (_renderer == nullptr)
                {
                    return false;
                }

                _images.clear();
                for (size_t c = 0; c < columnCount; c++)
                {
                    for (const auto& image : columns[c].images)
                    {
                        const auto& ps = *image.ps;
                        OpenLocoRendererPaintedImage out{};
                        out.image = image.image.toUInt32();
                        out.mask = image.isMasked ? image.maskImage.toUInt32() : 0;
                        out.x = image.pos.x;
                        out.y = image.pos.y;
                        out.bounds_min[0] = ps.bounds.mins.x;
                        out.bounds_min[1] = ps.bounds.mins.y;
                        out.bounds_min[2] = ps.bounds.mins.z;
                        out.bounds_max[0] = ps.bounds.maxs.x;
                        out.bounds_max[1] = ps.bounds.maxs.y;
                        out.bounds_max[2] = ps.bounds.maxs.z;
                        const auto* surface = ps.type == ViewportInteraction::InteractionItem::surface && ps.tileElement != nullptr
                            ? ps.tileElement->as<World::SurfaceElement>()
                            : nullptr;
                        if (surface != nullptr)
                        {
                            out.flags = OPENLOCO_RENDERER_PAINTED_SURFACE;
                            out.tile_x = ps.mapPos.x;
                            out.tile_y = ps.mapPos.y;
                            out.base_height = surface->baseHeight();
                        }
                        _images.push_back(out);
                    }
                }
                _columns.clear();
                size_t first = 0;
                for (size_t c = 0; c < columnCount; c++)
                {
                    const auto count = columns[c].images.size();
                    _columns.push_back({ columns[c].left, columns[c].top, columns[c].right, columns[c].bottom, _images.data() + first, static_cast<uint32_t>(count) });
                    first += count;
                }

                const auto view = makeView(viewport);
                OpenLocoRendererFrame frame{};
                frame.struct_size = sizeof(frame);
                frame.view = &view;
                frame.columns = _columns.data();
                frame.column_count = static_cast<uint32_t>(_columns.size());
                frame.viewport_x = viewport.x;
                frame.viewport_y = viewport.y;
                frame.frame_width = static_cast<uint32_t>(Ui::width());
                frame.frame_height = static_cast<uint32_t>(Ui::height());
                frame.image_generation = _imageGeneration;
                frame.backing = backing;
                if (_api->draw_viewport(_renderer, &frame, rt.bits, static_cast<uint32_t>(rt.width + rt.pitch), now()) != 0)
                {
                    _failures = 0;
                    _shown = true;
                    return true;
                }
                // Logs the first of a run; update stops using the plugin after kMaxFailures
                if (_failures++ == 0)
                {
                    const char* error = _api->last_error(_renderer);
                    Logging::warn("Renderer plugin {}: {}", _id, error != nullptr ? error : "failed");
                }
                return false;
            }

            void invalidateImages()
            {
                _imageGeneration++;
            }
        };

        Active& active()
        {
            static Active active;
            return active;
        }
    }

    void update()
    {
        active().update();
    }

    void shutdown()
    {
        active().stop(false);
    }

    bool beginRotation(int32_t direction)
    {
        return active().beginRotation(direction);
    }

    bool drawsViewport(const Viewport* viewport)
    {
        const Viewport* drawn = active().drawnViewport();
        return drawn != nullptr && (viewport == nullptr || viewport == drawn);
    }

    Ui::Point getOverscan(const Viewport& viewport)
    {
        return active().getOverscan(viewport);
    }

    bool drawViewport(const Viewport& viewport, const Paint::PaintRecordedColumn* columns, size_t columnCount, const Gfx::RenderTarget& rt, PaletteIndex_t backing)
    {
        return active().drawViewport(viewport, columns, columnCount, rt, backing);
    }

    void invalidateImages()
    {
        active().invalidateImages();
    }
}
