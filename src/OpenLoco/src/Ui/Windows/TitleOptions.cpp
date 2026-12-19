#include "GameCommands/GameCommands.h"
#include "Graphics/Colour.h"
#include "Graphics/Gfx.h"
#include "Graphics/TextRenderer.h"
#include "Intro.h"
#include "Localisation/StringIds.h"
#include "OpenLoco.h"
#include "Ui.h"
#include "Ui/Widget.h"
#include "Ui/Widgets/ImageButtonWidget.h"
#include "Ui/WindowManager.h"

namespace OpenLoco::Ui::Windows::TitleOptions
{
    static constexpr Ui::Size kWindowSize = { 60, 15 };

    enum widx
    {
        options_button
    };

    namespace Widx
    {
        constexpr WidgetId kOptionsButton{ "options_button" };
    }

    static constexpr auto _widgets = makeWidgets(
        Widgets::ImageButton(Widx::kOptionsButton, { 0, 0 }, kWindowSize, WindowColour::secondary)

    );

    static const WindowEventList& getEvents();

    Window* open()
    {
        auto window = WindowManager::createWindow(
            WindowType::titleOptions,
            { Ui::width() - kWindowSize.width, 0 },
            kWindowSize,
            WindowFlags::stickToFront | WindowFlags::transparent | WindowFlags::noBackground | WindowFlags::framedWidgets,
            getEvents());

        window->setWidgets(_widgets);
        window->initScrollWidgets();

        return window;
    }

    static void draw(Ui::Window& window, Gfx::DrawingContext& drawingCtx)
    {
        auto tr = Gfx::TextRenderer(drawingCtx);

        // Draw widgets.
        window.draw(drawingCtx);

        int16_t x = window.width / 2;
        int16_t y = window.widgets[widx::options_button].top + 2;
        Ui::Point origin = { x, y };

        auto argsBuf = FormatArgumentsBuffer{};
        auto args = FormatArguments{ argsBuf };
        args.push(StringIds::options);

        tr.drawStringCentredWrapped(origin, window.width, Colour::white, StringIds::outlined_wcolour2_stringid, args);
    }

    static void onMouseUp([[maybe_unused]] Window& window, [[maybe_unused]] WidgetIndex_t widgetIndex, const WidgetId id)
    {
        if (Intro::isActive())
        {
            return;
        }

        switch (id)
        {
            case Widx::kOptionsButton:
                Ui::Windows::Options::open();
                break;
        }
    }

    static void applyTheme(Window& self)
    {
        self.setColour(WindowColour::primary, AdvancedColour(Colour::mutedSeaGreen).translucent());
        self.setColour(WindowColour::secondary, AdvancedColour(Colour::mutedSeaGreen).translucent());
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
