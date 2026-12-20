#include "Graphics/Colour.h"
#include "Graphics/DrawingContext.h"
#include "Graphics/ImageIds.h"
#include "OpenLoco.h"
#include "Ui/Widget.h"
#include "Ui/Widgets/Wt3Widget.h"
#include "Ui/WindowManager.h"

namespace OpenLoco::Ui::Windows::TitleLogo
{
    static constexpr Ui::Size kWindowSize = { 298, 170 };

    enum widx
    {
        logo
    };

    namespace Widx
    {
        constexpr WidgetId kLogo{ "logo" };
    }

    static constexpr auto _widgets = makeWidgets(
        Widgets::Wt3Widget(Widx::kLogo, { 0, 0 }, kWindowSize, WindowColour::primary)

    );

    static const WindowEventList& getEvents();

    Window* open()
    {
        auto window = OpenLoco::Ui::WindowManager::createWindow(
            WindowType::title_logo,
            { 0, 0 },
            kWindowSize,
            WindowFlags::openQuietly | WindowFlags::transparent,
            getEvents());

        window->setWidgets(_widgets);
        window->initScrollWidgets();

        return window;
    }

    // 0x00439298
    static void draw([[maybe_unused]] Ui::Window& window, Gfx::DrawingContext& drawingCtx)
    {
        drawingCtx.drawImage(ZoomLevel::full, 0, 0, ImageIds::locomotion_logo);
    }

    // 0x004392AD
    static void onMouseUp([[maybe_unused]] Window& window, [[maybe_unused]] WidgetIndex_t widgetIndex, const WidgetId id)
    {
        switch (id)
        {
            case Widx::kLogo:
                About::open();
                break;
        }
    }

    static void applyTheme(Window& self)
    {
        self.setColour(WindowColour::primary, AdvancedColour(Colour::grey).translucent());
        self.setColour(WindowColour::secondary, AdvancedColour(Colour::grey).translucent());
    }

    static constexpr WindowEventList kEvents = {
        .onMouseUp = onMouseUp,
        .draw = draw,
        .applyTheme = applyTheme,
    };

    static const WindowEventList& getEvents()
    {
        return kEvents;
    }
}
