#include "Audio/Audio.h"
#include "Config.h"
#include "Date.h"
#include "Environment.h"
#include "Graphics/Colour.h"
#include "Graphics/FontManager.h"
#include "Graphics/Gfx.h"
#include "Graphics/ImageIds.h"
#include "Graphics/SoftwareDrawingEngine.h"
#include "Graphics/TextRenderer.h"
#include "Gui.h"
#include "Input.h"
#include "Jukebox.h"
#include "Localisation/FormatArguments.hpp"
#include "Localisation/LanguageFiles.h"
#include "Localisation/Languages.h"
#include "Localisation/StringIds.h"
#include "Objects/CompetitorObject.h"
#include "Objects/CurrencyObject.h"
#include "Objects/InterfaceSkinObject.h"
#include "Objects/ObjectIndex.h"
#include "Objects/ObjectManager.h"
#include "Scenario/Scenario.h"
#include "Scenario/ScenarioManager.h"
#include "Scenario/ScenarioOptions.h"
#include "SceneManager.h"
#include "Ui.h"
#include "Ui/Dropdown.h"
#include "Ui/ToolManager.h"
#include "Ui/Widget.h"
#include "Ui/Widgets/ButtonWidget.h"
#include "Ui/Widgets/CaptionWidget.h"
#include "Ui/Widgets/CheckboxWidget.h"
#include "Ui/Widgets/DropdownWidget.h"
#include "Ui/Widgets/FrameWidget.h"
#include "Ui/Widgets/GroupBoxWidget.h"
#include "Ui/Widgets/ImageButtonWidget.h"
#include "Ui/Widgets/LabelWidget.h"
#include "Ui/Widgets/PanelWidget.h"
#include "Ui/Widgets/SliderWidget.h"
#include "Ui/Widgets/StepperWidget.h"
#include "Ui/Widgets/TabWidget.h"
#include "Ui/WindowManager.h"

#include <cassert>

namespace OpenLoco::Ui::Windows::Options
{
    static void tabOnMouseUp(Window& self, WidgetIndex_t wi);
    static void disableTabsByCurrentScene(Window& self);
    static void setPreferredCurrencyNameBuffer();

    std::vector<ObjectManager::SelectedObjectsFlags> _objectListSelection; // 0x011364A0

    // TODO: This shouldn't be required but its due to how the lifetime
    // of the string needs to exist beyond a prepare draw function and
    // into a draw function. Rework when custom formatter can store full
    // strings or widgets can store dynamically allocated strings.
    static std::string _chosenLanguage;
    static std::string _chosenFont;

    struct AvailableCurrency
    {
        std::string name;
        ObjectHeader header;
        ObjectManager::ObjectIndexId index;
    };
    // We need to keep a copy due to lifetimes
    static sfl::small_vector<AvailableCurrency, 10> _availableCurrencies;

    static void populateAvailableCurrencies()
    {
        _availableCurrencies.clear();
        for (auto& object : ObjectManager::getAvailableObjects(ObjectType::currency))
        {
            _availableCurrencies.push_back(AvailableCurrency{ object.object._name, object.object._header, object.index });
        }
    }

    namespace Common
    {
        enum widx
        {
            frame = 0,
            caption = 1,
            close_button = 2,
            panel = 3,
            tab_display,
            tab_rendering,
            tab_audio,
            tab_regional,
            tab_controls,
            tab_company,
            tab_miscellaneous,
        };

        namespace Widx
        {
            constexpr WidgetId kFrame{ "frame" };
            constexpr WidgetId kCaption{ "caption" };
            constexpr WidgetId kCloseButton{ "close_button" };
            constexpr WidgetId kPanel{ "panel" };
            constexpr WidgetId kTabDisplay{ "tab_display" };
            constexpr WidgetId kTabRendering{ "tab_rendering" };
            constexpr WidgetId kTabAudio{ "tab_audio" };
            constexpr WidgetId kTabRegional{ "tab_regional" };
            constexpr WidgetId kTabControls{ "tab_controls" };
            constexpr WidgetId kTabCompany{ "tab_company" };
            constexpr WidgetId kTabMiscellaneous{ "tab_miscellaneous" };
        }

        enum tab
        {
            display,
            rendering,
            audio,
            regional,
            controls,
            company,
            miscellaneous,
        };

        static void prepareDraw(Window& self)
        {
            self.activatedWidgets = 1ULL << (self.currentTab + 4);
            self.disabledWidgets = 0;

            self.widgets[widx::frame].right = self.width - 1;
            self.widgets[widx::frame].bottom = self.height - 1;
            self.widgets[widx::panel].right = self.width - 1;
            self.widgets[widx::panel].bottom = self.height - 1;
            self.widgets[widx::caption].right = self.width - 2;
            self.widgets[widx::close_button].left = self.width - 15;
            self.widgets[widx::close_button].right = self.width - 15 + 12;

            disableTabsByCurrentScene(self);

            const auto* skin = ObjectManager::get<InterfaceSkinObject>();

            // Rendering tab
            {
                static constexpr uint32_t kRedenderingTabImageIds[] = {
                    InterfaceSkin::ImageIds::tab_colour_scheme_frame0,
                    InterfaceSkin::ImageIds::tab_colour_scheme_frame1,
                    InterfaceSkin::ImageIds::tab_colour_scheme_frame2,
                    InterfaceSkin::ImageIds::tab_colour_scheme_frame3,
                    InterfaceSkin::ImageIds::tab_colour_scheme_frame4,
                    InterfaceSkin::ImageIds::tab_colour_scheme_frame5,
                    InterfaceSkin::ImageIds::tab_colour_scheme_frame6,
                    InterfaceSkin::ImageIds::tab_colour_scheme_frame7,
                };

                uint32_t imageId = skin->img;
                if (self.currentTab == tab::rendering)
                {
                    imageId += kRedenderingTabImageIds[(self.frameNo / 4) % std::size(kRedenderingTabImageIds)];
                }
                else
                {
                    imageId += kRedenderingTabImageIds[0];
                }

                self.widgets[widx::tab_rendering].image = imageId;
            }

            static constexpr uint32_t globe_tab_ids[] = {
                ImageIds::tab_globe_0,
                ImageIds::tab_globe_1,
                ImageIds::tab_globe_2,
                ImageIds::tab_globe_3,
                ImageIds::tab_globe_4,
                ImageIds::tab_globe_5,
                ImageIds::tab_globe_6,
                ImageIds::tab_globe_7,
                ImageIds::tab_globe_8,
                ImageIds::tab_globe_9,
                ImageIds::tab_globe_10,
                ImageIds::tab_globe_11,
                ImageIds::tab_globe_12,
                ImageIds::tab_globe_13,
                ImageIds::tab_globe_14,
                ImageIds::tab_globe_15,
                ImageIds::tab_globe_16,
                ImageIds::tab_globe_17,
                ImageIds::tab_globe_18,
                ImageIds::tab_globe_19,
                ImageIds::tab_globe_20,
                ImageIds::tab_globe_21,
                ImageIds::tab_globe_22,
                ImageIds::tab_globe_23,
                ImageIds::tab_globe_24,
                ImageIds::tab_globe_25,
                ImageIds::tab_globe_26,
                ImageIds::tab_globe_27,
                ImageIds::tab_globe_28,
                ImageIds::tab_globe_29,
                ImageIds::tab_globe_30,
                ImageIds::tab_globe_31,
            };

            // Regional tab
            {
                auto imageId = ImageIds::tab_globe_0;
                if (self.currentTab == tab::regional)
                {
                    imageId = globe_tab_ids[(self.frameNo / 2) % 32];
                }
                self.widgets[widx::tab_regional].image = imageId;
            }

            // Company tab
            {
                const uint32_t imageId = skin->img + InterfaceSkin::ImageIds::tab_company;
                self.widgets[widx::tab_company].image = imageId;
            }
        }

        static void onClose([[maybe_unused]] Window& self)
        {
            ObjectManager::freeTemporaryObject();
        }

        static bool onMouseUp(Window& self, WidgetIndex_t wi, [[maybe_unused]] const WidgetId id)
        {
            switch (id)
            {
                case Widx::kCloseButton:
                    WindowManager::close(&self);
                    return true;

                case Widx::kTabDisplay:
                case Widx::kTabRendering:
                case Widx::kTabAudio:
                case Widx::kTabRegional:
                case Widx::kTabControls:
                case Widx::kTabCompany:
                case Widx::kTabMiscellaneous:
                    Options::tabOnMouseUp(self, wi);
                    return true;

                default:
                    return false;
            }
        }

        static constexpr auto makeCommonWidgets(Ui::Size windowSize, StringId windowCaptionId)
        {
            constexpr auto kTabWidth = 31;

            return makeWidgets(
                Widgets::Frame(Widx::kFrame, { 0, 0 }, windowSize, WindowColour::primary),
                Widgets::Caption(Widx::kCaption, { 1, 1 }, { (uint16_t)(windowSize.width - 2), 13 }, Widgets::Caption::Style::whiteText, WindowColour::primary, windowCaptionId),
                Widgets::ImageButton(Widx::kCloseButton, { (int16_t)(windowSize.width - 15), 2 }, { 13, 13 }, WindowColour::primary, ImageIds::close_button, StringIds::tooltip_close_window),
                Widgets::Panel(Widx::kPanel, { 0, 41 }, { windowSize.width, 102 }, WindowColour::secondary),
                Widgets::Tab(Widx::kTabDisplay, { 3 + kTabWidth * 0, 15 }, { kTabWidth, 27 }, WindowColour::secondary, ImageIds::tab_display, StringIds::tooltip_display_options),
                Widgets::Tab(Widx::kTabRendering, { 3 + kTabWidth * 1, 15 }, { kTabWidth, 27 }, WindowColour::secondary, ImageIds::tab, StringIds::tooltip_options_rendering),
                Widgets::Tab(Widx::kTabAudio, { 3 + kTabWidth * 2, 15 }, { kTabWidth, 27 }, WindowColour::secondary, ImageIds::tab_sound, StringIds::tooltip_audio_options),
                Widgets::Tab(Widx::kTabRegional, { 3 + kTabWidth * 3, 15 }, { kTabWidth, 27 }, WindowColour::secondary, ImageIds::tab_globe_0, StringIds::tooltip_regional_options),
                Widgets::Tab(Widx::kTabControls, { 3 + kTabWidth * 4, 15 }, { kTabWidth, 27 }, WindowColour::secondary, ImageIds::tab_control, StringIds::tooltip_control_options),
                Widgets::Tab(Widx::kTabCompany, { 3 + kTabWidth * 5, 15 }, { kTabWidth, 27 }, WindowColour::secondary, ImageIds::tab, StringIds::tooltip_company_options),
                Widgets::Tab(Widx::kTabMiscellaneous, { 3 + kTabWidth * 6, 15 }, { kTabWidth, 27 }, WindowColour::secondary, ImageIds::tab_miscellaneous, StringIds::tooltip_miscellaneous_options));
        }

        static void applyTheme(Window& self)
        {
            auto* interface = ObjectManager::get<InterfaceSkinObject>();
            self.setColour(WindowColour::primary, interface->windowTitlebarColour);
            self.setColour(WindowColour::secondary, interface->windowOptionsColour);
        }
    }

    namespace Display
    {
        static constexpr Ui::Size kWindowSize = { 400, 151 };

        enum widx
        {
            frame_hardware = Common::widx::tab_miscellaneous + 1,
            screen_mode_label,
            screen_mode,
            screen_mode_btn,
            display_resolution_label,
            display_resolution,
            display_resolution_btn,
            display_scale_label,
            display_scale,
            display_scale_down_btn,
            display_scale_up_btn,
            frame_limit_label,
            frame_limit,
            frame_limit_btn,
            show_fps,
        };

        namespace Widx
        {
            constexpr WidgetId kScreenMode{ "screen_mode" };
            constexpr WidgetId kScreenModeBtn{ "screen_mode_btn" };
            constexpr WidgetId kDisplayResolution{ "display_resolution" };
            constexpr WidgetId kDisplayResolutionBtn{ "display_resolution_btn" };
            constexpr WidgetId kDisplayScale{ "display_scale" };
            constexpr WidgetId kDisplayScaleDownBtn{ "display_scale_down_btn" };
            constexpr WidgetId kDisplayScaleUpBtn{ "display_scale_up_btn" };
            constexpr WidgetId kFrameLimit{ "frame_limit" };
            constexpr WidgetId kFrameLimitBtn{ "frame_limit_btn" };
            constexpr WidgetId kShowFps{ "show_fps" };
        }

        static constexpr auto _widgets = makeWidgets(
            Common::makeCommonWidgets(kWindowSize, StringIds::options_title_display),
            Widgets::GroupBox({ 4, 49 }, { 392, 97 }, WindowColour::secondary, StringIds::frame_hardware),

            Widgets::Label({ 10, 63 }, { 215, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::options_screen_mode),
            Widgets::dropdownWidgets(Widx::kScreenMode, Widx::kScreenModeBtn, { 235, 63 }, { 154, 12 }, WindowColour::secondary, StringIds::empty),

            Widgets::Label({ 10, 79 }, { 215, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::display_resolution),
            Widgets::dropdownWidgets(Widx::kDisplayResolution, Widx::kDisplayResolutionBtn, { 235, 79 }, { 154, 12 }, WindowColour::secondary, StringIds::display_resolution_dropdown_format),

            Widgets::Label({ 10, 95 }, { 215, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::window_scale_factor),
            Widgets::stepperWidgets(Widx::kDisplayScale, Widx::kDisplayScaleDownBtn, Widx::kDisplayScaleUpBtn, { 235, 95 }, { 154, 12 }, WindowColour::secondary, StringIds::scale_formatted),

            Widgets::Label({ 10, 111 }, { 215, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::frameRateLimitLabel),
            Widgets::dropdownWidgets(Widx::kFrameLimit, Widx::kFrameLimitBtn, { 235, 111 }, { 154, 12 }, WindowColour::secondary, StringIds::empty),

            Widgets::Checkbox(Widx::kShowFps, { 10, 127 }, { 380, 12 }, WindowColour::secondary, StringIds::option_show_fps_counter, StringIds::option_show_fps_counter_tooltip)

        );

        // 0x004BFB8C
        static void onMouseUp(Window& self, WidgetIndex_t wi, [[maybe_unused]] const WidgetId id)
        {
            if (Common::onMouseUp(self, wi, id))
            {
                return;
            }

            switch (id)
            {
                case Widx::kShowFps:
                {
                    auto& cfg = OpenLoco::Config::get();
                    cfg.showFPS ^= 1;
                    OpenLoco::Config::write();
                    Gfx::invalidateScreen();
                    return;
                }
            }
        }

#if !(defined(__APPLE__) && defined(__MACH__))
        static void screenModeToggleEnabled(Window& self)
        {
            if (Config::get().display.mode == Config::ScreenMode::fullscreen)
            {
                self.disabledWidgets &= ~(1ULL << widx::display_resolution) | (1ULL << widx::display_resolution_btn);
                self.disabledWidgets &= ~((1ULL << widx::display_resolution) | (1ULL << widx::display_resolution_btn));
            }
            else
            {
                self.disabledWidgets |= ((1ULL << widx::display_resolution) | (1ULL << widx::display_resolution_btn));
                self.disabledWidgets |= (1ULL << widx::display_resolution) | (1ULL << widx::display_resolution_btn);
            }
        }
#endif

        static void screenModeMouseDown(const Window& self, [[maybe_unused]] WidgetIndex_t wi)
        {
            auto& dropdown = self.widgets[widx::screen_mode];
            Dropdown::show(self.x + dropdown.left, self.y + dropdown.top, dropdown.width() - 4, dropdown.height(), self.getColour(WindowColour::secondary), 3, 0x80);

            Dropdown::add(0, StringIds::dropdown_stringid, StringIds::options_mode_windowed);
            Dropdown::add(1, StringIds::dropdown_stringid, StringIds::options_mode_fullscreen);
            Dropdown::add(2, StringIds::dropdown_stringid, StringIds::options_mode_fullscreen_window);

            auto selection = static_cast<uint16_t>(Config::get().display.mode);
            Dropdown::setItemSelected(selection);
        }

        static void screenModeDropdown([[maybe_unused]] const Window& self, int16_t selection)
        {
            if (selection == -1)
            {
                return;
            }

            auto new_mode = static_cast<Config::ScreenMode>(selection);
            if (new_mode == Config::get().display.mode)
            {
                return;
            }

#if !(defined(__APPLE__) && defined(__MACH__))
            Ui::setDisplayMode(new_mode);
#endif
        }

#pragma mark - Resolution dropdown

        // 0x004C0026
        static void resolutionMouseDown(const Window& self, [[maybe_unused]] WidgetIndex_t wi)
        {
            std::vector<Resolution> resolutions = getFullscreenResolutions();

            auto& dropdown = self.widgets[widx::display_resolution];
            Dropdown::showText2(self.x + dropdown.left, self.y + dropdown.top, dropdown.width(), dropdown.height(), self.getColour(WindowColour::secondary), resolutions.size(), 0x80);

            auto& cfg = Config::get();
            for (size_t i = 0; i < resolutions.size(); i++)
            {
                Dropdown::add(i, StringIds::dropdown_stringid, { StringIds::display_resolution_dropdown_format, (uint16_t)resolutions[i].width, (uint16_t)resolutions[i].height });
                if (cfg.display.fullscreenResolution.width == resolutions[i].width && cfg.display.fullscreenResolution.height == resolutions[i].height)
                {
                    Dropdown::setItemSelected((int16_t)i);
                }
            }
        }

        // 0x004C00F4
        static void resolutionDropdown([[maybe_unused]] const Window& self, int16_t index)
        {
            if (index == -1)
            {
                return;
            }
            std::vector<Resolution> resolutions = getFullscreenResolutions();
            Ui::setDisplayMode(Config::ScreenMode::fullscreen, { resolutions[index].width, resolutions[index].height });
        }

#pragma mark - Frame limit dropdown

        static void frameLimitMouseDown(const Window& self, [[maybe_unused]] WidgetIndex_t wi)
        {
            auto& dropdown = self.widgets[widx::frame_limit];
            Dropdown::show(self.x + dropdown.left, self.y + dropdown.top, dropdown.width(), dropdown.height(), self.getColour(WindowColour::secondary), 3, 0x80);

            Dropdown::add(0, StringIds::dropdown_stringid, StringIds::frameRateLimitInternal);
            Dropdown::add(1, StringIds::dropdown_stringid, StringIds::frameRateLimitVsync);
            Dropdown::add(2, StringIds::dropdown_stringid, StringIds::frameRateLimitUnrestricted);

            auto activeItem = 0U;
            if (Config::get().uncapFPS)
            {
                activeItem = Config::get().display.vsync ? 1 : 2;
            }

            Dropdown::setItemSelected(activeItem);
        }

        static void frameLimitDropdown(const Window& self, int16_t itemIndex)
        {
            if (itemIndex == -1)
            {
                return;
            }

            auto& config = Config::get();
            switch (itemIndex)
            {
                case 0: // vanilla
                    config.uncapFPS = 0;
                    config.display.vsync = 0;
                    break;
                case 1: // vsync
                    config.uncapFPS = 1;
                    config.display.vsync = 1;
                    break;
                case 2: // uncapped
                    config.uncapFPS = 1;
                    config.display.vsync = 0;
                    break;
            }

            auto& drawingEngine = Gfx::getDrawingEngine();
            if (drawingEngine.setVSync(config.display.vsync))
            {
                Config::write();
                WindowManager::invalidateWidget(self.type, self.number, widx::frame_limit);
            }
        }

#pragma mark -

        static void displayScaleMouseDown([[maybe_unused]] const Window& self, [[maybe_unused]] WidgetIndex_t wi, float adjust_by)
        {
            OpenLoco::Ui::adjustWindowScale(adjust_by);
        }

        // 0x004BFBB7
        static void onMouseDown(Window& self, WidgetIndex_t wi, [[maybe_unused]] const WidgetId id)
        {
            switch (id)
            {
                case Widx::kScreenModeBtn:
                    screenModeMouseDown(self, wi);
                    break;
                case Widx::kDisplayResolutionBtn:
                    resolutionMouseDown(self, wi);
                    break;
                case Widx::kDisplayScaleDownBtn:
                    displayScaleMouseDown(self, wi, -OpenLoco::Ui::ScaleFactor::step);
                    break;
                case Widx::kDisplayScaleUpBtn:
                    displayScaleMouseDown(self, wi, OpenLoco::Ui::ScaleFactor::step);
                    break;
                case Widx::kFrameLimitBtn:
                    frameLimitMouseDown(self, wi);
                    break;
            }
        }

        // 0x004BFBE8
        static void onDropdown(Window& self, [[maybe_unused]] WidgetIndex_t wi, const WidgetId id, int16_t item_index)
        {
            switch (id)
            {
                case Widx::kScreenModeBtn:
                    screenModeDropdown(self, item_index);
                    break;
                case Widx::kDisplayResolutionBtn:
                    resolutionDropdown(self, item_index);
                    break;
                case Widx::kFrameLimitBtn:
                    frameLimitDropdown(self, item_index);
                    break;
            }
        }

        // 0x004C01F5
        static void onTick(Window& self)
        {
            self.frameNo += 1;
            self.callPrepareDraw();
            WindowManager::invalidateWidget(self.type, self.number, self.currentTab + 4);
        }

        static void applyScreenModeRestrictions(Window& self)
        {
            if (Config::get().display.mode != Config::ScreenMode::fullscreen)
            {
                self.disabledWidgets |= (1ULL << Display::widx::display_resolution) | (1ULL << Display::widx::display_resolution_btn);
            }

#if !(defined(__APPLE__) && defined(__MACH__))
            Display::screenModeToggleEnabled(self);
#else
            self.disabledWidgets |= (1ULL << Display::widx::screen_mode)
                | (1ULL << Display::widx::screen_mode_btn)
                | (1ULL << Display::widx::display_resolution)
                | (1ULL << Display::widx::display_resolution_btn);
#endif
        }

        // 0x004BFA04
        static void prepareDraw(Window& self)
        {
            assert(self.currentTab == Common::tab::display);

            Common::prepareDraw(self);

            StringId screenModeStringId = StringIds::empty;
            switch (Config::get().display.mode)
            {
                case Config::ScreenMode::window:
                    screenModeStringId = StringIds::options_mode_windowed;
                    break;
                case Config::ScreenMode::fullscreen:
                    screenModeStringId = StringIds::options_mode_fullscreen;
                    break;
                case Config::ScreenMode::fullscreenBorderless:
                    screenModeStringId = StringIds::options_mode_fullscreen_window;
                    break;
            }
            self.widgets[widx::screen_mode].text = screenModeStringId;

            // Resolution.
            {
                auto args = FormatArguments(self.widgets[widx::display_resolution].textArgs);
                auto& resolution = Config::get().display.fullscreenResolution;
                args.push<uint16_t>(resolution.width);
                args.push<uint16_t>(resolution.height);
            }

            // Scale.
            {
                auto args = FormatArguments(self.widgets[widx::display_scale].textArgs);
                args.push<int32_t>(Config::get().scaleFactor * 100);
            }

            StringId frameLimitStringId = StringIds::frameRateLimitInternal;
            if (Config::get().uncapFPS)
            {
                if (Config::get().display.vsync)
                {
                    frameLimitStringId = StringIds::frameRateLimitVsync;
                }
                else
                {
                    frameLimitStringId = StringIds::frameRateLimitUnrestricted;
                }
            }
            self.widgets[widx::frame_limit].text = frameLimitStringId;

            if (Config::get().showFPS)
            {
                self.activatedWidgets |= (1ULL << widx::show_fps);
            }

            if (Config::get().scaleFactor <= OpenLoco::Ui::ScaleFactor::min)
            {
                self.disabledWidgets |= (1ULL << widx::display_scale_down_btn);
            }

            if (Config::get().scaleFactor >= OpenLoco::Ui::ScaleFactor::max)
            {
                self.disabledWidgets |= (1ULL << widx::display_scale_up_btn);
            }

            applyScreenModeRestrictions(self);
        }

        // 0x004BFAF9
        static void draw(Window& self, Gfx::DrawingContext& drawingCtx)
        {
            // Draw widgets.
            self.draw(drawingCtx);
        }

        static constexpr WindowEventList kEvents = {
            .onClose = Common::onClose,
            .onMouseUp = onMouseUp,
            .onMouseDown = onMouseDown,
            .onDropdown = onDropdown,
            .onTick = onTick,
            .prepareDraw = prepareDraw,
            .draw = draw,
            .applyTheme = Common::applyTheme,
        };

        static const WindowEventList& getEvents()
        {
            return kEvents;
        }
    }

    namespace Rendering
    {
        static constexpr Ui::Size kWindowSize = { 400, 315 };

        enum widx
        {
            frame_map_rendering = Common::widx::tab_miscellaneous + 1,
            vehicles_min_scale_label,
            vehicles_min_scale,
            vehicles_min_scale_btn,
            station_names_min_scale_label,
            station_names_min_scale,
            station_names_min_scale_btn,
            construction_marker_label,
            construction_marker,
            construction_marker_btn,
            landscape_smoothing,
            gridlines_on_landscape,
            cash_popup_rendering,
            show_company_ai_planning,

            frame_font,
            font_label,
            font,
            font_btn,
            font_size_label,
            font_size,
            font_size_value,
            font_offset_x_label,
            font_offset_x,
            font_offset_x_down_btn,
            font_offset_x_up_btn,
            font_offset_y_label,
            font_offset_y,
            font_offset_y_down_btn,
            font_offset_y_up_btn,

            frame_user_interface,
            toolbar_layout_label,
            toolbar_layout,
            toolbar_layout_btn,
            window_frame_style_label,
            window_frame_style,
            window_frame_style_btn,
        };

        namespace Widx
        {
            constexpr WidgetId kVehiclesMinScale{ "vehicles_min_scale" };
            constexpr WidgetId kVehiclesMinScaleBtn{ "vehicles_min_scale_btn" };
            constexpr WidgetId kStationNamesMinScale{ "station_names_min_scale" };
            constexpr WidgetId kStationNamesMinScaleBtn{ "station_names_min_scale_btn" };
            constexpr WidgetId kConstructionMarker{ "construction_marker" };
            constexpr WidgetId kConstructionMarkerBtn{ "construction_marker_btn" };
            constexpr WidgetId kLandscapeSmoothing{ "landscape_smoothing" };
            constexpr WidgetId kGridlinesOnLandscape{ "gridlines_on_landscape" };
            constexpr WidgetId kCashPopupRendering{ "cash_popup_rendering" };
            constexpr WidgetId kShowCompanyAiPlanning{ "show_company_ai_planning" };
            constexpr WidgetId kFont{ "font" };
            constexpr WidgetId kFontBtn{ "font_btn" };
            constexpr WidgetId kFontSize{ "font_size" };
            constexpr WidgetId kFontOffsetX{ "font_offset_x" };
            constexpr WidgetId kFontOffsetXDownBtn{ "font_offset_x_down_btn" };
            constexpr WidgetId kFontOffsetXUpBtn{ "font_offset_x_up_btn" };
            constexpr WidgetId kFontOffsetY{ "font_offset_y" };
            constexpr WidgetId kFontOffsetYDownBtn{ "font_offset_y_down_btn" };
            constexpr WidgetId kFontOffsetYUpBtn{ "font_offset_y_up_btn" };
            constexpr WidgetId kToolbarLayout{ "toolbar_layout" };
            constexpr WidgetId kToolbarLayoutBtn{ "toolbar_layout_btn" };
            constexpr WidgetId kWindowFrameStyle{ "window_frame_style" };
            constexpr WidgetId kWindowFrameStyleBtn{ "window_frame_style_btn" };
        }

        static constexpr int32_t kFontSizeSliderWidth = 100;

        static constexpr auto _widgets = makeWidgets(
            Common::makeCommonWidgets(kWindowSize, StringIds::title_options_rendering),
            Widgets::GroupBox({ 4, 49 }, { 392, 128 }, WindowColour::secondary, StringIds::frame_map_rendering),

            Widgets::Label({ 10, 63 }, { 215, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::vehicles_min_scale),
            Widgets::dropdownWidgets(Widx::kVehiclesMinScale, Widx::kVehiclesMinScaleBtn, { 235, 63 }, { 154, 12 }, WindowColour::secondary, StringIds::empty, StringIds::vehicles_min_scale_tip),

            Widgets::Label({ 10, 79 }, { 215, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::station_names_min_scale),
            Widgets::dropdownWidgets(Widx::kStationNamesMinScale, Widx::kStationNamesMinScaleBtn, { 235, 79 }, { 154, 12 }, WindowColour::secondary, StringIds::empty, StringIds::station_names_min_scale_tip),

            Widgets::Label({ 10, 95 }, { 215, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::construction_marker),
            Widgets::dropdownWidgets(Widx::kConstructionMarker, Widx::kConstructionMarkerBtn, { 235, 95 }, { 154, 12 }, WindowColour::secondary, StringIds::empty),

            Widgets::Checkbox(Widx::kLandscapeSmoothing, { 10, 110 }, { 346, 12 }, WindowColour::secondary, StringIds::landscape_smoothing, StringIds::landscape_smoothing_tip),
            Widgets::Checkbox(Widx::kGridlinesOnLandscape, { 10, 126 }, { 346, 12 }, WindowColour::secondary, StringIds::gridlines_on_landscape, StringIds::gridlines_on_landscape_tip),
            Widgets::Checkbox(Widx::kCashPopupRendering, { 10, 142 }, { 346, 12 }, WindowColour::secondary, StringIds::cash_popup_rendering, StringIds::tooltip_cash_popup_rendering),
            Widgets::Checkbox(Widx::kShowCompanyAiPlanning, { 10, 158 }, { 346, 12 }, WindowColour::secondary, StringIds::show_company_ai_planning, StringIds::show_company_ai_planning_tip),

            Widgets::GroupBox({ 4, 180 }, { 392, 78 }, WindowColour::secondary, StringIds::frame_font),
            Widgets::Label({ 10, 195 }, { 215, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::options_font),
            Widgets::dropdownWidgets(Widx::kFont, Widx::kFontBtn, { 235, 194 }, { 154, 12 }, WindowColour::secondary, StringIds::stringptr, StringIds::options_font_tip),
            Widgets::Label({ 10, 211 }, { 215, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::options_font_size),
            Widgets::Slider(Widx::kFontSize, { 235, 208 }, { kFontSizeSliderWidth, 24 }, WindowColour::secondary, Widget::kContentNull, StringIds::options_font_size_tip),
            Widgets::Label({ 340, 211 }, { 49, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::options_font_size_value),
            Widgets::Label({ 10, 227 }, { 215, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::options_font_offset_x),
            Widgets::stepperWidgets(Widx::kFontOffsetX, Widx::kFontOffsetXDownBtn, Widx::kFontOffsetXUpBtn, { 235, 226 }, { 154, 12 }, WindowColour::secondary, StringIds::int_32, StringIds::options_font_offset_tip),
            Widgets::Label({ 10, 243 }, { 215, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::options_font_offset_y),
            Widgets::stepperWidgets(Widx::kFontOffsetY, Widx::kFontOffsetYDownBtn, Widx::kFontOffsetYUpBtn, { 235, 242 }, { 154, 12 }, WindowColour::secondary, StringIds::int_32, StringIds::options_font_offset_tip),

            Widgets::GroupBox({ 4, 262 }, { 392, 47 }, WindowColour::secondary, StringIds::userInterfaceGroup),

            Widgets::Label({ 10, 277 }, { 215, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::preferred_toolbar_layout),
            Widgets::dropdownWidgets(Widx::kToolbarLayout, Widx::kToolbarLayoutBtn, { 235, 276 }, { 154, 12 }, WindowColour::secondary, StringIds::empty),

            Widgets::Label({ 10, 292 }, { 215, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::windowFrameStyle),
            Widgets::dropdownWidgets(Widx::kWindowFrameStyle, Widx::kWindowFrameStyleBtn, { 235, 291 }, { 154, 12 }, WindowColour::secondary, StringIds::empty, StringIds::windowFrameStyleTip)

        );

        // 0x004BFB8C
        static void onMouseUp(Window& self, WidgetIndex_t wi, [[maybe_unused]] const WidgetId id)
        {
            if (Common::onMouseUp(self, wi, id))
            {
                return;
            }

            switch (id)
            {
                case Widx::kLandscapeSmoothing:
                {
                    auto& cfg = OpenLoco::Config::get();
                    cfg.landscapeSmoothing ^= true;
                    Config::write();
                    Gfx::invalidateScreen();
                    return;
                }

                case Widx::kGridlinesOnLandscape:
                {
                    auto& cfg = OpenLoco::Config::get();
                    cfg.gridlinesOnLandscape ^= true;
                    Config::write();
                    Gfx::invalidateScreen();

                    auto main = WindowManager::getMainWindow();
                    if (main != nullptr)
                    {
                        main->viewports[0]->flags &= ~ViewportFlags::gridlines_on_landscape;

                        if (cfg.gridlinesOnLandscape)
                        {
                            main->viewports[0]->flags |= ViewportFlags::gridlines_on_landscape;
                        }
                    }

                    return;
                }

                case Widx::kCashPopupRendering:
                {
                    auto& cfg = OpenLoco::Config::get();
                    cfg.cashPopupRendering = !cfg.cashPopupRendering;
                    Config::write();
                    self.invalidate();
                    return;
                }

                case Widx::kShowCompanyAiPlanning:
                {
                    auto& cfg = OpenLoco::Config::get();
                    cfg.showAiPlanningAsGhosts = !cfg.showAiPlanningAsGhosts;
                    Config::write();
                    Gfx::invalidateScreen();
                }
            }
        }

#pragma mark - Construction Marker (Widget 19)

        // 0x004BFE2E
        static void constructionMarkerMouseDown(const Window& self, [[maybe_unused]] WidgetIndex_t wi)
        {
            auto& dropdown = self.widgets[widx::construction_marker];
            Dropdown::show(self.x + dropdown.left, self.y + dropdown.top, dropdown.width() - 4, dropdown.height(), self.getColour(WindowColour::secondary), 2, 0x80);

            Dropdown::add(0, StringIds::dropdown_stringid, StringIds::white);
            Dropdown::add(1, StringIds::dropdown_stringid, StringIds::translucent);
            Dropdown::setItemSelected(Config::get().constructionMarker);
        }

        // 0x004BFE98
        static void constructionMarkerDropdown(int16_t ax)
        {
            if (ax == -1)
            {
                return;
            }

            if (ax == Config::get().constructionMarker)
            {
                return;
            }

            auto& cfg = OpenLoco::Config::get();
            cfg.constructionMarker = ax;
            OpenLoco::Config::write();
            Gfx::invalidateScreen();
        }

#pragma mark - Vehicle zoom (Widget 15)

        // 0x004BFEBE
        static void vehicleZoomMouseDown(const Window& self, [[maybe_unused]] WidgetIndex_t wi)
        {
            auto& dropdown = self.widgets[widx::vehicles_min_scale];
            Dropdown::show(self.x + dropdown.left, self.y + dropdown.top, dropdown.width() - 4, dropdown.height(), self.getColour(WindowColour::secondary), 4, 0x80);

            Dropdown::add(0, StringIds::dropdown_stringid, StringIds::full_scale);
            Dropdown::add(1, StringIds::dropdown_stringid, StringIds::half_scale);
            Dropdown::add(2, StringIds::dropdown_stringid, StringIds::quarter_scale);
            Dropdown::add(3, StringIds::dropdown_stringid, StringIds::eighth_scale);
            Dropdown::setItemSelected(Config::get().vehiclesMinScale);
        }

        // 0x004BFF4C
        static void vehicleZoomDropdown(int16_t ax)
        {
            if (ax == -1)
            {
                return;
            }

            if (ax == Config::get().vehiclesMinScale)
            {
                return;
            }

            auto& cfg = OpenLoco::Config::get();
            cfg.vehiclesMinScale = ax;
            OpenLoco::Config::write();
            Gfx::invalidateScreen();
        }

#pragma mark - Station names minimum scale (Widget 17)

        // 0x004BFF72
        static void stationNamesScaleMouseDown(const Window& self, [[maybe_unused]] WidgetIndex_t wi)
        {
            auto& dropdown = self.widgets[widx::station_names_min_scale];
            Dropdown::show(self.x + dropdown.left, self.y + dropdown.top, dropdown.width() - 4, dropdown.height(), self.getColour(WindowColour::secondary), 4, 0x80);

            Dropdown::add(0, StringIds::dropdown_stringid, StringIds::full_scale);
            Dropdown::add(1, StringIds::dropdown_stringid, StringIds::half_scale);
            Dropdown::add(2, StringIds::dropdown_stringid, StringIds::quarter_scale);
            Dropdown::add(3, StringIds::dropdown_stringid, StringIds::eighth_scale);
            Dropdown::setItemSelected(Config::get().stationNamesMinScale);
        }

        // 0x004C0000
        static void stationNamesScaleDropdown(int16_t ax)
        {
            if (ax == -1)
            {
                return;
            }

            if (ax == Config::get().stationNamesMinScale)
            {
                return;
            }

            auto& cfg = OpenLoco::Config::get();
            cfg.stationNamesMinScale = ax;
            OpenLoco::Config::write();
            Gfx::invalidateScreen();
        }

        static void fontMouseDown(const Window& self, [[maybe_unused]] WidgetIndex_t wi)
        {
            auto& fontManager = Gfx::FontManager::get();
            fontManager.refreshAvailableFonts();
            const auto& fonts = fontManager.getAvailableFonts();
            if (fonts.empty())
            {
                return;
            }

            const auto count = std::min<size_t>(fonts.size(), 40);
            auto& dropdown = self.widgets[widx::font];
            Dropdown::show(self.x + dropdown.left, self.y + dropdown.top, dropdown.width() - 4, dropdown.height(), self.getColour(WindowColour::secondary), count, 0x80);

            const auto activeFont = fontManager.getActiveFontFileName();
            for (size_t i = 0; i < count; ++i)
            {
                Dropdown::add(i, StringIds::dropdown_stringptr, const_cast<char*>(fonts[i].displayName.c_str()));
                if (fonts[i].fileName == activeFont)
                {
                    Dropdown::setItemSelected(i);
                }
            }
        }

        static void fontDropdown(int16_t itemIndex)
        {
            if (itemIndex == -1)
            {
                return;
            }

            const auto& fonts = Gfx::FontManager::get().getAvailableFonts();
            if (itemIndex < 0 || static_cast<size_t>(itemIndex) >= fonts.size())
            {
                return;
            }

            auto& cfg = Config::get();
            const auto& selected = fonts[itemIndex];
            if (selected.fileName == cfg.font && selected.fileName == Gfx::FontManager::get().getActiveFontFileName())
            {
                return;
            }

            cfg.font = selected.fileName;
            if (!Gfx::FontManager::get().setActiveFont(selected.fileName))
            {
                cfg.font = Gfx::FontManager::get().getActiveFontFileName();
            }
            Config::write();
            Gfx::invalidateScreen();
        }

        static void fontSizeSliderMouseDown(Window& self, WidgetIndex_t wi)
        {
            Input::setClickRepeatTicks(31);

            auto mousePos = Input::getScrollLastLocation();
            int x = mousePos.x - self.x - self.widgets[wi].left - Widgets::kThumbHalfWidth;
            auto percent = std::clamp(x * kFontSizeSliderWidth / Widgets::kSliderPixelRange, 0, 100);

            const auto scale = Gfx::FontManager::kMinFontScale + (Gfx::FontManager::kMaxFontScale - Gfx::FontManager::kMinFontScale) * percent / 100.0f;
            Gfx::FontManager::get().setFontScale(scale);
            Config::get().fontScale = Gfx::FontManager::get().getFontScale();
            Config::write();

            self.invalidate();
            Gfx::invalidateScreen();
        }

        static void changeFontOffset(Window& self, int32_t deltaX, int32_t deltaY)
        {
            auto& cfg = Config::get();
            const auto offset = Gfx::FontManager::get().getFontOffset();
            const auto newX = std::clamp(offset.x + deltaX, Gfx::FontManager::kMinFontOffset, Gfx::FontManager::kMaxFontOffset);
            const auto newY = std::clamp(offset.y + deltaY, Gfx::FontManager::kMinFontOffset, Gfx::FontManager::kMaxFontOffset);
            if (newX == offset.x && newY == offset.y)
            {
                return;
            }

            Gfx::FontManager::get().setFontOffset(newX, newY);
            cfg.fontOffsetX = newX;
            cfg.fontOffsetY = newY;
            Config::write();

            self.invalidate();
            Gfx::invalidateScreen();
        }

        static void toolbarLayoutMouseDown(const Window& self, [[maybe_unused]] WidgetIndex_t wi)
        {
            auto& dropdown = self.widgets[widx::toolbar_layout];
            Dropdown::show(self.x + dropdown.left, self.y + dropdown.top, dropdown.width() - 4, dropdown.height(), self.getColour(WindowColour::secondary), 4, 0x80);

            Dropdown::add(0, StringIds::dropdown_stringid, StringIds::preferred_toolbar_layout_original_game);
            Dropdown::add(1, StringIds::dropdown_stringid, StringIds::preferred_toolbar_layout_horizontally_centred);
            Dropdown::add(2, StringIds::dropdown_stringid, StringIds::preferred_toolbar_layout_all_panels_on_top);
            Dropdown::add(3, StringIds::dropdown_stringid, StringIds::preferred_toolbar_layout_all_panels_centred_on_top);
            Dropdown::setItemSelected(enumValue(Config::get().toolbarLayout));
        }

        static void toolbarLayoutDropdown(int16_t selectedItem)
        {
            if (selectedItem == -1)
            {
                return;
            }

            if (selectedItem == enumValue(Config::get().toolbarLayout))
            {
                return;
            }

            auto& cfg = OpenLoco::Config::get();
            cfg.toolbarLayout = Config::ToolbarLayout(selectedItem);
            Config::write();
            Gui::resize();
            Gfx::invalidateScreen();
        }

        static void windowFrameStyleMouseDown(const Window& self, [[maybe_unused]] WidgetIndex_t wi)
        {
            auto& dropdown = self.widgets[widx::window_frame_style];
            Dropdown::show(self.x + dropdown.left, self.y + dropdown.top, dropdown.width() - 4, dropdown.height(), self.getColour(WindowColour::secondary), 3, 0x80);

            Dropdown::add(0, StringIds::dropdown_stringid, StringIds::windowFrameStyleGradient);
            Dropdown::add(1, StringIds::dropdown_stringid, StringIds::windowFrameStyleSolid);
            Dropdown::add(2, StringIds::dropdown_stringid, StringIds::windowFrameStyleTranslucent);
            Dropdown::setItemSelected(enumValue(Config::get().windowFrameStyle));
        }

        static void windowFrameStyleDropdown(int16_t selectedItem)
        {
            if (selectedItem == -1)
            {
                return;
            }

            if (selectedItem == enumValue(Config::get().windowFrameStyle))
            {
                return;
            }

            auto& cfg = OpenLoco::Config::get();
            cfg.windowFrameStyle = OpenLoco::Config::WindowFrameStyle(selectedItem);
            OpenLoco::Config::write();
            Gfx::invalidateScreen();
        }

        // 0x004BFBB7
        static void onMouseDown(Window& self, WidgetIndex_t wi, const WidgetId id)
        {
            switch (id)
            {
                case Widx::kConstructionMarkerBtn:
                    constructionMarkerMouseDown(self, wi);
                    break;
                case Widx::kVehiclesMinScaleBtn:
                    vehicleZoomMouseDown(self, wi);
                    break;
                case Widx::kStationNamesMinScaleBtn:
                    stationNamesScaleMouseDown(self, wi);
                    break;
                case Widx::kFontBtn:
                    fontMouseDown(self, wi);
                    break;
                case Widx::kFontSize:
                    fontSizeSliderMouseDown(self, wi);
                    break;
                case Widx::kFontOffsetXDownBtn:
                    changeFontOffset(self, -1, 0);
                    break;
                case Widx::kFontOffsetXUpBtn:
                    changeFontOffset(self, 1, 0);
                    break;
                case Widx::kFontOffsetYDownBtn:
                    changeFontOffset(self, 0, -1);
                    break;
                case Widx::kFontOffsetYUpBtn:
                    changeFontOffset(self, 0, 1);
                    break;
                case Widx::kToolbarLayoutBtn:
                    toolbarLayoutMouseDown(self, wi);
                    break;
                case Widx::kWindowFrameStyleBtn:
                    windowFrameStyleMouseDown(self, wi);
                    break;
            }
        }

        // 0x004BFBE8
        static void onDropdown([[maybe_unused]] Window& self, [[maybe_unused]] WidgetIndex_t wi, const WidgetId id, int16_t item_index)
        {
            switch (id)
            {
                case Widx::kConstructionMarkerBtn:
                    constructionMarkerDropdown(item_index);
                    break;
                case Widx::kVehiclesMinScaleBtn:
                    vehicleZoomDropdown(item_index);
                    break;
                case Widx::kStationNamesMinScaleBtn:
                    stationNamesScaleDropdown(item_index);
                    break;
                case Widx::kFontBtn:
                    fontDropdown(item_index);
                    break;
                case Widx::kToolbarLayoutBtn:
                    toolbarLayoutDropdown(item_index);
                    break;
                case Widx::kWindowFrameStyleBtn:
                    windowFrameStyleDropdown(item_index);
                    break;
            }
        }

        // 0x004C01F5
        static void onTick(Window& self)
        {
            self.frameNo += 1;
            self.callPrepareDraw();
            WindowManager::invalidateWidget(self.type, self.number, self.currentTab + 4);
        }

        // 0x004BFA04
        static void prepareDraw(Window& self)
        {
            assert(self.currentTab == Common::tab::rendering);

            Common::prepareDraw(self);

            if (Config::get().constructionMarker)
            {
                self.widgets[widx::construction_marker].text = StringIds::translucent;
            }
            else
            {
                self.widgets[widx::construction_marker].text = StringIds::white;
            }

            static constexpr StringId kScaleStringIds[] = {
                StringIds::full_scale,
                StringIds::half_scale,
                StringIds::quarter_scale,
                StringIds::eighth_scale,
            };

            self.widgets[widx::vehicles_min_scale].text = kScaleStringIds[Config::get().vehiclesMinScale];
            self.widgets[widx::station_names_min_scale].text = kScaleStringIds[Config::get().stationNamesMinScale];

            static constexpr StringId kToolbarLayoutStringIds[] = {
                StringIds::preferred_toolbar_layout_original_game,
                StringIds::preferred_toolbar_layout_horizontally_centred,
                StringIds::preferred_toolbar_layout_all_panels_on_top,
                StringIds::preferred_toolbar_layout_all_panels_centred_on_top,
            };

            self.widgets[widx::toolbar_layout].text = kToolbarLayoutStringIds[enumValue(Config::get().toolbarLayout)];

            static constexpr StringId kWindowStyleStringIds[] = {
                StringIds::windowFrameStyleGradient,
                StringIds::windowFrameStyleSolid,
                StringIds::windowFrameStyleTranslucent,
            };

            self.widgets[widx::window_frame_style].text = kWindowStyleStringIds[enumValue(Config::get().windowFrameStyle)];

            {
                auto args = FormatArguments(self.widgets[widx::font].textArgs);
                _chosenFont = Gfx::FontManager::get().getActiveFontDisplayName();
                if (_chosenFont.empty())
                {
                    _chosenFont = Config::get().font;
                }
                args.push(_chosenFont.c_str());
            }

            {
                const auto scale = Gfx::FontManager::get().getFontScale();
                const auto percent = (scale - Gfx::FontManager::kMinFontScale) / (Gfx::FontManager::kMaxFontScale - Gfx::FontManager::kMinFontScale);
                self.widgets[widx::font_size].content = Widgets::kThumbHalfWidth + static_cast<int32_t>(percent * Widgets::kSliderPixelRange);

                auto args = FormatArguments(self.widgets[widx::font_size_value].textArgs);
                args.push<int32_t>(static_cast<int32_t>(scale * 100.0f));
            }

            {
                const auto offset = Gfx::FontManager::get().getFontOffset();
                auto argsX = FormatArguments(self.widgets[widx::font_offset_x].textArgs);
                argsX.push<int32_t>(offset.x);
                auto argsY = FormatArguments(self.widgets[widx::font_offset_y].textArgs);
                argsY.push<int32_t>(offset.y);
            }

            if (Config::get().landscapeSmoothing)
            {
                self.activatedWidgets |= (1ULL << widx::landscape_smoothing);
            }

            if (Config::get().gridlinesOnLandscape)
            {
                self.activatedWidgets |= (1ULL << widx::gridlines_on_landscape);
            }

            if (Config::get().cashPopupRendering)
            {
                self.activatedWidgets |= (1ULL << widx::cash_popup_rendering);
            }

            if (Config::get().showAiPlanningAsGhosts)
            {
                self.activatedWidgets |= (1ULL << widx::show_company_ai_planning);
            }
        }

        // 0x004BFAF9
        static void draw(Window& self, Gfx::DrawingContext& drawingCtx)
        {
            // Draw widgets.
            self.draw(drawingCtx);
        }

        static constexpr WindowEventList kEvents = {
            .onClose = Common::onClose,
            .onMouseUp = onMouseUp,
            .onMouseDown = onMouseDown,
            .onDropdown = onDropdown,
            .onTick = onTick,
            .prepareDraw = prepareDraw,
            .draw = draw,
            .applyTheme = Common::applyTheme,
        };

        static const WindowEventList& getEvents()
        {
            return kEvents;
        }
    }

    namespace AudioTab
    {
        constexpr auto kNormalTextRowOffset = 14;

        constexpr auto kSoundGroupOffset = 49;
        constexpr auto kDeviceRowOffset = kNormalTextRowOffset;
        constexpr auto kSoundGroupHeight = kDeviceRowOffset + kNormalTextRowOffset + 4;

        constexpr auto kVolumeGroupOffset = kSoundGroupOffset + kSoundGroupHeight + 4;
        constexpr auto kVolumeFirstSliderYOffset = 16;
        constexpr auto kNumVolumeSliders = 6;
        constexpr auto kNumVolumeColumns = 2;
        constexpr auto kSliderRowHeight = 26;
        constexpr auto kSliderPrimaryLabelX = 12;
        constexpr auto kSliderPrimaryX = 82;
        constexpr auto kSliderSecondaryLabelX = 190;
        constexpr auto kSliderSecondaryX = 260;
        constexpr auto kSliderLabelWidth = 70;
        constexpr auto kSliderSize = Size{ 100, 24 };
        constexpr auto kVolumeGroupHeight = kVolumeFirstSliderYOffset + (kNumVolumeSliders / kNumVolumeColumns) * kSliderRowHeight;

        constexpr auto kMusicGroupOffset = kVolumeGroupOffset + kVolumeGroupHeight + 4;
        constexpr auto kPlayTitleMusicRowOffset = kNormalTextRowOffset;
        constexpr auto kPlayGameMusicRowOffset = kPlayTitleMusicRowOffset + kNormalTextRowOffset;
        constexpr auto kMusicGroupHeight = kPlayGameMusicRowOffset + kNormalTextRowOffset + 4;

        static constexpr Ui::Size kWindowSize = { 366, kMusicGroupOffset + kMusicGroupHeight + 4 };

        enum widx
        {
            frame_sound = Common::widx::tab_miscellaneous + 1,
            audio_device,
            audio_device_btn,

            frame_volume,
            volume_master_label,
            volume_master,
            volume_music_label,
            volume_music,
            volume_effects_label,
            volume_effects,
            volume_vehicles_label,
            volume_vehicles,
            volume_ui_label,
            volume_ui,
            volume_ambient_label,
            volume_ambient,

            frame_music,
            play_title_music,
            play_game_music,
            open_jukebox,
        };

        namespace Widx
        {
            constexpr WidgetId kAudioDevice{ "audio_device" };
            constexpr WidgetId kAudioDeviceBtn{ "audio_device_btn" };
            constexpr WidgetId kPlayTitleMusic{ "play_title_music" };
            constexpr WidgetId kVolumeMaster{ "volume_master" };
            constexpr WidgetId kVolumeMusic{ "volume_music" };
            constexpr WidgetId kVolumeEffects{ "volume_effects" };
            constexpr WidgetId kVolumeVehicles{ "volume_vehicles" };
            constexpr WidgetId kVolumeUi{ "volume_ui" };
            constexpr WidgetId kVolumeAmbient{ "volume_ambient" };
            constexpr WidgetId kPlayGameMusic{ "play_game_music" };
            constexpr WidgetId kOpenJukebox{ "open_jukebox" };
        }

        static constexpr int32_t getSliderRowY(uint8_t num)
        {
            return kVolumeGroupOffset + kVolumeFirstSliderYOffset + (kSliderRowHeight * (num / 2));
        };

        static constexpr auto _widgets = makeWidgets(
            Common::makeCommonWidgets(kWindowSize, StringIds::options_title_audio),

            Widgets::GroupBox({ 4, kSoundGroupOffset }, { kWindowSize.width - 8, kSoundGroupHeight }, WindowColour::secondary, StringIds::frame_sound),
            Widgets::dropdownWidgets(Widx::kAudioDevice, Widx::kAudioDeviceBtn, { 10, kSoundGroupOffset + kDeviceRowOffset }, { 346, 12 }, WindowColour::secondary, StringIds::stringid),

            Widgets::GroupBox({ 4, kVolumeGroupOffset }, { kWindowSize.width - 8, kVolumeGroupHeight }, WindowColour::secondary, StringIds::frame_volume),
            Widgets::Label({ kSliderPrimaryLabelX, getSliderRowY(0) + 3 }, { kSliderLabelWidth, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::master_volume),
            Widgets::Slider(Widx::kVolumeMaster, { kSliderPrimaryX, getSliderRowY(0) - 3 }, kSliderSize, WindowColour::secondary, Widget::kContentNull, StringIds::set_master_volume_tip),
            Widgets::Label({ kSliderSecondaryLabelX, getSliderRowY(1) + 3 }, { kSliderLabelWidth, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::music_channel_volume),
            Widgets::Slider(Widx::kVolumeMusic, { kSliderSecondaryX, getSliderRowY(1) - 3 }, kSliderSize, WindowColour::secondary, Widget::kContentNull, StringIds::set_music_channel_volume_tip),
            Widgets::Label({ kSliderPrimaryLabelX, getSliderRowY(2) + 3 }, { kSliderLabelWidth, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::effects_volume),
            Widgets::Slider(Widx::kVolumeEffects, { kSliderPrimaryX, getSliderRowY(2) - 3 }, kSliderSize, WindowColour::secondary, Widget::kContentNull, StringIds::set_effects_volume_tip),
            Widgets::Label({ kSliderSecondaryLabelX, getSliderRowY(3) + 3 }, { kSliderLabelWidth, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::vehicles_volume),
            Widgets::Slider(Widx::kVolumeVehicles, { kSliderSecondaryX, getSliderRowY(3) - 3 }, kSliderSize, WindowColour::secondary, Widget::kContentNull, StringIds::set_vehicles_volume_tip),
            Widgets::Label({ kSliderPrimaryLabelX, getSliderRowY(4) + 3 }, { kSliderLabelWidth, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::ui_volume),
            Widgets::Slider(Widx::kVolumeUi, { kSliderPrimaryX, getSliderRowY(4) - 3 }, kSliderSize, WindowColour::secondary, Widget::kContentNull, StringIds::set_ui_volume_tip),
            Widgets::Label({ kSliderSecondaryLabelX, getSliderRowY(5) + 3 }, { kSliderLabelWidth, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::ambient_volume),
            Widgets::Slider(Widx::kVolumeAmbient, { kSliderSecondaryX, getSliderRowY(5) - 3 }, kSliderSize, WindowColour::secondary, Widget::kContentNull, StringIds::set_ambient_volume_tip),

            Widgets::GroupBox({ 4, kMusicGroupOffset }, { kWindowSize.width - 8, kMusicGroupHeight }, WindowColour::secondary, StringIds::frame_music),
            Widgets::Checkbox(Widx::kPlayTitleMusic, { 10, kMusicGroupOffset + kPlayTitleMusicRowOffset }, { 346, 12 }, WindowColour::secondary, StringIds::play_title_music),
            Widgets::Checkbox(Widx::kPlayGameMusic, { 10, kMusicGroupOffset + kPlayGameMusicRowOffset }, { 173, 12 }, WindowColour::secondary, StringIds::play_game_music),
            Widgets::Button(Widx::kOpenJukebox, { 236, kMusicGroupOffset + kPlayGameMusicRowOffset }, { 120, 12 }, WindowColour::secondary, StringIds::options_open_jukebox)

        );

        static void audioDeviceMouseDown(const Window& self);
        static void audioDeviceDropdown(const Window& self, int16_t itemIndex);
        static void playTitleMusicOnMouseUp(Window& self);
        static void playGameMusicOnMouseUp(Window& self);
        static void volumeSliderMouseDown(Window& self, WidgetIndex_t wi);

        // 0x004C0217, 0x004C0217
        static void prepareDraw(Window& self)
        {
            assert(self.currentTab == Common::tab::audio);

            Common::prepareDraw(self);

            // Audio device
            {
                auto args = FormatArguments(self.widgets[widx::audio_device].textArgs);
                auto audioDeviceName = Audio::getCurrentDeviceName();
                if (audioDeviceName != nullptr)
                {
                    args.push(StringIds::stringptr);
                    args.push(audioDeviceName);
                }
                else
                {
                    args.push(StringIds::audio_device_none);
                }
            }

            auto getSliderPos = [](Audio::ChannelId channel) {
                auto volume = Audio::getChannelVolume(channel);
                return Widgets::kThumbHalfWidth + Audio::dbToPercent(volume) * Widgets::kSliderPixelRange / kSliderSize.width;
            };

            // Set volume sliders
            self.widgets[widx::volume_master].content = getSliderPos(Audio::ChannelId::master);
            self.widgets[widx::volume_music].content = getSliderPos(Audio::ChannelId::music);
            self.widgets[widx::volume_effects].content = getSliderPos(Audio::ChannelId::effects);
            self.widgets[widx::volume_vehicles].content = getSliderPos(Audio::ChannelId::vehicles);
            self.widgets[widx::volume_ui].content = getSliderPos(Audio::ChannelId::ui);
            self.widgets[widx::volume_ambient].content = getSliderPos(Audio::ChannelId::ambient);

            // Play music checkboxes
            if (Config::get().audio.playTitleMusic)
            {
                self.activatedWidgets |= (1ULL << widx::play_title_music);
            }
            if (Config::get().audio.playJukeboxMusic)
            {
                self.activatedWidgets |= (1ULL << widx::play_game_music);
            }

            // Disable open jukebox button when playing music is disabled
            if (!Config::get().audio.playJukeboxMusic)
            {
                self.disabledWidgets |= (1ULL << widx::open_jukebox);
            }
        }

        static void draw(Window& self, Gfx::DrawingContext& drawingCtx)
        {
            self.draw(drawingCtx);
        }

        static void onMouseUp(Window& self, WidgetIndex_t wi, const WidgetId id)
        {
            if (Common::onMouseUp(self, wi, id))
            {
                return;
            }

            switch (id)
            {
                case Widx::kPlayTitleMusic:
                    playTitleMusicOnMouseUp(self);
                    return;

                case Widx::kPlayGameMusic:
                    playGameMusicOnMouseUp(self);
                    return;

                case Widx::kOpenJukebox:
                    MusicJukebox::open();
                    return;
            }
        }

        static void onMouseDown(Window& self, WidgetIndex_t wi, const WidgetId id)
        {
            switch (id)
            {
                case Widx::kAudioDeviceBtn:
                    audioDeviceMouseDown(self);
                    break;
                case Widx::kVolumeMaster:
                case Widx::kVolumeMusic:
                case Widx::kVolumeEffects:
                case Widx::kVolumeVehicles:
                case Widx::kVolumeUi:
                case Widx::kVolumeAmbient:
                    volumeSliderMouseDown(self, wi);
                    break;
            }
        }

        static void onDropdown(Window& self, [[maybe_unused]] WidgetIndex_t widgetIndex, const WidgetId id, int16_t itemIndex)
        {
            switch (id)
            {
                case Widx::kAudioDeviceBtn:
                    audioDeviceDropdown(self, itemIndex);
                    break;
            }
        }

        // 0x004C043D
        static void audioDeviceMouseDown(const Window& self)
        {
            const auto& devices = Audio::getDevices();
            if (!devices.empty())
            {
                auto& dropdown = self.widgets[widx::audio_device];
                Dropdown::show(self.x + dropdown.left, self.y + dropdown.top, dropdown.width() - 4, dropdown.height(), self.getColour(WindowColour::secondary), devices.size(), 0x80);
                for (size_t i = 0; i < devices.size(); i++)
                {
                    auto name = devices[i].c_str();
                    Dropdown::add(i, StringIds::dropdown_stringid, { StringIds::stringptr, name });
                }

                auto currentDevice = Audio::getCurrentDevice();
                if (currentDevice != std::numeric_limits<size_t>().max())
                {
                    Dropdown::setItemSelected((int16_t)currentDevice);
                }
            }
        }

        // 0x004C04CA
        static void audioDeviceDropdown(const Window& self, int16_t itemIndex)
        {
            if (itemIndex != -1)
            {
                Audio::setDevice(itemIndex);

                // Start playing the title screen music again if applicable (Fix for #2689)
                auto& config = Config::get();
                if (SceneManager::isTitleMode() && config.audio.playTitleMusic)
                {
                    Audio::playMusic(Environment::PathId::css5, config.audio.mainVolume, true);
                }

                WindowManager::invalidateWidget(self.type, self.number, widx::audio_device);
            }
        }

        static void playTitleMusicOnMouseUp(Window& self)
        {
            auto& cfg = Config::get();
            cfg.audio.playTitleMusic = !cfg.audio.playTitleMusic;
            Config::write();
            self.invalidate();

            if (!SceneManager::isTitleMode())
            {
                return;
            }

            if (cfg.audio.playTitleMusic)
            {
                Audio::playMusic(Environment::PathId::css5, Config::get().audio.mainVolume, true);
            }
            else
            {
                Audio::stopMusic();
            }
            WindowManager::invalidate(WindowType::musicJukebox);
        }

        static void playGameMusicOnMouseUp(Window& self)
        {
            auto& cfg = Config::get();

            if (!SceneManager::isPlayMode())
            {
                cfg.audio.playJukeboxMusic = !cfg.audio.playJukeboxMusic;
                Config::write();
                self.invalidate();
                return;
            }

            // See also ToolbarTop.cpp's audioMenuDropdown
            if (cfg.audio.playJukeboxMusic)
            {
                Jukebox::disableMusic();
            }
            else
            {
                Jukebox::enableMusic();
            }

            WindowManager::invalidate(WindowType::musicJukebox);
            self.invalidate();
        }

        static Audio::ChannelId widgetToChannelId(WidgetIndex_t wi)
        {
            switch (wi)
            {
                case widx::volume_master:
                    return Audio::ChannelId::master;
                case widx::volume_music:
                    return Audio::ChannelId::music;
                case widx::volume_effects:
                    return Audio::ChannelId::effects;
                case widx::volume_vehicles:
                    return Audio::ChannelId::vehicles;
                case widx::volume_ui:
                    return Audio::ChannelId::ui;
                case widx::volume_ambient:
                    return Audio::ChannelId::ambient;
                default:
                    return Audio::ChannelId::master;
            }
        }

        static void saveChannelVolumeToConfig(Audio::ChannelId channel, int32_t volume)
        {
            auto& cfg = Config::get().audio;
            switch (channel)
            {
                case Audio::ChannelId::master:
                    cfg.masterVolume = volume;
                    break;
                case Audio::ChannelId::music:
                    cfg.musicVolume = volume;
                    break;
                case Audio::ChannelId::effects:
                    cfg.effectsVolume = volume;
                    break;
                case Audio::ChannelId::vehicles:
                    cfg.vehiclesVolume = volume;
                    break;
                case Audio::ChannelId::ui:
                    cfg.uiVolume = volume;
                    break;
                case Audio::ChannelId::ambient:
                    cfg.ambientVolume = volume;
                    break;
                default:
                    break;
            }
            Config::write();
        }

        static void volumeSliderMouseDown(Window& self, WidgetIndex_t wi)
        {
            Input::setClickRepeatTicks(31);

            auto mousePos = Input::getScrollLastLocation();
            int x = mousePos.x - self.x - self.widgets[wi].left - Widgets::kThumbHalfWidth;
            auto percent = std::clamp(x * kSliderSize.width / Widgets::kSliderPixelRange, 0, 100);

            auto channel = widgetToChannelId(wi);
            Audio::setChannelVolume(channel, Audio::percentToDb(percent));
            saveChannelVolumeToConfig(channel, percent);

            self.invalidate();
        }

        // 0x004C04E0, 0x004C0A37
        static void onTick(Window& self)
        {
            self.frameNo += 1;
            self.callPrepareDraw();
            WindowManager::invalidateWidget(self.type, self.number, self.currentTab + 4);
        }

        static constexpr WindowEventList kEvents = {
            .onClose = Common::onClose,
            .onMouseUp = onMouseUp,
            .onMouseDown = onMouseDown,
            .onDropdown = onDropdown,
            .onTick = onTick,
            .prepareDraw = prepareDraw,
            .draw = draw,
            .applyTheme = Common::applyTheme,
        };

        static const WindowEventList& getEvents()
        {
            return kEvents;
        }
    }

    namespace Regional
    {
        static constexpr Ui::Size kWindowSize = { 366, 167 };

        enum widx
        {
            language_label = Common::widx::tab_miscellaneous + 1,
            language,
            language_btn,
            distance_label,
            distance_speed,
            distance_speed_btn,
            heights_label,
            heights,
            heights_btn,
            currency_label,
            currency,
            currency_btn,
            preferred_currency_label,
            preferred_currency,
            preferred_currency_btn,
            preferred_currency_for_new_games,
            preferred_currency_always
        };

        namespace Widx
        {
            constexpr WidgetId kLanguage{ "language" };
            constexpr WidgetId kLanguageBtn{ "language_btn" };
            constexpr WidgetId kDistanceSpeed{ "distance_speed" };
            constexpr WidgetId kDistanceSpeedBtn{ "distance_speed_btn" };
            constexpr WidgetId kHeights{ "heights" };
            constexpr WidgetId kHeightsBtn{ "heights_btn" };
            constexpr WidgetId kCurrency{ "currency" };
            constexpr WidgetId kCurrencyBtn{ "currency_btn" };
            constexpr WidgetId kPreferredCurrency{ "preferred_currency" };
            constexpr WidgetId kPreferredCurrencyBtn{ "preferred_currency_btn" };
            constexpr WidgetId kPreferredCurrencyForNewGames{ "preferred_currency_for_new_games" };
            constexpr WidgetId kPreferredCurrencyAlways{ "preferred_currency_always" };
        }

        static constexpr auto _widgets = makeWidgets(
            Common::makeCommonWidgets(kWindowSize, StringIds::options_title_regional),

            Widgets::Label({ 10, 49 }, { 173, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::options_language),
            Widgets::dropdownWidgets(Widx::kLanguage, Widx::kLanguageBtn, { 183, 49 }, { 173, 12 }, WindowColour::secondary, StringIds::stringptr),

            Widgets::Label({ 10, 69 }, { 173, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::distance_and_speed),
            Widgets::dropdownWidgets(Widx::kDistanceSpeed, Widx::kDistanceSpeedBtn, { 183, 69 }, { 173, 12 }, WindowColour::secondary, StringIds::stringid),

            Widgets::Label({ 10, 84 }, { 173, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::heights),
            Widgets::dropdownWidgets(Widx::kHeights, Widx::kHeightsBtn, { 183, 84 }, { 173, 12 }, WindowColour::secondary, StringIds::stringid),

            Widgets::Label({ 10, 104 }, { 173, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::current_game_currency),
            Widgets::dropdownWidgets(Widx::kCurrency, Widx::kCurrencyBtn, { 183, 104 }, { 173, 12 }, WindowColour::secondary, StringIds::stringid, StringIds::current_game_currency_tip),

            Widgets::Label({ 10, 119 }, { 173, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::new_game_currency),
            Widgets::dropdownWidgets(Widx::kPreferredCurrency, Widx::kPreferredCurrencyBtn, { 183, 119 }, { 173, 12 }, WindowColour::secondary, StringIds::preferred_currency_buffer, StringIds::new_game_currency_tip),

            Widgets::Checkbox(Widx::kPreferredCurrencyForNewGames, { 10, 134 }, { 346, 12 }, WindowColour::secondary, StringIds::use_preferred_currency_new_game, StringIds::use_preferred_currency_new_game_tip),
            Widgets::Checkbox(Widx::kPreferredCurrencyAlways, { 10, 148 }, { 346, 12 }, WindowColour::secondary, StringIds::use_preferred_currency_always, StringIds::use_preferred_currency_always_tip)

        );

        static void languageMouseDown(const Window& self);
        static void languageDropdown(Window& self, int16_t itemIndex);
        static void currencyMouseDown(const Window& self);
        static void currencyDropdown(Window& self, int16_t itemIndex);
        static void preferredCurrencyMouseDown(const Window& self);
        static void preferredCurrencyDropdown(Window& self, int16_t itemIndex);
        static void preferredCurrencyNewGameMouseUp(Window& self);
        static void preferredCurrencyAlwaysMouseUp(Window& self);
        static void distanceSpeedMouseDown(const Window& self);
        static void distanceSpeedDropdown(const Window& self, int16_t itemIndex);
        static void heightsLabelsMouseDown(const Window& self);
        static void heightsLabelsDropdown(const Window& self, int16_t itemIndex);

        // 0x004C0A59
        static void prepareDraw(Window& self)
        {
            assert(self.currentTab == Common::tab::regional);

            Common::prepareDraw(self);

            {
                auto args = FormatArguments(self.widgets[widx::language].textArgs);

                auto& language = Localisation::getDescriptorForLanguage(Config::get().language);
                _chosenLanguage = language.nativeName;
                args.push(_chosenLanguage.c_str());
            }

            {
                auto args = FormatArguments(self.widgets[widx::distance_speed].textArgs);

                StringId current_measurement_format = StringIds::imperial;
                if (OpenLoco::Config::get().measurementFormat == Config::MeasurementFormat::metric)
                {
                    current_measurement_format = StringIds::metric;
                }

                args.push(current_measurement_format);
            }

            {
                auto args = FormatArguments(self.widgets[widx::currency].textArgs);
                args.push(ObjectManager::get<CurrencyObject>()->name);
            }

            {
                auto args = FormatArguments(self.widgets[widx::heights].textArgs);

                StringId current_height_units = StringIds::height_units;
                if (!OpenLoco::Config::get().showHeightAsUnits)
                {
                    current_height_units = StringIds::height_real_values;
                }

                args.push(current_height_units);
            }

            if (Config::get().usePreferredCurrencyForNewGames)
            {
                self.activatedWidgets |= (1ULL << widx::preferred_currency_for_new_games);
            }

            if (Config::get().usePreferredCurrencyAlways)
            {
                self.activatedWidgets |= (1ULL << widx::preferred_currency_always);
            }

            if (Config::get().usePreferredCurrencyAlways || SceneManager::isTitleMode())
            {
                self.disabledWidgets |= (1ULL << widx::currency);
                self.disabledWidgets |= (1ULL << widx::currency_btn);
            }
        }

        // 0x004C0B5B
        static void draw(Window& self, Gfx::DrawingContext& drawingCtx)
        {
            // Draw widgets.
            self.draw(drawingCtx);
        }

        static void onMouseUp(Window& self, WidgetIndex_t wi, const WidgetId id)
        {
            if (Common::onMouseUp(self, wi, id))
            {
                return;
            }

            switch (id)
            {
                case Widx::kPreferredCurrencyForNewGames:
                    preferredCurrencyNewGameMouseUp(self);
                    return;

                case Widx::kPreferredCurrencyAlways:
                    preferredCurrencyAlwaysMouseUp(self);
                    return;
            }
        }

        // 0x004BFBB7
        static void onMouseDown(Window& self, [[maybe_unused]] WidgetIndex_t wi, const WidgetId id)
        {
            switch (id)
            {
                case Widx::kLanguageBtn:
                    languageMouseDown(self);
                    break;
                case Widx::kHeightsBtn:
                    heightsLabelsMouseDown(self);
                    break;
                case Widx::kDistanceSpeedBtn:
                    distanceSpeedMouseDown(self);
                    break;
                case Widx::kCurrencyBtn:
                    currencyMouseDown(self);
                    break;
                case Widx::kPreferredCurrencyBtn:
                    preferredCurrencyMouseDown(self);
                    break;
            }
        }

        // 0x004C0C4A
        static void onDropdown(Ui::Window& self, [[maybe_unused]] WidgetIndex_t widgetIndex, const WidgetId id, int16_t itemIndex)
        {
            switch (id)
            {
                case Widx::kLanguageBtn:
                    languageDropdown(self, itemIndex);
                    break;

                case Widx::kHeightsBtn:
                    heightsLabelsDropdown(self, itemIndex);
                    break;

                case Widx::kDistanceSpeedBtn:
                    distanceSpeedDropdown(self, itemIndex);
                    break;

                case Widx::kCurrencyBtn:
                    currencyDropdown(self, itemIndex);
                    break;

                case Widx::kPreferredCurrencyBtn:
                    preferredCurrencyDropdown(self, itemIndex);
                    break;
            }
        }

        static void languageMouseDown(const Window& self)
        {
            const auto lds = Localisation::getLanguageDescriptors();
            uint8_t numLanguages = static_cast<uint8_t>(lds.size());

            auto& dropdown = self.widgets[widx::language];
            Dropdown::show(self.x + dropdown.left, self.y + dropdown.top, dropdown.width() - 4, dropdown.height(), self.getColour(WindowColour::secondary), numLanguages - 1, 0x80);

            std::string& current_language = Config::get().language;

            for (uint8_t index = 1; index < numLanguages; index++)
            {
                auto& ld = lds[index];
                Dropdown::add(index - 1, StringIds::dropdown_stringptr, (char*)ld.nativeName.c_str());

                if (ld.locale == current_language)
                {
                    Dropdown::setItemSelected(index - 1);
                }
            }
        }

        static void languageDropdown(Window& self, int16_t itemIndex)
        {
            if (itemIndex == -1)
            {
                self.invalidate();
                return;
            }

            const auto lds = Localisation::getLanguageDescriptors();
            const auto& ld = lds[itemIndex + 1];
            Config::get().language = ld.locale;
            Config::write();
            Localisation::loadLanguageFile();
            // Reloading the objects will force objects to load the new language
            ObjectManager::reloadAll();
            Gfx::invalidateScreen();

            // Rebuild the scenario index to use the new language.
            ScenarioManager::loadIndex(true);
        }

        // 0x004C0C73
        static void currencyMouseDown(const Window& self)
        {
            auto& dropdown = self.widgets[widx::currency];
            auto numItems = ObjectManager::getNumAvailableObjectsByType(ObjectType::currency);
            Dropdown::show(self.x + dropdown.left, self.y + dropdown.top, dropdown.width() - 4, dropdown.height(), self.getColour(WindowColour::secondary), numItems, 0x80);

            int index = -1;
            for (auto& object : _availableCurrencies)
            {
                index++;
                Dropdown::add(index, StringIds::dropdown_stringptr, object.name.c_str());

                if ((_objectListSelection[object.index] & ObjectManager::SelectedObjectsFlags::selected) != ObjectManager::SelectedObjectsFlags::none)
                {
                    Dropdown::setItemSelected(index);
                }
            }
        }

        // 0x004C0D33
        static void currencyDropdown(Window& self, int16_t itemIndex)
        {
            if (itemIndex == -1)
            {
                self.invalidate();
                return;
            }

            int index = -1;
            for (const auto& object : _availableCurrencies)
            {
                index++;
                if (index == itemIndex)
                {
                    auto ebp = ObjectManager::getActiveObject(ObjectType::currency, _objectListSelection);

                    if (ebp.index != ObjectManager::kNullObjectIndex)
                    {
                        ObjectManager::unload(ebp.object._header);
                    }

                    ObjectManager::load(object.header);
                    ObjectManager::reloadAll();
                    Gfx::loadCurrency();
                    ObjectManager::markOnlyLoadedObjects(_objectListSelection);

                    break;
                }
            }

            self.invalidate();
        }

        // 0x004C0DCF
        static void preferredCurrencyMouseDown(const Window& self)
        {
            auto& dropdown = self.widgets[widx::preferred_currency];
            auto numItems = ObjectManager::getNumAvailableObjectsByType(ObjectType::currency);
            Dropdown::show(self.x + dropdown.left, self.y + dropdown.top, dropdown.width() - 4, dropdown.height(), self.getColour(WindowColour::secondary), numItems, 0x80);

            int index = -1;
            for (auto& object : _availableCurrencies)
            {
                index++;
                Dropdown::add(index, StringIds::dropdown_stringptr, object.name.c_str());

                if (OpenLoco::Config::get().preferredCurrency == object.header)
                {
                    Dropdown::setItemSelected(index);
                }
            }
        }

        // 0x004C0E82
        static void preferredCurrencyDropdown(Window& self, int16_t itemIndex)
        {
            if (itemIndex == -1)
            {
                self.invalidate();
                return;
            }

            int index = -1;
            for (const auto& object : _availableCurrencies)
            {
                index++;

                if (index == itemIndex)
                {
                    auto& cfg = OpenLoco::Config::get();
                    cfg.preferredCurrency = object.header;

                    setPreferredCurrencyNameBuffer();
                    Config::write();
                    Scenario::loadPreferredCurrencyAlways();
                    ObjectManager::markOnlyLoadedObjects(_objectListSelection);

                    break;
                }
            }

            self.invalidate();
        }

        // 0x004C0F14
        static void preferredCurrencyNewGameMouseUp(Window& self)
        {
            auto& cfg = OpenLoco::Config::get();
            cfg.usePreferredCurrencyForNewGames ^= true;
            Config::write();

            self.invalidate();
        }

        // 0x004C0F27
        static void preferredCurrencyAlwaysMouseUp(Window& self)
        {
            auto& cfg = OpenLoco::Config::get();
            cfg.usePreferredCurrencyAlways ^= true;
            Config::write();

            Scenario::loadPreferredCurrencyAlways();
            ObjectManager::markOnlyLoadedObjects(_objectListSelection);

            self.invalidate();
        }

        // 0x004C0F49
        static void distanceSpeedMouseDown(const Window& self)
        {
            auto& dropdown = self.widgets[widx::distance_speed];
            Dropdown::show(self.x + dropdown.left, self.y + dropdown.top, dropdown.width() - 4, dropdown.height(), self.getColour(WindowColour::secondary), 2, 0x80);

            Dropdown::add(0, StringIds::dropdown_stringid, StringIds::imperial);
            Dropdown::add(1, StringIds::dropdown_stringid, StringIds::metric);
            Dropdown::setItemSelected(static_cast<uint8_t>(Config::get().measurementFormat));
        }

        // 0x004C0FB3
        static void distanceSpeedDropdown([[maybe_unused]] const Window& self, int16_t itemIndex)
        {
            if (itemIndex == -1)
            {
                return;
            }

            auto& cfg = Config::get();
            cfg.measurementFormat = Config::MeasurementFormat(itemIndex);

            // 0x004C0FC2
            cfg.heightMarkerOffset = 0;
            if (!cfg.showHeightAsUnits)
            {
                cfg.heightMarkerOffset = cfg.measurementFormat == Config::MeasurementFormat::imperial ? 1 : 2;
            }

            Config::write();
            Gfx::invalidateScreen();
        }

        // 0x004C0FFA
        static void heightsLabelsMouseDown(const Window& self)
        {
            auto& dropdown = self.widgets[widx::heights];
            Dropdown::show(self.x + dropdown.left, self.y + dropdown.top, dropdown.width() - 4, dropdown.height(), self.getColour(WindowColour::secondary), 2, 0x80);

            Dropdown::add(0, StringIds::dropdown_stringid, StringIds::height_units);
            Dropdown::add(1, StringIds::dropdown_stringid, StringIds::height_real_values);

            int selectedItem = 0;
            if (!Config::get().showHeightAsUnits)
            {
                selectedItem = 1;
            }
            Dropdown::setItemSelected(selectedItem);
        }

        // 0x004C106C
        static void heightsLabelsDropdown([[maybe_unused]] const Window& self, int16_t index)
        {
            if (index == -1)
            {
                return;
            }

            auto& cfg = Config::get();
            cfg.showHeightAsUnits = index == 0;

            // 0x004C0FC2
            cfg.heightMarkerOffset = 0;
            if (!cfg.showHeightAsUnits)
            {
                cfg.heightMarkerOffset = cfg.measurementFormat == Config::MeasurementFormat::imperial ? 1 : 2;
            }

            Config::write();
            Gfx::invalidateScreen();
        }

        // 0x004C1195
        static void onTick(Window& self)
        {
            self.frameNo += 1;
            self.callPrepareDraw();
            WindowManager::invalidateWidget(self.type, self.number, self.currentTab + 4);
        }

        static constexpr WindowEventList kEvents = {
            .onClose = Common::onClose,
            .onMouseUp = onMouseUp,
            .onMouseDown = onMouseDown,
            .onDropdown = onDropdown,
            .onTick = onTick,
            .prepareDraw = prepareDraw,
            .draw = draw,
            .applyTheme = Common::applyTheme,
        };

        static const WindowEventList& getEvents()
        {
            return kEvents;
        }
    }

    namespace Controls
    {
        enum widx
        {
            edge_scrolling = Common::widx::tab_miscellaneous + 1,
            zoom_to_cursor,
            invert_right_mouse_view_pan,
            toolbar_auto_menu,
            customize_keys
        };

        namespace Widx
        {
            constexpr WidgetId kEdgeScrolling{ "edge_scrolling" };
            constexpr WidgetId kZoomToCursor{ "zoom_to_cursor" };
            constexpr WidgetId kInvertRightMouseViewPan{ "invert_right_mouse_view_pan" };
            constexpr WidgetId kToolbarMenuAuto{ "toolbar_auto_menu" };
            constexpr WidgetId kCustomizeKeys{ "customize_keys" };
        }

        static constexpr Ui::Size kWindowSize = { 366, 129 };

        static constexpr auto _widgets = makeWidgets(
            Common::makeCommonWidgets(kWindowSize, StringIds::options_title_controls),
            Widgets::Checkbox(Widx::kEdgeScrolling, { 10, 49 }, { 346, 12 }, WindowColour::secondary, StringIds::scroll_screen_edge, StringIds::scroll_screen_edge_tip),
            Widgets::Checkbox(Widx::kZoomToCursor, { 10, 64 }, { 346, 12 }, WindowColour::secondary, StringIds::zoom_to_cursor, StringIds::zoom_to_cursor_tip),
            Widgets::Checkbox(Widx::kInvertRightMouseViewPan, { 10, 79 }, { 346, 12 }, WindowColour::secondary, StringIds::invert_right_mouse_dragging, StringIds::tooltip_invert_right_mouse_dragging),
            Widgets::Checkbox(Widx::kToolbarMenuAuto, { 10, 94 }, { 346, 12 }, WindowColour::secondary, StringIds::toolbar_auto_menu),
            Widgets::Button(Widx::kCustomizeKeys, { 26, 109 }, { 160, 12 }, WindowColour::secondary, StringIds::customise_keys, StringIds::customise_keys_tip)

        );

        static void edgeScrollingMouseUp(Window& self);
        static void zoomToCursorMouseUp(Window& self);
        static void invertRightMouseViewPan(Window& self);
        static void toolbarAutoMenuMouseUp(Window& self);
        static void openKeyboardShortcuts();

        static void prepareDraw(Window& self)
        {
            assert(self.currentTab == Common::tab::controls);

            Common::prepareDraw(self);

            self.activatedWidgets &= ~(1ULL << widx::edge_scrolling | 1ULL << widx::zoom_to_cursor | 1ULL << widx::invert_right_mouse_view_pan);
            if (Config::get().edgeScrolling)
            {
                self.activatedWidgets |= (1ULL << widx::edge_scrolling);
            }
            if (Config::get().zoomToCursor)
            {
                self.activatedWidgets |= (1ULL << widx::zoom_to_cursor);
            }
            if (Config::get().invertRightMouseViewPan)
            {
                self.activatedWidgets |= (1ULL << widx::invert_right_mouse_view_pan);
            }
            if (Config::get().toolbarAutoMenu)
            {
                self.activatedWidgets |= (1ULL << widx::toolbar_auto_menu);
            }
        }

        // 0x004C113F
        static void draw(Window& self, Gfx::DrawingContext& drawingCtx)
        {
            self.draw(drawingCtx);
        }

        // 0x004C114A
        static void onMouseUp(Window& self, WidgetIndex_t wi, [[maybe_unused]] const WidgetId id)
        {
            if (Common::onMouseUp(self, wi, id))
            {
                return;
            }

            switch (id)
            {
                case Widx::kCustomizeKeys:
                    openKeyboardShortcuts();
                    break;

                case Widx::kEdgeScrolling:
                    edgeScrollingMouseUp(self);
                    break;

                case Widx::kZoomToCursor:
                    zoomToCursorMouseUp(self);
                    break;

                case Widx::kInvertRightMouseViewPan:
                    invertRightMouseViewPan(self);
                    break;

                case Widx::kToolbarMenuAuto:
                    toolbarAutoMenuMouseUp(self);
                    break;
            }
        }

        // 0x004C117A
        static void edgeScrollingMouseUp(Window& self)
        {
            auto& cfg = OpenLoco::Config::get();
            cfg.edgeScrolling = !cfg.edgeScrolling;
            Config::write();

            self.invalidate();
        }

        static void zoomToCursorMouseUp(Window& self)
        {
            auto& cfg = OpenLoco::Config::get();
            cfg.zoomToCursor = !cfg.zoomToCursor;
            Config::write();

            self.invalidate();
        }

        static void invertRightMouseViewPan(Window& self)
        {
            auto& cfg = OpenLoco::Config::get();
            cfg.invertRightMouseViewPan = !cfg.invertRightMouseViewPan;
            Config::write();

            self.invalidate();
        }

        static void toolbarAutoMenuMouseUp(Window& self)
        {
            auto& cfg = OpenLoco::Config::get();
            cfg.toolbarAutoMenu = !cfg.toolbarAutoMenu;
            Config::write();

            self.invalidate();
        }

        // 0x004C118D
        static void openKeyboardShortcuts()
        {
            KeyboardShortcuts::open();
        }

        // 0x004C1195
        static void onTick(Window& self)
        {
            self.frameNo += 1;
            self.callPrepareDraw();
            WindowManager::invalidateWidget(self.type, self.number, self.currentTab + 4);
        }

        static constexpr WindowEventList kEvents = {
            .onClose = Common::onClose,
            .onMouseUp = onMouseUp,
            .onTick = onTick,
            .prepareDraw = prepareDraw,
            .draw = draw,
            .applyTheme = Common::applyTheme,
        };

        static const WindowEventList& getEvents()
        {
            return kEvents;
        }
    }

    namespace Company
    {
        static constexpr Ui::Size kWindowSize = { 420, 187 };

        enum widx
        {
            groupPreferredOwner = Common::widx::tab_miscellaneous + 1,

            usePreferredOwnerFace,
            changeOwnerFaceBtn,
            labelOwnerFace,

            usePreferredOwnerName,
            changeOwnerNameBtn,
            labelPreferredOwnerName,

            ownerFacePreview,

            groupPreferredCompany,
            usePreferredCompanyName,
            changeCompanyNameBtn,
            labelPreferredCompanyName,
        };

        namespace Widx
        {
            constexpr WidgetId kUsePreferredOwnerFace{ "usePreferredOwnerFace" };
            constexpr WidgetId kChangeOwnerFaceBtn{ "changeOwnerFaceBtn" };
            constexpr WidgetId kLabelOwnerFace{ "labelOwnerFace" };
            constexpr WidgetId kUsePreferredOwnerName{ "usePreferredOwnerName" };
            constexpr WidgetId kChangeOwnerNameBtn{ "changeOwnerNameBtn" };
            constexpr WidgetId kLabelPreferredOwnerName{ "labelPreferredOwnerName" };
            constexpr WidgetId kOwnerFacePreview{ "ownerFacePreview" };
            constexpr WidgetId kUsePreferredCompanyName{ "usePreferredCompanyName" };
            constexpr WidgetId kChangeCompanyNameBtn{ "changeCompanyNameBtn" };
            constexpr WidgetId kLabelPreferredCompanyName{ "labelPreferredCompanyName" };
        }

        static constexpr auto _widgets = makeWidgets(
            Common::makeCommonWidgets(kWindowSize, StringIds::options_title_company),

            // Preferred owner group
            Widgets::GroupBox({ 4, 50 }, { 412, 80 }, WindowColour::secondary, StringIds::preferred_owner_name),

            // Preferred owner face
            Widgets::Checkbox(Widx::kUsePreferredOwnerFace, { 10, 64 }, { 400, 12 }, WindowColour::secondary, StringIds::usePreferredCompanyFace, StringIds::usePreferredCompanyFaceTip),
            Widgets::Button(Widx::kChangeOwnerFaceBtn, { 265, 79 }, { 75, 12 }, WindowColour::secondary, StringIds::change),
            Widgets::Label(Widx::kLabelOwnerFace, { 24, 79 }, { 240, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::currentPreferredFace),

            // Preferred owner name
            Widgets::Checkbox(Widx::kUsePreferredOwnerName, { 10, 97 }, { 400, 12 }, WindowColour::secondary, StringIds::use_preferred_owner_name, StringIds::use_preferred_owner_name_tip),
            Widgets::Button(Widx::kChangeOwnerNameBtn, { 265, 112 }, { 75, 12 }, WindowColour::secondary, StringIds::change),
            Widgets::Label(Widx::kLabelPreferredOwnerName, { 24, 112 }, { 240, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::wcolour2_preferred_owner_name),

            // Preferred owner preview
            Widgets::ImageButton(Widx::kOwnerFacePreview, { 345, 59 }, { 66, 66 }, WindowColour::secondary, Widget::kContentNull),

            // Preferred company group
            Widgets::GroupBox({ 4, 135 }, { 412, 47 }, WindowColour::secondary, StringIds::preferred_company_name),

            // Preferred company name
            Widgets::Checkbox(Widx::kUsePreferredCompanyName, { 10, 149 }, { 400, 12 }, WindowColour::secondary, StringIds::use_preferred_company_name, StringIds::use_preferred_company_name_tip),
            Widgets::Button(Widx::kChangeCompanyNameBtn, { 265, 164 }, { 75, 12 }, WindowColour::secondary, StringIds::change),
            Widgets::Label(Widx::kLabelPreferredCompanyName, { 24, 164 }, { 240, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::wcolour2_preferred_company_name)

            // TODO: default colours?

        );

        static void loadPreferredFace(Window& self)
        {
            if (WindowManager::getCurrentModalType() == WindowType::companyFaceSelection)
            {
                self.object = nullptr;
                return;
            }

            auto& preferredOwnerFace = Config::get().preferredOwnerFace;

            if (self.object != nullptr)
            {
                // Ensure our temporary object is still loaded
                auto* object = ObjectManager::getTemporaryObject();
                if (object == reinterpret_cast<Object*>(self.object))
                {
                    return;
                }
            }

            ObjectManager::freeTemporaryObject();
            if (ObjectManager::loadTemporaryObject(preferredOwnerFace))
            {
                self.object = reinterpret_cast<std::byte*>(ObjectManager::getTemporaryObject());
            }
            else
            {
                // Can't be loaded? Disable the option
                auto& cfg = Config::get();
                cfg.usePreferredOwnerFace = false;
                cfg.preferredOwnerFace = kEmptyObjectHeader;
                Config::write();

                self.object = nullptr;
            }
        }

        static void prepareDraw(Window& self)
        {
            assert(self.currentTab == Common::tab::company);

            Common::prepareDraw(self);

            if (Config::get().usePreferredOwnerName)
            {
                self.activatedWidgets |= (1ULL << widx::usePreferredOwnerName);
            }
            else
            {
                self.disabledWidgets |= (1ULL << widx::changeOwnerNameBtn);
            }

            if (Config::get().usePreferredOwnerFace)
            {
                self.activatedWidgets |= (1ULL << widx::usePreferredOwnerFace);
            }
            else
            {
                self.disabledWidgets |= ((1ULL << widx::changeOwnerFaceBtn) | (1ULL << widx::ownerFacePreview));

                self.widgets[widx::labelOwnerFace].text = StringIds::empty;
                self.widgets[widx::ownerFacePreview].content = Widget::kContentNull;

                self.object = nullptr;
            }

            if (Config::get().usePreferredCompanyName)
            {
                self.activatedWidgets |= (1ULL << widx::usePreferredCompanyName);
            }
            else
            {
                self.disabledWidgets |= (1ULL << widx::changeCompanyNameBtn);
            }

            // Set preferred owner name.
            {
                // TODO: Do not share this buffer, also unsafe, we should change the localisation to use a string pointer.
                auto buffer = StringManager::getBufferString(StringIds::buffer_2039);
                const char* playerName = Config::get().preferredOwnerName.c_str();
                strcpy(buffer, playerName);
                buffer[strlen(playerName)] = '\0';

                FormatArguments args{ self.widgets[widx::labelPreferredOwnerName].textArgs };
                args.push(StringIds::buffer_2039);
            }

            // Set preferred owner face.
            if (self.object != nullptr)
            {
                const CompetitorObject* competitor = reinterpret_cast<CompetitorObject*>(self.object);

                self.widgets[widx::labelOwnerFace].text = StringIds::currentPreferredFace;

                FormatArguments args{ self.widgets[widx::labelOwnerFace].textArgs };
                args.push(competitor->firstName);

                self.widgets[widx::ownerFacePreview].image = ImageId(competitor->images[0]).withIndexOffset(1).withPrimary(Colour::black).toUInt32();
            }

            loadPreferredFace(self);

            // Set preferred company nam
            {
                // TODO: Do not share this buffer, also unsafe, we should change the localisation to use a string pointer.
                auto buffer = StringManager::getBufferString(StringIds::buffer_2040);
                const char* companyName = Config::get().preferredCompanyName.c_str();
                strcpy(buffer, companyName);
                buffer[strlen(companyName)] = '\0';

                FormatArguments args{ self.widgets[widx::labelPreferredCompanyName].textArgs };
                args.push(StringIds::buffer_2040);
            }
        }

        static void draw(Window& self, Gfx::DrawingContext& drawingCtx)
        {
            self.draw(drawingCtx);
        }

        // 0x004C1319
        static void changePreferredName(Window& self)
        {
            auto buffer = StringManager::getBufferString(StringIds::buffer_2039);
            const char* playerName = Config::get().preferredOwnerName.c_str();
            strcpy(buffer, playerName);
            buffer[strlen(playerName)] = '\0';

            TextInput::openTextInput(self, StringIds::preferred_owner_name, StringIds::enter_preferred_owner_name, StringIds::buffer_2039, widx::usePreferredOwnerName, {});
        }

        // 0x004C135F
        static void usePreferredOwnerNameMouseUp(Window& self)
        {
            auto& cfg = Config::get();
            cfg.usePreferredOwnerName ^= true;
            Config::write();

            self.invalidate();

            if (cfg.usePreferredOwnerName && cfg.preferredOwnerName.empty())
            {
                changePreferredName(self);
            }
        }

        static void changePreferredFace(Window& self)
        {
            CompanyFaceSelection::open(CompanyId::neutral, self.type);
        }

        static void usePreferredOwnerFaceMouseUp(Window& self)
        {
            auto& cfg = Config::get();
            cfg.usePreferredOwnerFace ^= true;
            Config::write();

            self.invalidate();

            if (cfg.usePreferredOwnerFace && cfg.preferredOwnerFace == kEmptyObjectHeader)
            {
                changePreferredFace(self);
            }
        }

        static void changePreferredCompany(Window& self)
        {
            auto buffer = StringManager::getBufferString(StringIds::buffer_2040);
            const char* companyName = Config::get().preferredCompanyName.c_str();
            strcpy(buffer, companyName);
            buffer[strlen(companyName)] = '\0';

            TextInput::openTextInput(self, StringIds::preferred_company_name, StringIds::enter_preferred_company_name, StringIds::buffer_2040, widx::usePreferredCompanyName, {});
        }

        static void usePreferredCompanyNameMouseUp(Window& self)
        {
            auto& cfg = Config::get();
            cfg.usePreferredCompanyName ^= true;
            Config::write();

            self.invalidate();

            if (cfg.usePreferredCompanyName && cfg.preferredCompanyName.empty())
            {
                changePreferredCompany(self);
            }
        }

        static void onMouseUp(Window& self, WidgetIndex_t wi, const WidgetId id)
        {
            if (Common::onMouseUp(self, wi, id))
            {
                return;
            }

            switch (id)
            {
                case Widx::kUsePreferredOwnerName:
                    usePreferredOwnerNameMouseUp(self);
                    break;

                case Widx::kChangeOwnerNameBtn:
                    changePreferredName(self);
                    break;

                case Widx::kUsePreferredOwnerFace:
                    usePreferredOwnerFaceMouseUp(self);
                    break;

                case Widx::kChangeOwnerFaceBtn:
                case Widx::kOwnerFacePreview:
                    changePreferredFace(self);
                    break;

                case Widx::kUsePreferredCompanyName:
                    usePreferredCompanyNameMouseUp(self);
                    break;

                case Widx::kChangeCompanyNameBtn:
                    changePreferredCompany(self);
                    break;
            }
        }

        // 0x004C1342
        static void setPreferredName(Window& self, const char* str)
        {
            auto& cfg = Config::get();
            cfg.preferredOwnerName = str;
            if (cfg.preferredOwnerName.empty())
            {
                cfg.usePreferredOwnerName = false;
            }

            Config::write();
            self.invalidate();
        }

        static void setPreferredCompanyName(Window& self, const char* str)
        {
            auto& cfg = Config::get();
            cfg.preferredCompanyName = str;
            if (cfg.preferredCompanyName.empty())
            {
                cfg.usePreferredCompanyName = false;
            }

            Config::write();
            self.invalidate();
        }

        // 0x004C1304
        static void textInput(Window& self, [[maybe_unused]] WidgetIndex_t i, const WidgetId id, const char* str)
        {
            switch (id)
            {
                case Widx::kUsePreferredOwnerName:
                    setPreferredName(self, str);
                    break;

                case Widx::kUsePreferredCompanyName:
                    setPreferredCompanyName(self, str);
                    break;
            }
        }

        // 0x004C139C
        static void onTick(Window& self)
        {
            self.frameNo += 1;
            self.callPrepareDraw();
            WindowManager::invalidateWidget(self.type, self.number, self.currentTab + 4);
        }

        static constexpr WindowEventList kEvents = {
            .onClose = Common::onClose,
            .onMouseUp = onMouseUp,
            .onTick = onTick,
            .textInput = textInput,
            .prepareDraw = prepareDraw,
            .draw = draw,
            .applyTheme = Common::applyTheme,
        };

        static const WindowEventList& getEvents()
        {
            return kEvents;
        }
    }

    namespace Misc
    {
        static constexpr Ui::Size kWindowSize = { 420, 266 };

        enum widx
        {
            groupCheats = Common::widx::tab_miscellaneous + 1,
            enableCheatsToolbarButton,
            disableAICompanies,
            disableTownExpansion,

            groupVehicleBehaviour,
            disable_vehicle_breakdowns,
            disable_vehicle_load_penalty,
            disableStationSizeLimit,
            trainsReverseAtSignals,

            groupSaveOptions,
            autosave_frequency_label,
            autosave_frequency,
            autosave_frequency_btn,
            autosave_amount_label,
            autosave_amount,
            autosave_amount_down_btn,
            autosave_amount_up_btn,
            export_plugin_objects,
        };

        namespace Widx
        {
            constexpr WidgetId kEnableCheatsToolbarButton{ "enableCheatsToolbarButton" };
            constexpr WidgetId kDisableAICompanies{ "disableAICompanies" };
            constexpr WidgetId kDisableTownExpansion{ "disableTownExpansion" };
            constexpr WidgetId kDisableVehicleBreakdowns{ "disable_vehicle_breakdowns" };
            constexpr WidgetId kDisableVehicleLoadPenalty{ "disable_vehicle_load_penalty" };
            constexpr WidgetId kDisableStationSizeLimit{ "disableStationSizeLimit" };
            constexpr WidgetId kTrainsReverseAtSignals{ "trainsReverseAtSignals" };
            constexpr WidgetId kAutosaveFrequency{ "autosave_frequency" };
            constexpr WidgetId kAutosaveFrequencyBtn{ "autosave_frequency_btn" };
            constexpr WidgetId kAutosaveAmount{ "autosave_amount" };
            constexpr WidgetId kAutosaveAmountDownBtn{ "autosave_amount_down_btn" };
            constexpr WidgetId kAutosaveAmountUpBtn{ "autosave_amount_up_btn" };
            constexpr WidgetId kExportPluginObjects{ "export_plugin_objects" };
        }

        static constexpr auto _widgets = makeWidgets(
            Common::makeCommonWidgets(kWindowSize, StringIds::options_title_miscellaneous),

            // Gameplay tweaks group
            Widgets::GroupBox({ 4, 49 }, { 412, 62 }, WindowColour::secondary, StringIds::gameplay_tweaks),
            Widgets::Checkbox(Widx::kEnableCheatsToolbarButton, { 10, 64 }, { 400, 12 }, WindowColour::secondary, StringIds::option_cheat_menu_enable, StringIds::tooltip_option_cheat_menu_enable),
            Widgets::Checkbox(Widx::kDisableAICompanies, { 10, 79 }, { 400, 12 }, WindowColour::secondary, StringIds::disableAICompanies, StringIds::disableAICompanies_tip),
            Widgets::Checkbox(Widx::kDisableTownExpansion, { 10, 94 }, { 400, 12 }, WindowColour::secondary, StringIds::disableTownExpansion, StringIds::disableTownExpansion_tip),

            // Vehicle behaviour
            Widgets::GroupBox({ 4, 115 }, { 412, 77 }, WindowColour::secondary, StringIds::vehicleTrackBehaviour),
            Widgets::Checkbox(Widx::kDisableVehicleBreakdowns, { 10, 130 }, { 400, 12 }, WindowColour::secondary, StringIds::disable_vehicle_breakdowns),
            Widgets::Checkbox(Widx::kDisableVehicleLoadPenalty, { 10, 145 }, { 400, 12 }, WindowColour::secondary, StringIds::disableVehicleLoadingPenalty, StringIds::disableVehicleLoadingPenaltyTip),
            Widgets::Checkbox(Widx::kDisableStationSizeLimit, { 10, 160 }, { 400, 12 }, WindowColour::secondary, StringIds::disableStationSizeLimitLabel, StringIds::disableStationSizeLimitTooltip),
            Widgets::Checkbox(Widx::kTrainsReverseAtSignals, { 10, 175 }, { 400, 12 }, WindowColour::secondary, StringIds::trainsReverseAtSignals),

            // Save options group
            Widgets::GroupBox({ 4, 196 }, { 412, 65 }, WindowColour::secondary, StringIds::autosave_preferences),

            Widgets::Label({ 10, 211 }, { 200, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::autosave_frequency),
            Widgets::dropdownWidgets(Widx::kAutosaveFrequency, Widx::kAutosaveFrequencyBtn, { 250, 211 }, { 156, 12 }, WindowColour::secondary, StringIds::empty),

            Widgets::Label({ 10, 226 }, { 200, 12 }, WindowColour::secondary, ContentAlign::left, StringIds::autosave_amount),
            Widgets::stepperWidgets(Widx::kAutosaveAmount, Widx::kAutosaveAmountDownBtn, Widx::kAutosaveAmountUpBtn, { 250, 226 }, { 156, 12 }, WindowColour::secondary, StringIds::empty),

            Widgets::Checkbox(Widx::kExportPluginObjects, { 10, 241 }, { 400, 12 }, WindowColour::secondary, StringIds::export_plugin_objects, StringIds::export_plugin_objects_tip)

        );

        static void enableCheatsToolbarButtonMouseUp(Window& self);
        static void disableVehicleBreakdownsMouseUp(Window& self);
        static void trainsReverseAtSignalsMouseUp(Window& self);
        static void disableAICompaniesMouseUp(Window& self);
        static void disableTownExpansionMouseUp(Window& self);
        static void exportPluginObjectsMouseUp(Window& self);

        // 0x004C11B7
        static void prepareDraw(Window& self)
        {
            assert(self.currentTab == Common::tab::miscellaneous);

            Common::prepareDraw(self);

            if (Config::get().cheatsMenuEnabled)
            {
                self.activatedWidgets |= (1ULL << widx::enableCheatsToolbarButton);
            }

            if (Config::get().breakdownsDisabled)
            {
                self.activatedWidgets |= (1ULL << widx::disable_vehicle_breakdowns);
            }

            if (Config::get().trainsReverseAtSignals)
            {
                self.activatedWidgets |= (1ULL << widx::trainsReverseAtSignals);
            }

            if (Config::get().disableVehicleLoadPenaltyCheat)
            {
                self.activatedWidgets |= (1ULL << widx::disable_vehicle_load_penalty);
            }

            if (Config::get().disableStationSizeLimit)
            {
                self.activatedWidgets |= (1ULL << widx::disableStationSizeLimit);
            }

            if (Config::get().companyAIDisabled)
            {
                self.activatedWidgets |= (1ULL << widx::disableAICompanies);
            }

            if (Config::get().townGrowthDisabled)
            {
                self.activatedWidgets |= (1ULL << widx::disableTownExpansion);
            }

            if (Config::get().exportObjectsWithSaves)
            {
                self.activatedWidgets |= (1ULL << widx::export_plugin_objects);
            }

            self.widgets[widx::export_plugin_objects].hidden = !ObjectManager::getCustomObjectsInIndexStatus();
        }

        static void drawDropdownContent(const Window& self, Gfx::DrawingContext& drawingCtx, WidgetIndex_t widgetIndex, StringId stringId, int32_t value)
        {
            auto tr = Gfx::TextRenderer(drawingCtx);

            auto& widget = self.widgets[widgetIndex];
            FormatArguments args{};
            args.push(stringId);
            args.push(value);

            auto point = Point(widget.left + 1, widget.top + 1);
            tr.drawStringLeft(point, Colour::black, StringIds::black_stringid, args);
        }

        // 0x004C1282
        static void draw(Window& self, Gfx::DrawingContext& drawingCtx)
        {
            self.draw(drawingCtx);

            // Value for autosave frequency
            auto freq = Config::get().autosaveFrequency;
            StringId stringId;
            switch (freq)
            {
                case 0:
                    stringId = StringIds::autosave_never;
                    break;
                case 1:
                    stringId = StringIds::autosave_every_month;
                    break;
                default:
                    stringId = StringIds::autosave_every_x_months;
                    break;
            }
            drawDropdownContent(self, drawingCtx, widx::autosave_frequency, stringId, freq);

            // Value for autosave amount
            auto scale = Config::get().autosaveAmount;
            drawDropdownContent(self, drawingCtx, widx::autosave_amount, StringIds::int_32, scale);
        }

        static void changeAutosaveAmount(Window& self, int32_t delta)
        {
            auto& cfg = Config::get();
            auto newValue = std::clamp(cfg.autosaveAmount + delta, 1, 24);
            if (cfg.autosaveAmount != newValue)
            {
                cfg.autosaveAmount = newValue;
                Config::write();
                self.invalidate();
            }
        }

        static void changeAutosaveFrequency(Window& self, int32_t value)
        {
            auto& cfg = Config::get();
            if (cfg.autosaveFrequency != value)
            {
                cfg.autosaveFrequency = value;
                Config::write();
                self.invalidate();
            }
        }

        static void showAutosaveFrequencyDropdown(const Window& self, WidgetIndex_t wi)
        {
            auto dropdown = self.widgets[wi];
            Dropdown::show(self.x + dropdown.left, self.y + dropdown.top, dropdown.width() - 4, dropdown.height(), self.getColour(WindowColour::secondary), 5, 0x80);

            // Add pre-defined entries
            Dropdown::add(0, StringIds::dropdown_stringid, { StringIds::autosave_never });
            Dropdown::add(1, StringIds::dropdown_stringid, { StringIds::autosave_every_month });
            Dropdown::add(2, StringIds::dropdown_stringid, { StringIds::autosave_every_x_months, static_cast<uint32_t>(3) });
            Dropdown::add(3, StringIds::dropdown_stringid, { StringIds::autosave_every_x_months, static_cast<uint32_t>(6) });
            Dropdown::add(4, StringIds::dropdown_stringid, { StringIds::autosave_every_x_months, static_cast<uint32_t>(12) });

            // Set current selection
            auto freq = Config::get().autosaveFrequency;
            std::optional<size_t> selected;
            switch (freq)
            {
                case 0:
                    selected = 0;
                    break;
                case 1:
                    selected = 1;
                    break;
                case 3:
                    selected = 2;
                    break;
                case 6:
                    selected = 3;
                    break;
                case 12:
                    selected = 4;
                    break;
            }
            if (selected)
            {
                Dropdown::setItemSelected(*selected);
            }
        }

        static void handleAutosaveFrequencyDropdown(Window& self, int32_t index)
        {
            switch (index)
            {
                case 0:
                    changeAutosaveFrequency(self, 0);
                    break;
                case 1:
                    changeAutosaveFrequency(self, 1);
                    break;
                case 2:
                    changeAutosaveFrequency(self, 3);
                    break;
                case 3:
                    changeAutosaveFrequency(self, 6);
                    break;
                case 4:
                    changeAutosaveFrequency(self, 12);
                    break;
            }
        }

        // 0x004C12D2
        static void onMouseUp(Window& self, WidgetIndex_t wi, [[maybe_unused]] const WidgetId id)
        {
            if (Common::onMouseUp(self, wi, id))
            {
                return;
            }

            switch (id)
            {
                case Widx::kEnableCheatsToolbarButton:
                    enableCheatsToolbarButtonMouseUp(self);
                    break;

                case Widx::kDisableVehicleBreakdowns:
                    disableVehicleBreakdownsMouseUp(self);
                    break;

                case Widx::kTrainsReverseAtSignals:
                    trainsReverseAtSignalsMouseUp(self);
                    break;

                case Widx::kDisableVehicleLoadPenalty:
                    Config::get().disableVehicleLoadPenaltyCheat = !Config::get().disableVehicleLoadPenaltyCheat;
                    WindowManager::invalidateWidget(self.type, self.number, widx::disable_vehicle_load_penalty);
                    break;

                case Widx::kDisableStationSizeLimit:
                    Config::get().disableStationSizeLimit ^= true;
                    WindowManager::invalidateWidget(self.type, self.number, widx::disableStationSizeLimit);
                    break;

                case Widx::kDisableAICompanies:
                    disableAICompaniesMouseUp(self);
                    break;

                case Widx::kDisableTownExpansion:
                    disableTownExpansionMouseUp(self);
                    break;

                case Widx::kExportPluginObjects:
                    exportPluginObjectsMouseUp(self);
                    break;
            }
        }

        static void onMouseDown(Window& self, [[maybe_unused]] WidgetIndex_t wi, const WidgetId id)
        {
            switch (id)
            {
                case Widx::kAutosaveFrequencyBtn:
                    showAutosaveFrequencyDropdown(self, widx::autosave_frequency);
                    break;
                case Widx::kAutosaveAmountDownBtn:
                    changeAutosaveAmount(self, -1);
                    break;
                case Widx::kAutosaveAmountUpBtn:
                    changeAutosaveAmount(self, 1);
                    break;
            }
        }

        static void onDropdown(Window& self, [[maybe_unused]] WidgetIndex_t wi, const WidgetId id, int16_t item_index)
        {
            switch (id)
            {
                case Widx::kAutosaveFrequencyBtn:
                    handleAutosaveFrequencyDropdown(self, item_index);
                    break;
            }
        }

        static void enableCheatsToolbarButtonMouseUp(Window& self)
        {
            auto& cfg = OpenLoco::Config::get();
            cfg.cheatsMenuEnabled = !cfg.cheatsMenuEnabled;
            Config::write();
            self.invalidate();
            WindowManager::invalidate(WindowType::topToolbar);
        }

        static void disableVehicleBreakdownsMouseUp(Window& self)
        {
            auto& cfg = OpenLoco::Config::get();
            cfg.breakdownsDisabled = !cfg.breakdownsDisabled;
            Config::write();
            self.invalidate();
        }

        static void trainsReverseAtSignalsMouseUp(Window& self)
        {
            auto& cfg = OpenLoco::Config::get();
            cfg.trainsReverseAtSignals = !cfg.trainsReverseAtSignals;
            Config::write();
            self.invalidate();
        }

        static void disableAICompaniesMouseUp(Window& self)
        {
            auto& cfg = OpenLoco::Config::get();
            cfg.companyAIDisabled = !cfg.companyAIDisabled;
            Config::write();
            self.invalidate();
        }

        static void disableTownExpansionMouseUp(Window& self)
        {
            auto& cfg = OpenLoco::Config::get();
            cfg.townGrowthDisabled = !cfg.townGrowthDisabled;
            Config::write();
            self.invalidate();
        }

        static void exportPluginObjectsMouseUp(Window& self)
        {
            auto& cfg = Config::get();
            cfg.exportObjectsWithSaves ^= true;
            Config::write();

            self.invalidate();
        }

        // 0x004C139C
        static void onTick(Window& self)
        {
            self.frameNo += 1;
            self.callPrepareDraw();
            WindowManager::invalidateWidget(self.type, self.number, self.currentTab + 4);
        }

        static constexpr WindowEventList kEvents = {
            .onClose = Common::onClose,
            .onMouseUp = onMouseUp,
            .onMouseDown = onMouseDown,
            .onDropdown = onDropdown,
            .onTick = onTick,
            .prepareDraw = prepareDraw,
            .draw = draw,
            .applyTheme = Common::applyTheme,
        };

        static const WindowEventList& getEvents()
        {
            return kEvents;
        }
    }

    static void prepareObjectSelectionList()
    {
        _objectListSelection.resize(ObjectManager::getNumInstalledObjects());
        ObjectManager::markOnlyLoadedObjects(_objectListSelection);
    }

    static void disableTabsByCurrentScene(Window& self)
    {
        self.disabledWidgets &= ~(1ULL << Common::widx::tab_regional);

        if (SceneManager::isEditorMode() && Scenario::getOptions().editorStep == EditorController::Step::objectSelection)
        {
            self.disabledWidgets |= 1ULL << Common::widx::tab_regional;
        }

        Widget::leftAlignTabs(self, Common::widx::tab_display, Common::widx::tab_miscellaneous);
    }

    // 0x004C1519 & 0x00474911
    static void setPreferredCurrencyNameBuffer()
    {
        const auto res = ObjectManager::findObjectInIndex(Config::get().preferredCurrency);
        if (res.has_value())
        {
            auto buffer = StringManager::getBufferString(StringIds::preferred_currency_buffer);
            strcpy(buffer, res->_name.c_str());
        }
    }

    // 0x004BF7B9
    Window* open()
    {
        Window* window = WindowManager::bringToFront(WindowType::options);
        if (window != nullptr)
        {
            return window;
        }

        // 0x004BF833 (create_options_window)
        window = WindowManager::createWindowCentred(
            WindowType::options,
            Display::kWindowSize,
            WindowFlags::none,
            Display::getEvents());

        window->setWidgets(Display::_widgets);
        window->number = 0;
        window->currentTab = 0;
        window->frameNo = 0;
        window->rowHover = -1;
        window->object = nullptr;

        prepareObjectSelectionList();
        populateAvailableCurrencies();
        setPreferredCurrencyNameBuffer();

        window->holdableWidgets = 0;
        window->eventHandlers = &Display::getEvents();
        window->activatedWidgets = 0;

        window->callOnResize();
        window->callPrepareDraw();
        window->initScrollWidgets();

        return window;
    }

    // 0x004BF823
    Window* openAudioSettings()
    {
        auto* window = open();

        window->callOnMouseUp(Common::widx::tab_audio, window->widgets[Common::widx::tab_audio].id);

        return window;
    }

    struct TabInformation
    {
        std::span<const Widget> widgets;
        const WindowEventList& events;
        Ui::Size kWindowSize;
    };

    // clang-format off
    static TabInformation kTabInformationByTabOffset[] = {
        { Display::_widgets,   Display::getEvents(),   Display::kWindowSize  },
        { Rendering::_widgets, Rendering::getEvents(), Rendering::kWindowSize  },
        { AudioTab::_widgets,  AudioTab::getEvents(),  AudioTab::kWindowSize },
        { Regional::_widgets,  Regional::getEvents(),  Regional::kWindowSize },
        { Controls::_widgets,  Controls::getEvents(),  Controls::kWindowSize },
        { Company::_widgets,   Company::getEvents(),   Company::kWindowSize  },
        { Misc::_widgets,      Misc::getEvents(),      Misc::kWindowSize     },
    };
    // clang-format on

    // 0x004BFC11
    static void tabOnMouseUp(Window& self, WidgetIndex_t wi)
    {
        ToolManager::toolCancel(self.type, self.number);

        TextInput::sub_4CE6C9(self.type, self.number);
        self.currentTab = wi - Common::widx::tab_display;
        self.frameNo = 0;
        self.flags &= ~(WindowFlags::maximised);
        self.disabledWidgets = 0;
        self.holdableWidgets = 0;
        self.activatedWidgets = 0;
        self.rowHover = -1;
        self.viewportRemove(0);

        auto& tabInfo = kTabInformationByTabOffset[self.currentTab];
        self.eventHandlers = &tabInfo.events;
        self.setWidgets(tabInfo.widgets);
        self.invalidate();
        self.setSizeFixed(tabInfo.kWindowSize);

        if ((Common::tab)self.currentTab == Common::tab::audio)
        {
            self.holdableWidgets = (1ULL << AudioTab::widx::volume_master) | (1ULL << AudioTab::widx::volume_music) | (1ULL << AudioTab::widx::volume_effects) | (1ULL << AudioTab::widx::volume_vehicles) | (1ULL << AudioTab::widx::volume_ui) | (1ULL << AudioTab::widx::volume_ambient);
        }
        else if ((Common::tab)self.currentTab == Common::tab::rendering)
        {
            self.holdableWidgets = (1ULL << Rendering::widx::font_size);
        }

        self.callOnResize();
        self.callPrepareDraw();
        self.initScrollWidgets();
        self.invalidate();
    }
}
