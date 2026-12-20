#include "Graphics/Colour.h"
#include "Graphics/Gfx.h"
#include "Graphics/ImageIds.h"
#include "Graphics/TextRenderer.h"
#include "Localisation/StringIds.h"
#include "OpenLoco.h"
#include "Ui/Widget.h"
#include "Ui/Widgets/CaptionWidget.h"
#include "Ui/Widgets/FrameWidget.h"
#include "Ui/Widgets/ImageButtonWidget.h"
#include "Ui/Widgets/PanelWidget.h"
#include "Ui/Window.h"
#include "Ui/WindowManager.h"

#include <string>
#include <string_view>

namespace OpenLoco::Ui::Windows::NetworkStatus
{
    enum widx
    {
        frame,
        caption,
        closeBtn,
        panel,
    };

    namespace Widx
    {
        constexpr WidgetId kCloseBtn{ "closeBtn" };
    }

    static constexpr Ui::Size kWindowSize = { 441, 91 };

    static constexpr auto widgets = makeWidgets(
        Widgets::Frame({ 0, 0 }, { 441, 91 }, WindowColour::primary),
        Widgets::Caption({ 1, 1 }, { 439, 13 }, Widgets::Caption::Style::whiteText, WindowColour::primary, StringIds::empty),
        Widgets::ImageButton(Widx::kCloseBtn, { 426, 2 }, { 13, 13 }, WindowColour::primary, ImageIds::close_button, StringIds::tooltip_close_window),
        Widgets::Panel({ 0, 15 }, { 441, 76 }, WindowColour::secondary)

    );

    static std::string _text;
    static CloseCallback _cbClose;

    static const WindowEventList& getEvents();

    Window& open(std::string_view text, CloseCallback cbClose)
    {
        _text = text;
        _cbClose = std::move(cbClose);

        auto window = WindowManager::createWindowCentred(
            WindowType::networkStatus,
            kWindowSize,
            WindowFlags::lighterFrame | WindowFlags::stickToFront,
            getEvents());

        window->setWidgets(widgets);
        window->initScrollWidgets();

        return *window;
    }

    void setText(std::string_view text)
    {
        _text = text;
        WindowManager::invalidate(WindowType::networkStatus);
    }

    void setText(std::string_view text, CloseCallback cbClose)
    {
        _text = text;
        _cbClose = std::move(cbClose);
        WindowManager::invalidate(WindowType::networkStatus);
    }

    void close()
    {
        WindowManager::close(WindowType::networkStatus);
        Gfx::invalidateScreen();
    }

    static void onClose([[maybe_unused]] Ui::Window& window)
    {
        if (_cbClose)
        {
            _cbClose();
        }
    }

    static void onMouseUp(Ui::Window& window, [[maybe_unused]] WidgetIndex_t widgetIndex, const WidgetId id)
    {
        switch (id)
        {
            case Widx::kCloseBtn:
                WindowManager::close(&window);
                break;
        }
    }

    static void prepareDraw([[maybe_unused]] Window& self)
    {
        char* buffer = StringManager::getBufferString(StringIds::buffer_2039);
        strcpy(buffer, _text.c_str());
    }

    static void draw(Window& self, Gfx::DrawingContext& drawingCtx)
    {
        auto tr = Gfx::TextRenderer(drawingCtx);

        self.draw(drawingCtx);

        auto origin = Point(self.width / 2, self.height / 2);
        auto width = self.width;

        tr.drawStringCentredClipped(origin, width, Colour::black, StringIds::buffer_1250);
    }

    static void applyTheme(Window& self)
    {
        self.setColour(WindowColour::primary, Colour::black);
        self.setColour(WindowColour::secondary, Colour::black);
    }

    static constexpr WindowEventList kEvents = {
        .onClose = onClose,
        .onMouseUp = onMouseUp,
        .prepareDraw = prepareDraw,
        .draw = draw,
        .applyTheme = applyTheme,
    };

    static const WindowEventList& getEvents()
    {
        return kEvents;
    }
}
