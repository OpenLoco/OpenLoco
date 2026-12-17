#include "Graphics/SoftwareDrawingEngine.h"
#include "Config.h"
#include "Graphics/FPSCounter.h"
#include "Graphics/RenderTarget.h"
#include "Logging.h"
#include "Ui.h"
#include "Ui/RendererPlugins.h"
#include "Ui/WindowManager.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdlib>

using namespace OpenLoco::Gfx;
using namespace OpenLoco::Ui;
using namespace OpenLoco::Diagnostics;

namespace OpenLoco::Gfx
{
    using SetPaletteFunc = void (*)(const PaletteEntry* palette, int32_t index, int32_t count);

    // TODO: Move into the renderer.
    // 0x0050B884
    static RenderTarget _screenRT{};
    // 0x0050B894
    static Ui::ScreenInfo _screenInfo;

    SoftwareDrawingEngine::SoftwareDrawingEngine()
    {
        RenderTarget rtDummy{};
        _ctx.pushRenderTarget(rtDummy);
    }

    SoftwareDrawingEngine::~SoftwareDrawingEngine()
    {

        // Free textures
        if (_screenTexture != nullptr)
        {
            SDL_DestroyTexture(_screenTexture);
            _screenTexture = nullptr;
        }
        if (_scaledScreenTexture != nullptr)
        {
            SDL_DestroyTexture(_scaledScreenTexture);
            _scaledScreenTexture = nullptr;
        }

        // Free surfaces
        if (_screenSurface != nullptr)
        {
            SDL_DestroySurface(_screenSurface);
            _screenSurface = nullptr;
        }
        if (_screenRGBASurface != nullptr)
        {
            SDL_DestroySurface(_screenRGBASurface);
            _screenRGBASurface = nullptr;
        }

        // Free palette
        if (_palette != nullptr)
        {
            SDL_DestroyPalette(_palette);
            _palette = nullptr;
        }

        // Free renderer
        if (_renderer != nullptr)
        {
            SDL_DestroyRenderer(_renderer);
            _renderer = nullptr;
            _screenRT.bits = nullptr;
        }
    }

    void SoftwareDrawingEngine::initialize(SDL_Window* window)
    {
        _renderer = SDL_CreateRenderer(window, nullptr);
        if (_renderer == nullptr)
        {
            // Try to fallback to software renderer.
            Logging::warn("Hardware acceleration not available, falling back to software renderer.");

            _renderer = SDL_CreateRenderer(window, "software");
            if (_renderer == nullptr)
            {
                Logging::error("Unable to create software renderer: {}", SDL_GetError());
                std::abort();
            }
        }

        _window = window;
        createPalette();
    }

    void SoftwareDrawingEngine::resize(const int32_t width, const int32_t height)
    {
        // Scale the width and height by configured scale factor
        const auto scaleFactor = Config::get().scaleFactor;
        const auto scaledWidth = (int32_t)(width / scaleFactor);
        const auto scaledHeight = (int32_t)(height / scaleFactor);

        // Release old resources.
        if (_screenSurface != nullptr)
        {
            SDL_DestroySurface(_screenSurface);
        }
        if (_screenRGBASurface != nullptr)
        {
            SDL_DestroySurface(_screenRGBASurface);
        }

        if (_screenTexture != nullptr)
        {
            SDL_DestroyTexture(_screenTexture);
            _screenTexture = nullptr;
        }

        if (_scaledScreenTexture != nullptr)
        {
            SDL_DestroyTexture(_scaledScreenTexture);
            _scaledScreenTexture = nullptr;
        }

        SDL_PixelFormat outputFormat = SDL_GetWindowPixelFormat(_window);
        if (outputFormat == SDL_PIXELFORMAT_UNKNOWN)
        {
            Logging::error("SDL_GetWindowPixelFormat failed: {}", SDL_GetError());
            return;
        }

        // Surfaces.
        _screenSurface = SDL_CreateSurface(scaledWidth, scaledHeight, SDL_PIXELFORMAT_INDEX8);
        if (_screenSurface == nullptr)
        {
            Logging::error("SDL_CreateRGBSurface (_screenSurface) failed: {}", SDL_GetError());
            return;
        }

        _screenRGBASurface = SDL_CreateSurface(scaledWidth, scaledHeight, outputFormat);
        if (_screenRGBASurface == nullptr)
        {
            Logging::error("SDL_CreateRGBSurface (_screenRGBASurface) failed: {}", SDL_GetError());
            return;
        }

        if (!SDL_SetSurfaceBlendMode(_screenRGBASurface, SDL_BLENDMODE_NONE))
        {
            Logging::error("SDL_SetSurfaceBlendMode (_screenRGBASurface) failed: {}", SDL_GetError());
        }
        if (!SDL_SetSurfacePalette(_screenSurface, _palette))
        {
            Logging::error("SDL_SetSurfacePalette (_screenSurface) failed: {}", SDL_GetError());
        }

        _screenTexture = SDL_CreateTexture(_renderer, outputFormat, SDL_TEXTUREACCESS_STREAMING, scaledWidth, scaledHeight);
        if (_screenTexture == nullptr)
        {
            Logging::error("SDL_CreateTexture (_screenTexture) failed: {}", SDL_GetError());
            return;
        }

        // Keep the palette buffer crisp when scaling the software-rendered frame.
        if (!SDL_SetTextureScaleMode(_screenTexture, SDL_SCALEMODE_NEAREST))
        {
            Logging::error("SDL_SetTextureScaleMode (_screenTexture) failed: {}", SDL_GetError());
        }

        if (scaleFactor > 1.0f)
        {
            const auto scale = std::ceil(scaleFactor);

            _scaledScreenTexture = SDL_CreateTexture(_renderer, outputFormat, SDL_TEXTUREACCESS_TARGET, width * scale, height * scale);
            if (_scaledScreenTexture == nullptr)
            {
                Logging::error("SDL_CreateTexture (_scaledScreenTexture) failed: {}", SDL_GetError());
                return;
            }

            if (!SDL_SetTextureScaleMode(_scaledScreenTexture, SDL_SCALEMODE_LINEAR))
            {
                Logging::error("SDL_SetTextureScaleMode (_scaledScreenTexture) failed: {}", SDL_GetError());
            }
        }

        int32_t pitch = _screenSurface->pitch;

        RenderTarget& rt = _screenRT;
        if (rt.bits != nullptr)
        {
            delete[] rt.bits;
        }
        rt.bits = new uint8_t[pitch * scaledHeight];
        rt.width = scaledWidth;
        rt.height = scaledHeight;
        rt.pitch = pitch - scaledWidth;

        _screenInfo.width = scaledWidth;
        _screenInfo.height = scaledHeight;
        _screenInfo.width_2 = scaledWidth;
        _screenInfo.height_2 = scaledHeight;
        _screenInfo.width_3 = scaledWidth;
        _screenInfo.height_3 = scaledHeight;

        int32_t widthShift = 6;
        int16_t blockWidth = 1 << widthShift;
        int32_t heightShift = 3;
        int16_t blockHeight = 1 << heightShift;

        _invalidationGrid.reset(scaledWidth, scaledHeight, blockWidth, blockHeight);

        // Reset the drawing context, this holds the old screen render target.
        _ctx.reset();

        // Push the screen render target so that by default we render to that.
        _ctx.pushRenderTarget(rt);

        // Set the normal background colour.
        _ctx.clear(PaletteIndex::black0);
    }

    /**
     * 0x004C5C69
     *
     * @param left @<ax>
     * @param top @<bx>
     * @param right @<dx>
     * @param bottom @<bp>
     */
    void SoftwareDrawingEngine::invalidateRegion(int32_t left, int32_t top, int32_t right, int32_t bottom)
    {
        _invalidationGrid.invalidate(left, top, right, bottom);
    }

    void SoftwareDrawingEngine::createPalette()
    {
        // Create a palette for the window
        _palette = SDL_CreatePalette(256);
        if (_palette == nullptr)
        {
            Logging::error("SDL_CreatePalette failed: {}", SDL_GetError());
            return;
        }
    }

    void SoftwareDrawingEngine::updatePalette(const PaletteEntry* entries, int32_t index, int32_t count)
    {
        assert(index + count < 256);

        if (_palette == nullptr)
        {
            // In headless mode, the palette is not created, so we cannot update it.
            return;
        }

        SDL_Color base[256]{};
        SDL_Color* basePtr = &base[index];
        auto* entryPtr = &entries[index];
        for (int i = 0; i < count; ++i, basePtr++, entryPtr++)
        {
            basePtr->r = entryPtr->r;
            basePtr->g = entryPtr->g;
            basePtr->b = entryPtr->b;
            basePtr->a = 255;
        }

        if (!SDL_SetPaletteColors(_palette, &base[index], index, count))
        {
            Logging::error("SDL_SetPaletteColors failed: {}", SDL_GetError());
        }
    }

    // 0x004C5CFA
    void SoftwareDrawingEngine::render()
    {
        // A renderer plugin draws from each frame's paint, so the whole screen is painted
        if (Ui::RendererPlugins::drawsViewport(nullptr))
        {
            WindowManager::updateViewports();
            _invalidationGrid.traverseDirtyCells([](int32_t, int32_t, int32_t, int32_t) {});
            this->render(Rect(0, 0, Ui::width(), Ui::height()));
            if (Config::get().showFPS)
            {
                Gfx::drawFPS(_ctx);
            }
            return;
        }

        // Need to first render the current dirty regions before updating the viewports.
        // This is needed to ensure it will copy the correct pixels when the viewport will be moved.
        renderDirtyRegions();

        // Updating the viewports will potentially move pixels and mark previously invisible regions as dirty.
        WindowManager::updateViewports();

        // Render the uncovered regions.
        renderDirtyRegions();

        // Draw FPS counter.
        if (Config::get().showFPS)
        {
            Gfx::drawFPS(_ctx);
        }
    }

    void SoftwareDrawingEngine::renderDirtyRegions()
    {
        _invalidationGrid.traverseDirtyCells([this](int32_t left, int32_t top, int32_t right, int32_t bottom) {
            this->render(Rect::fromLTRB(left, top, right, bottom));
        });
    }

    void SoftwareDrawingEngine::render(const Rect& _rect)
    {
        auto max = Rect(0, 0, Ui::width(), Ui::height());
        auto rect = _rect.intersection(max);

        RenderTarget rt;
        rt.width = rect.width();
        rt.height = rect.height();
        rt.x = rect.left();
        rt.y = rect.top();
        rt.bits = _screenRT.bits + rect.left() + ((_screenRT.width + _screenRT.pitch) * rect.top());
        rt.pitch = _screenRT.width + _screenRT.pitch - rect.width();

        // Set the render target to the screen rt.
        _ctx.pushRenderTarget(rt);

        // TODO: Remove main window and draw that independent from UI.

        // Draw UI.
        Ui::WindowManager::render(_ctx, rect);

        // Restore state.
        _ctx.popRenderTarget();
    }

    void SoftwareDrawingEngine::present()
    {
        // Lock the surface before setting its pixels
        if (SDL_MUSTLOCK(_screenSurface))
        {
            if (!SDL_LockSurface(_screenSurface))
            {
                return;
            }
        }

        // Copy pixels from the virtual screen buffer to the surface
        auto& rt = getScreenRT();
        if (rt.bits != nullptr)
        {
            std::memcpy(_screenSurface->pixels, rt.bits, _screenSurface->pitch * _screenSurface->h);
        }

        // Unlock the surface
        if (SDL_MUSTLOCK(_screenSurface))
        {
            SDL_UnlockSurface(_screenSurface);
        }

        // Convert colours via palette mapping onto the RGBA surface.
        if (!SDL_BlitSurface(_screenSurface, nullptr, _screenRGBASurface, nullptr))
        {
            Logging::error("SDL_BlitSurface {}", SDL_GetError());
            return;
        }

        // Copy the RGBA pixels into screen texture.
        if (!SDL_UpdateTexture(_screenTexture, nullptr, _screenRGBASurface->pixels, _screenRGBASurface->pitch))
        {
            Logging::error("SDL_UpdateTexture {}", SDL_GetError());
            return;
        }

        const auto scaleFactor = Config::get().scaleFactor;
        if (scaleFactor > 1.0f)
        {
            // Copy screen texture to the scaled texture.
            if (!SDL_SetRenderTarget(_renderer, _scaledScreenTexture))
            {
                Logging::error("SDL_SetRenderTarget (_scaledScreenTexture) failed: {}", SDL_GetError());
                return;
            }
            if (!SDL_RenderTexture(_renderer, _screenTexture, nullptr, nullptr))
            {
                Logging::error("SDL_RenderTexture (_screenTexture) failed: {}", SDL_GetError());
                return;
            }

            // Copy scaled texture to primary render target.
            if (!SDL_SetRenderTarget(_renderer, nullptr))
            {
                Logging::error("SDL_SetRenderTarget (nullptr) failed: {}", SDL_GetError());
                return;
            }
            if (!SDL_RenderTexture(_renderer, _scaledScreenTexture, nullptr, nullptr))
            {
                Logging::error("SDL_RenderTexture (_scaledScreenTexture) failed: {}", SDL_GetError());
                return;
            }
        }
        else
        {
            if (!SDL_RenderTexture(_renderer, _screenTexture, nullptr, nullptr))
            {
                Logging::error("SDL_RenderTexture (_screenTexture) failed: {}", SDL_GetError());
                return;
            }
        }

        // Display buffers.
        if (!SDL_RenderPresent(_renderer))
        {
            Logging::error("SDL_RenderPresent failed: {}", SDL_GetError());
        }
    }

    DrawingContext& SoftwareDrawingEngine::getDrawingContext()
    {
        return _ctx;
    }

    const RenderTarget& SoftwareDrawingEngine::getScreenRT()
    {
        return _screenRT;
    }

    void SoftwareDrawingEngine::movePixels(
        const RenderTarget& rt,
        int16_t dstX,
        int16_t dstY,
        int16_t width,
        int16_t height,
        int16_t deltaX,
        int16_t deltaY)
    {
        if (deltaX == 0 && deltaY == 0)
        {
            return;
        }

        // Adjust for move off canvas.
        // NOTE: when zooming, there can be x, y, dx, dy combinations that go off the
        // canvas; hence the checks. This code should ultimately not be called when
        // zooming because this function is specific to updating the screen on move
        int32_t lmargin = std::min(dstX - deltaX, 0);
        int32_t rmargin = std::min((int32_t)rt.width - (dstX - deltaX + width), 0);
        int32_t tmargin = std::min(dstY - deltaY, 0);
        int32_t bmargin = std::min((int32_t)rt.height - (dstY - deltaY + height), 0);

        dstX -= lmargin;
        dstY -= tmargin;
        width += lmargin + rmargin;
        height += tmargin + bmargin;

        int32_t stride = rt.width + rt.pitch;
        uint8_t* to = rt.bits + dstY * stride + dstX;
        uint8_t* from = rt.bits + (dstY - deltaY) * stride + dstX - deltaX;

        if (deltaY > 0)
        {
            // If positive dy, reverse directions
            to += (height - 1) * stride;
            from += (height - 1) * stride;
            stride = -stride;
        }

        // Move bytes
        for (int32_t i = 0; i < height; i++)
        {
            std::memmove(to, from, width);
            to += stride;
            from += stride;
        }
    }

    const Ui::ScreenInfo& SoftwareDrawingEngine::getScreenInfo() const
    {
        return _screenInfo;
    }

    bool SoftwareDrawingEngine::setVSync(bool state)
    {
        if (_vsync == state)
        {
            return true;
        }

        if (SDL_SetRenderVSync(_renderer, state ? 1 : 0))
        {
            _vsync = state;
            return true;
        }

        return false;
    }
}
