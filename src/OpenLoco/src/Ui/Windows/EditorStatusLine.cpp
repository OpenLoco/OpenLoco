#include "EditorController.h"
#include "Graphics/TextRenderer.h"
#include "Objects/ObjectManager.h"
#include "Ui/Widget.h"
#include "Ui/Widgets/Wt3Widget.h"
#include "Ui/WindowManager.h"

namespace OpenLoco::Ui::Windows::EditorStatusLine
{
    enum widx
    {
        frame,
    };

    namespace Widx
    {
        constexpr WidgetId kFrame{ "frame" };
    }

    static constexpr Ui::Size kWindowSize = { 140, 32 };

    static constexpr auto widgets = makeWidgets(
        Widgets::Wt3Widget(Widx::kFrame, { 0, 0 }, kWindowSize, WindowColour::primary)

    );

    static const WindowEventList& getEvents();

    void open()
    {
        auto window = WindowManager::createWindow(
            WindowType::editorStatusLine,
            { (Ui::width() - kWindowSize.width) / 2, Ui::height() - kWindowSize.height },
            kWindowSize,
            WindowFlags::stickToFront | WindowFlags::transparent | WindowFlags::noBackground,
            getEvents());

        window->setWidgets(widgets);
        window->initScrollWidgets();
    }

    static void draw(Window& self, Gfx::DrawingContext& drawingCtx)
    {
        auto& widget = self.widgets[widx::frame];
        auto point = Point(widget.midX(), self.height - 12);

        auto tr = Gfx::TextRenderer(drawingCtx);
        auto stepStringId = EditorController::getCurrentStepString();
        tr.drawStringCentred(point, self.getColour(WindowColour::tertiary).opaque().outline(), stepStringId);
    }

    static void applyTheme(Window& self)
    {
        self.setColour(WindowColour::primary, AdvancedColour(Colour::mutedSeaGreen).translucent());
        self.setColour(WindowColour::secondary, AdvancedColour(Colour::mutedSeaGreen).translucent());
        self.setColour(WindowColour::tertiary, AdvancedColour(Colour::mutedSeaGreen).translucent());
    }

    static constexpr WindowEventList kEvents = {
        .draw = draw,
        .applyTheme = applyTheme,
    };

    static const WindowEventList& getEvents()
    {
        return kEvents;
    }
}
