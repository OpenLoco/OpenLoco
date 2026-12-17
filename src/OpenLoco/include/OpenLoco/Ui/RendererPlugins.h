#pragma once

#include "Graphics/Colour.h"
#include <OpenLoco/Engine/Ui/Point.hpp>
#include <cstddef>
#include <cstdint>


namespace OpenLoco::Gfx
{
    struct RenderTarget;
}

namespace OpenLoco::Paint
{
    struct PaintRecordedColumn;
}

namespace OpenLoco::Ui
{
    struct Viewport;
}

// Renderer plugins (RendererPluginApi.h) draw the main view, chosen by Config::rendererPlugin.
// While one wants the view, the whole screen repaints each frame and the main view is painted whole, once, its images
// recorded for the plugin (Viewport::paint).
namespace OpenLoco::Ui::RendererPlugins
{
    // Once a frame, before input: follows the setting
    void update();

    // Destroys the plugin's renderer, at exit
    void shutdown();

    // False if the game should rotate immediately.
    bool beginRotation(int32_t direction);

    // Whether a plugin draws viewport (the main one), or any for nullptr
    bool drawsViewport(const Viewport* viewport);

    // How far past the viewport's edges to paint, in pixels
    Ui::Point getOverscan(const Viewport& viewport);

    // Has the plugin draw the recorded columns into rt (the viewport's pixels): false to draw them as usual
    bool drawViewport(const Viewport& viewport, const Paint::PaintRecordedColumn* columns, size_t columnCount, const Gfx::RenderTarget& rt, PaletteIndex_t backing);

    // Images were reloaded: those a plugin drew are stale
    void invalidateImages();
}
