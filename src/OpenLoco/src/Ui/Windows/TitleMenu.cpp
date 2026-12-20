#include "Config.h"
#include "EditorController.h"
#include "Game.h"
#include "GameCommands/GameCommands.h"
#include "GameCommands/General/LoadSaveQuit.h"
#include "Graphics/Colour.h"
#include "Graphics/Gfx.h"
#include "Graphics/ImageIds.h"
#include "Graphics/TextRenderer.h"
#include "Gui.h"
#include "Input.h"
#include "Intro.h"
#include "Localisation/FormatArguments.hpp"
#include "Localisation/StringIds.h"
#include "Logging.h"
#include "Map/Tile.h"
#include "MultiPlayer.h"
#include "Network/Network.h"
#include "Objects/InterfaceSkinObject.h"
#include "Objects/ObjectManager.h"
#include "SceneManager.h"
#include "Title.h"
#include "Tutorial.h"
#include "Ui.h"
#include "Ui/Dropdown.h"
#include "Ui/ToolTip.h"
#include "Ui/Widget.h"
#include "Ui/Widgets/ImageButtonWidget.h"
#include "Ui/WindowManager.h"
#include "ViewportManager.h"
#include <OpenLoco/Utility/String.hpp>
#include <string_view>

namespace OpenLoco::Ui::Windows::TitleMenu
{
    static constexpr uint8_t kBtnMainSize = 74;
    static constexpr uint8_t kBtnSubHeight = 18;
    static constexpr uint16_t kWW = kBtnMainSize * 4;
    static constexpr uint16_t kWH = kBtnMainSize + kBtnSubHeight;

    static constexpr std::array<uint32_t, 32> kGlobeSpin = {
        ImageIds::title_menu_globe_spin_0,
        ImageIds::title_menu_globe_spin_1,
        ImageIds::title_menu_globe_spin_2,
        ImageIds::title_menu_globe_spin_3,
        ImageIds::title_menu_globe_spin_4,
        ImageIds::title_menu_globe_spin_5,
        ImageIds::title_menu_globe_spin_6,
        ImageIds::title_menu_globe_spin_7,
        ImageIds::title_menu_globe_spin_8,
        ImageIds::title_menu_globe_spin_9,
        ImageIds::title_menu_globe_spin_10,
        ImageIds::title_menu_globe_spin_11,
        ImageIds::title_menu_globe_spin_12,
        ImageIds::title_menu_globe_spin_13,
        ImageIds::title_menu_globe_spin_14,
        ImageIds::title_menu_globe_spin_15,
        ImageIds::title_menu_globe_spin_16,
        ImageIds::title_menu_globe_spin_17,
        ImageIds::title_menu_globe_spin_18,
        ImageIds::title_menu_globe_spin_19,
        ImageIds::title_menu_globe_spin_20,
        ImageIds::title_menu_globe_spin_21,
        ImageIds::title_menu_globe_spin_22,
        ImageIds::title_menu_globe_spin_23,
        ImageIds::title_menu_globe_spin_24,
        ImageIds::title_menu_globe_spin_25,
        ImageIds::title_menu_globe_spin_26,
        ImageIds::title_menu_globe_spin_27,
        ImageIds::title_menu_globe_spin_28,
        ImageIds::title_menu_globe_spin_29,
        ImageIds::title_menu_globe_spin_30,
        ImageIds::title_menu_globe_spin_31,
    };

    static constexpr std::array<uint32_t, 32> kGlobeConstruct = {
        ImageIds::title_menu_globe_construct_0,
        ImageIds::title_menu_globe_construct_1,
        ImageIds::title_menu_globe_construct_2,
        ImageIds::title_menu_globe_construct_3,
        ImageIds::title_menu_globe_construct_4,
        ImageIds::title_menu_globe_construct_5,
        ImageIds::title_menu_globe_construct_6,
        ImageIds::title_menu_globe_construct_7,
        ImageIds::title_menu_globe_construct_8,
        ImageIds::title_menu_globe_construct_9,
        ImageIds::title_menu_globe_construct_10,
        ImageIds::title_menu_globe_construct_11,
        ImageIds::title_menu_globe_construct_12,
        ImageIds::title_menu_globe_construct_13,
        ImageIds::title_menu_globe_construct_14,
        ImageIds::title_menu_globe_construct_15,
        ImageIds::title_menu_globe_construct_16,
        ImageIds::title_menu_globe_construct_17,
        ImageIds::title_menu_globe_construct_18,
        ImageIds::title_menu_globe_construct_19,
        ImageIds::title_menu_globe_construct_20,
        ImageIds::title_menu_globe_construct_21,
        ImageIds::title_menu_globe_construct_22,
        ImageIds::title_menu_globe_construct_23,
        ImageIds::title_menu_globe_construct_24,
        ImageIds::title_menu_globe_construct_25,
        ImageIds::title_menu_globe_construct_26,
        ImageIds::title_menu_globe_construct_27,
        ImageIds::title_menu_globe_construct_28,
        ImageIds::title_menu_globe_construct_29,
        ImageIds::title_menu_globe_construct_30,
        ImageIds::title_menu_globe_construct_31,
    };

    enum widx
    {
        scenario_list_btn,
        load_game_btn,
        tutorial_btn,
        scenario_editor_btn,
        chat_btn,
        multiplayer_toggle_btn,
    };

    namespace Widx
    {
        constexpr WidgetId kScenarioListBtn{ "scenario_list_btn" };
        constexpr WidgetId kLoadGameBtn{ "load_game_btn" };
        constexpr WidgetId kTutorialBtn{ "tutorial_btn" };
        constexpr WidgetId kScenarioEditorBtn{ "scenario_editor_btn" };
        constexpr WidgetId kChatBtn{ "chat_btn" };
        constexpr WidgetId kMultiplayerToggleBtn{ "multiplayer_toggle_btn" };
    }

    static constexpr auto _widgets = makeWidgets(
        Widgets::ImageButton(Widx::kScenarioListBtn, { 0, 0 }, { kBtnMainSize, kBtnMainSize }, WindowColour::secondary, Widget::kContentNull, StringIds::title_menu_new_game),
        Widgets::ImageButton(Widx::kLoadGameBtn, { kBtnMainSize, 0 }, { kBtnMainSize, kBtnMainSize }, WindowColour::secondary, Widget::kContentNull, StringIds::title_menu_load_game),
        Widgets::ImageButton(Widx::kTutorialBtn, { kBtnMainSize * 2, 0 }, { kBtnMainSize, kBtnMainSize }, WindowColour::secondary, Widget::kContentNull, StringIds::title_menu_show_tutorial),
        Widgets::ImageButton(Widx::kScenarioEditorBtn, { kBtnMainSize * 3, 0 }, { kBtnMainSize, kBtnMainSize }, WindowColour::secondary, Widget::kContentNull, StringIds::title_menu_scenario_editor),
        Widgets::ImageButton(Widx::kChatBtn, { kBtnMainSize * 4 - 31, kBtnMainSize - 27 }, { 31, 27 }, WindowColour::secondary, Widget::kContentNull, StringIds::title_menu_chat_tooltip),
        Widgets::ImageButton(Widx::kMultiplayerToggleBtn, { 0, kBtnMainSize }, { kWW, kBtnSubHeight }, WindowColour::secondary, Widget::kContentNull, StringIds::title_multiplayer_toggle_tooltip)

    );

    static void sub_439112(Window& window);
    static void openTutorial(int16_t itemIndex);
    static void sendChatMessage(const char* string);
    static void openScenarioSelect();
    static void loadGameClick();
    static void openEditor();
    static void showMultiplayer(Window& window);
    static void multiplayerConnect(std::string_view host);
    static const WindowEventList& getEvents();

    Window* open()
    {
        auto window = OpenLoco::Ui::WindowManager::createWindow(
            WindowType::titleMenu,
            { (Ui::width() - kWW) / 2, Ui::height() - kWH - 25 },
            { kWW, kWH },
            WindowFlags::stickToFront | WindowFlags::transparent | WindowFlags::noBackground | WindowFlags::framedWidgets,
            getEvents());

        window->setWidgets(_widgets);
        window->initScrollWidgets();

        window->var_846 = 0;

        return window;
    }

    // 0x00438E0B
    static void prepareDraw(Ui::Window& window)
    {
        window.disabledWidgets = 0;
        window.widgets[widx::tutorial_btn].hidden = false;
        window.widgets[widx::scenario_editor_btn].hidden = false;

        // TODO: add widget::set_origin()
        window.widgets[widx::scenario_list_btn].left = 0;
        window.widgets[widx::scenario_list_btn].right = kBtnMainSize - 1;
        window.widgets[widx::load_game_btn].left = kBtnMainSize;
        window.widgets[widx::load_game_btn].right = kBtnMainSize * 2 - 1;
        window.widgets[widx::tutorial_btn].left = kBtnMainSize * 2;
        window.widgets[widx::tutorial_btn].right = kBtnMainSize * 3 - 1;
        window.widgets[widx::scenario_editor_btn].left = kBtnMainSize * 3;
        window.widgets[widx::scenario_editor_btn].right = kBtnMainSize * 4 - 1;
        window.widgets[widx::chat_btn].hidden = true;

        auto& config = Config::get();
        window.widgets[widx::multiplayer_toggle_btn].hidden = config.network.enabled ? false : true;

        if (SceneManager::isNetworked())
        {
            window.widgets[widx::tutorial_btn].hidden = true;
            window.widgets[widx::scenario_editor_btn].hidden = true;

            window.widgets[widx::scenario_list_btn].left = kBtnMainSize;
            window.widgets[widx::scenario_list_btn].right = kBtnMainSize * 2 - 1;
            window.widgets[widx::load_game_btn].left = kBtnMainSize * 2;
            window.widgets[widx::load_game_btn].right = kBtnMainSize * 3 - 1;

            window.widgets[widx::chat_btn].hidden = false;
            auto* skin = ObjectManager::get<InterfaceSkinObject>();
            window.widgets[widx::chat_btn].image = skin->img + InterfaceSkin::ImageIds::phone;
        }
    }

    // 0x00438EC7
    static void draw(Ui::Window& window, Gfx::DrawingContext& drawingCtx)
    {
        auto tr = Gfx::TextRenderer(drawingCtx);

        // Draw widgets.
        window.draw(drawingCtx);

        if (!window.widgets[widx::scenario_list_btn].hidden)
        {
            int16_t x = window.widgets[widx::scenario_list_btn].left;
            int16_t y = window.widgets[widx::scenario_list_btn].top;

            uint32_t image_id = ImageIds::title_menu_globe_spin_0;
            if (Input::isHovering(WindowType::titleMenu, 0, widx::scenario_list_btn))
            {
                image_id = kGlobeSpin[((window.var_846 / 2) % kGlobeSpin.size())];
            }

            drawingCtx.drawImage(ZoomLevel::full, x, y, image_id);
            drawingCtx.drawImage(ZoomLevel::full, x, y, ImageIds::title_menu_sparkle);
        }

        if (!window.widgets[widx::load_game_btn].hidden)
        {
            int16_t x = window.widgets[widx::load_game_btn].left;
            int16_t y = window.widgets[widx::load_game_btn].top;

            uint32_t image_id = ImageIds::title_menu_globe_spin_0;
            if (Input::isHovering(WindowType::titleMenu, 0, widx::load_game_btn))
            {
                image_id = kGlobeSpin[((window.var_846 / 2) % kGlobeSpin.size())];
            }

            drawingCtx.drawImage(ZoomLevel::full, x, y, image_id);
            drawingCtx.drawImage(ZoomLevel::full, x, y, ImageIds::title_menu_save);
        }

        if (!window.widgets[widx::tutorial_btn].hidden)
        {
            int16_t x = window.widgets[widx::tutorial_btn].left;
            int16_t y = window.widgets[widx::tutorial_btn].top;

            uint32_t image_id = ImageIds::title_menu_globe_spin_0;
            if (Input::isHovering(WindowType::titleMenu, 0, widx::tutorial_btn))
            {
                image_id = kGlobeSpin[((window.var_846 / 2) % kGlobeSpin.size())];
            }

            drawingCtx.drawImage(ZoomLevel::full, x, y, image_id);

            // TODO: base lesson overlay on language
            drawingCtx.drawImage(ZoomLevel::full, x, y, ImageIds::title_menu_lesson_l);
        }

        if (!window.widgets[widx::scenario_editor_btn].hidden)
        {
            int16_t x = window.widgets[widx::scenario_editor_btn].left;
            int16_t y = window.widgets[widx::scenario_editor_btn].top;

            uint32_t image_id = ImageIds::title_menu_globe_construct_24;
            if (Input::isHovering(WindowType::titleMenu, 0, widx::scenario_editor_btn))
            {
                image_id = kGlobeConstruct[((window.var_846 / 2) % kGlobeConstruct.size())];
            }

            drawingCtx.drawImage(ZoomLevel::full, x, y, image_id);
        }

        if (!window.widgets[widx::multiplayer_toggle_btn].hidden)
        {
            auto& widget = window.widgets[widx::multiplayer_toggle_btn];
            auto point = Point(window.width / 2, widget.top + 3);
            StringId string = StringIds::single_player_mode;
            FormatArguments args{};

            if (SceneManager::isNetworked())
            {
                // char[512+1]
                auto buffer = StringManager::getString(StringIds::buffer_2039);

                // TODO: ?? replace this
                char* playerName = (char*)0xF254D0;
                strcpy((char*)buffer, playerName);

                args.push(StringIds::buffer_2039);
                string = StringIds::two_player_mode_connected;
            }

            tr.drawStringCentredClipped(point, kWW - 4, Colour::black, string, args);
        }
    }

    // 0x00439094
    static void onMouseUp(Ui::Window& window, [[maybe_unused]] WidgetIndex_t widgetIndex, const WidgetId id)
    {
        if (Intro::isActive())
        {
            return;
        }

        switch (id)
        {
            case Widx::kScenarioListBtn:
                openScenarioSelect();
                break;
            case Widx::kLoadGameBtn:
                loadGameClick();
                break;
            case Widx::kScenarioEditorBtn:
                Title::stop();
                openEditor();
                break;
            case Widx::kChatBtn:
                beginSendChatMessage(window);
                break;
            case Widx::kMultiplayerToggleBtn:
                showMultiplayer(window);
                break;
        }
    }

    // 0x004390D1
    static void onMouseDown(Ui::Window& window, [[maybe_unused]] WidgetIndex_t widgetIndex, const WidgetId id)
    {
        switch (id)
        {
            case Widx::kTutorialBtn:
                sub_439112(window);
                break;
        }
    }

    // 0x004390DD
    static void onDropdown([[maybe_unused]] Ui::Window& window, [[maybe_unused]] WidgetIndex_t widgetIndex, const WidgetId id, int16_t itemIndex)
    {
        switch (id)
        {
            case Widx::kTutorialBtn:
                openTutorial(itemIndex);
                break;
        }
    }

    // 0x004390ED
    static void onTextInput([[maybe_unused]] Window& window, [[maybe_unused]] WidgetIndex_t widgetIndex, const WidgetId id, const char* input)
    {
        switch (id)
        {
            case Widx::kChatBtn:
                sendChatMessage(input);
                break;
            case Widx::kMultiplayerToggleBtn:
                multiplayerConnect(input);
                break;
        }
    }

    // 0x004390f8
    static Ui::CursorId onCursor([[maybe_unused]] Window& window, [[maybe_unused]] WidgetIndex_t widgetIdx, [[maybe_unused]] const WidgetId id, [[maybe_unused]] int16_t xPos, [[maybe_unused]] int16_t yPos, Ui::CursorId fallback)
    {
        // Reset tooltip timeout to keep tooltips open.
        Ui::ToolTip::setTooltipTimeout(2000);
        return fallback;
    }

    static void showMultiplayer(Window& window)
    {
        char* buffer = StringManager::getBufferString(StringIds::buffer_2039);
        buffer[0] = '\0';
        TextInput::openTextInput(window, StringIds::enter_host_address, StringIds::enter_host_address_description, StringIds::buffer_2039, widx::multiplayer_toggle_btn, {});
    }

    static void multiplayerConnect(std::string_view host)
    {
        Network::joinServer(host);
    }

    static void openEditor()
    {
        EditorController::init();
    }

    static void sub_439112(Window& window)
    {
        Dropdown::add(0, StringIds::tutorial_1_title);
        Dropdown::add(1, StringIds::tutorial_2_title);
        Dropdown::add(2, StringIds::tutorial_3_title);

        Widget* widget = &window.widgets[widx::tutorial_btn];
        Dropdown::showText(
            window.x + widget->left,
            window.y + widget->top,
            widget->width(),
            widget->height(),
            window.getColour(WindowColour::primary).translucent(),
            3,
            0x80);
    }

    void beginSendChatMessage(Window& self)
    {
        WindowManager::close(WindowType::multiplayer);

        auto args = FormatArguments::common();
        args.push(StringIds::the_other_player);

        // TODO: convert this to a builder pattern, with chainable functions to set the different string ids and arguments
        TextInput::openTextInput(self, StringIds::chat_title, StringIds::chat_instructions, StringIds::empty, widx::chat_btn, args);
    }

    static void sendChatMessage(const char* string)
    {
        // Identical to processChatMessage
        GameCommands::setErrorTitle(StringIds::empty);

        for (int i = 0; i < 32; i++)
        {
            GameCommands::do_71(i, &string[i * 16]);
        }
    }

    static void openTutorial(int16_t itemIndex)
    {
        // DROPDOWN_ITEM_UNDEFINED
        if (itemIndex == -1)
        {
            return;
        }

        OpenLoco::Tutorial::initialise(itemIndex);
    }

    static void openScenarioSelect()
    {
        ScenarioSelect::open();
    }

    static void loadGameClick()
    {
        GameCommands::LoadSaveQuitGameArgs args{};
        args.loadQuitMode = LoadOrQuitMode::loadGamePrompt;
        args.saveMode = GameCommands::LoadSaveQuitGameArgs::SaveMode::promptSave;
        GameCommands::doCommand(args, GameCommands::Flags::apply);
    }

    // 0x004391F9
    static void onTick(Window& window)
    {
        window.var_846++;

        window.invalidate();
    }

    static void applyTheme(Window& self)
    {
        self.setColour(WindowColour::primary, AdvancedColour(Colour::mutedSeaGreen).translucent());
        self.setColour(WindowColour::secondary, AdvancedColour(Colour::mutedSeaGreen).translucent());
    }

    static constexpr WindowEventList kEvents = {
        .onMouseUp = onMouseUp,
        .onMouseDown = onMouseDown,
        .onDropdown = onDropdown,
        .onTick = onTick,
        .textInput = onTextInput,
        .cursor = onCursor,
        .prepareDraw = prepareDraw,
        .draw = draw,
        .applyTheme = applyTheme,
    };

    static const WindowEventList& getEvents()
    {
        return kEvents;
    }
}
