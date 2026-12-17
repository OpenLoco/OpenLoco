/*
 * RendererPluginApi.h: the C API between OpenLoco and a renderer plugin, a shared library that draws the main view
 * in the game's stead. To enable a plugin, create a renderers folder next to openloco.yml and put the library
 * (.dll, .so or .dylib) there. Only install trusted libraries: discovery loads every library in the folder.
 * Set the plugin ID (not its filename) in openloco.yml and restart, for example:
 *
 *   rendererPlugin: example.renderer
 *   rendererOptions:
 *     example.renderer.quality: 1
 *
 * Options are zero-based choice indices. Set rendererPlugin to "" for the built-in renderer.
 *
 * Each frame the game paints the main view as usual and, when the plugin wants the view, hands over every painted
 * image, column by column in the order drawn, with the box it was sorted by. The plugin draws palette indices from
 * them, using the host's calls for the sprites.
 *
 * A plugin exports one function, openloco_renderer_plugin. Everything runs on the game's main thread, and a plugin
 * calls the host only from within the game's calls to it. Structs carry their size, so fields can be added at the
 * end; OPENLOCO_RENDERER_API_VERSION changes for anything else.
 */
#ifndef OPENLOCO_RENDERER_PLUGIN_API_H
#define OPENLOCO_RENDERER_PLUGIN_API_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OPENLOCO_RENDERER_API_VERSION 1u
#define OPENLOCO_RENDERER_PLUGIN_SYMBOL "openloco_renderer_plugin"

/* ---- The host ------------------------------------------------------------------------------------------------- */

/* A blended image (glass, water) remaps what is behind it: the index behind becomes blend_maps[index behind], or
 * with BLEND_SOURCE blend_maps[(the image's index - 1) * 256 + index behind]. A remap to 0 leaves it as it was. */
#define OPENLOCO_RENDERER_IMAGE_BLENDED 0x1u
#define OPENLOCO_RENDERER_IMAGE_BLEND_SOURCE 0x2u

typedef struct OpenLocoRendererImageInfo
{
    int16_t width, height;      /* in pixels */
    int16_t x_offset, y_offset; /* from the image's position to its top-left */
    uint32_t flags;             /* BLENDED, BLEND_SOURCE */
    const uint8_t* blend_maps;  /* BLENDED: 256 indices a map, valid until image_generation changes; or NULL */
    uint32_t blend_maps_size;   /* in bytes */
} OpenLocoRendererImageInfo;

typedef struct OpenLocoRendererHost
{
    uint32_t struct_size;
    /* An image (with its colours) and, if masked, its mask (else 0). Nonzero when it has pixels. Zoom 0 is full size
     * (x, y ignored); zoom 1 to 3 is the image as a zoomed-out frame draws it at view position x, y, in that zoom's
     * pixels, offsets from pixel (x >> zoom, y >> zoom). */
    uint32_t (*get_image)(uint32_t image, uint32_t mask, uint32_t zoom, int32_t x, int32_t y, OpenLocoRendererImageInfo* info);
    /* Draws it as get_image describes (palette indices, 0 transparent) into zeroed pixels, pitch bytes a row */
    void (*draw_image)(uint32_t image, uint32_t mask, uint32_t zoom, int32_t x, int32_t y, uint8_t* pixels, uint32_t pitch);
    /* The land's height at a world position */
    int32_t (*get_land_height)(int32_t x, int32_t y);
    /* The player's choice for one of the plugin's options (an index into its choices), else its default */
    uint32_t (*get_option_choice)(const char* option_id);
    /* The palette as shown now, animation included: 256 r, g, b, a colours (1024 bytes) */
    void (*get_palette)(uint8_t* rgba);
} OpenLocoRendererHost;

/* ---- What the game painted ------------------------------------------------------------------------------------ */

/* World x and y across the map, z up (screen x = rotated y - x, screen y = (rotated x + y) / 2 - z); view
 * coordinates are pixels at full zoom. */

#define OPENLOCO_RENDERER_PAINTED_SURFACE 0x1u /* the ground of its tile */

typedef struct OpenLocoRendererPaintedImage
{
    uint32_t image;         /* as get_image takes it */
    uint32_t mask;          /* its mask, or 0 */
    int32_t x, y;           /* its position in view coordinates */
    int32_t bounds_min[3];  /* the world box it was sorted by */
    int32_t bounds_max[3];
    uint32_t flags;         /* SURFACE */
    int32_t tile_x, tile_y; /* SURFACE: its tile, in world coordinates */
    int32_t base_height;    /* SURFACE: the tile's base height */
} OpenLocoRendererPaintedImage;

/* Each column sorts on its own: an image across several is in each, drawn only within each one's bounds */
typedef struct OpenLocoRendererColumn
{
    int32_t left, top, right, bottom;           /* view coordinates */
    const OpenLocoRendererPaintedImage* images; /* in the order drawn */
    uint32_t image_count;
} OpenLocoRendererColumn;

/* Where the main view is */
typedef struct OpenLocoRendererView
{
    uint32_t struct_size;
    uint32_t rotation;      /* 0 to 3 */
    int32_t zoom;           /* a pixel spans 2^zoom view units: -3 (zoomed in) to 3 */
    int32_t view_x, view_y; /* the view coordinates of its top-left pixel */
    uint32_t width, height; /* in pixels */
} OpenLocoRendererView;

typedef struct OpenLocoRendererFrame
{
    uint32_t struct_size;
    const OpenLocoRendererView* view;
    const OpenLocoRendererColumn* columns; /* the view's, then those past its edges (get_overscan) */
    uint32_t column_count;
    int32_t viewport_x, viewport_y;        /* the view's top-left in the game's frame */
    uint32_t frame_width, frame_height;    /* the game's frame */
    uint32_t image_generation;             /* changes when images are reloaded: drawn ones are stale */
    uint32_t backing;                      /* the index where nothing is */
} OpenLocoRendererFrame;

/* ---- Options -------------------------------------------------------------------------------------------------- */

/* An option the plugin offers: a short list of choices (two for on/off). UTF-8, valid while loaded. */
typedef struct OpenLocoRendererOption
{
    const char* id;             /* stable, for the settings */
    const char* name;
    const char* tooltip;        /* or NULL */
    const char* const* choices;
    uint32_t choice_count;      /* at least 2 */
    uint32_t default_choice;
} OpenLocoRendererOption;

/* ---- The plugin ----------------------------------------------------------------------------------------------- */

typedef struct OpenLocoRendererPlugin
{
    uint32_t struct_size;
    const char* id;   /* stable and unique, reverse-DNS style */
    const char* name; /* UTF-8, short */
    const OpenLocoRendererOption* options;
    uint32_t option_count;

    /* A renderer, or NULL. The host stays valid while the plugin is loaded. */
    void* (*create)(const OpenLocoRendererHost* host);
    /* Return any pending quarter turns for the host to apply when switching renderers. */
    int32_t (*destroy)(void* renderer);
    /* Before input each frame (view may be NULL). Return quarter turns to apply now, clockwise positive. */
    int32_t (*update)(void* renderer, const OpenLocoRendererView* view, double now);
    /* Optional. Return nonzero to defer a turn (+1 clockwise, -1 anticlockwise) until update. */
    uint32_t (*begin_rotation)(void* renderer, int32_t direction, double now);
    /* Nonzero to draw the main view: asked after update and begin_rotation */
    uint32_t (*wants_viewport)(void* renderer);
    /* How far past the view's edges to paint, in pixels */
    void (*get_overscan)(void* renderer, uint32_t width, uint32_t height, int32_t* x, int32_t* y);
    /* Draws the view into pixels (height rows of width, pitch bytes apart). Zero when it couldn't: the game draws
     * the view itself and logs last_error. */
    uint32_t (*draw_viewport)(void* renderer, const OpenLocoRendererFrame* frame, uint8_t* pixels, uint32_t pitch, double now);
    /* UTF-8: why the last call failed, valid until the next call */
    const char* (*last_error)(void* renderer);
} OpenLocoRendererPlugin;

/* NULL when the plugin can't serve api_version (OPENLOCO_RENDERER_API_VERSION as the game was built) */
typedef const OpenLocoRendererPlugin* (*OpenLocoRendererPluginFn)(uint32_t api_version);

#ifdef __cplusplus
}
#endif

#endif /* OPENLOCO_RENDERER_PLUGIN_API_H */
