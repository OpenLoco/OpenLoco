#pragma once

#include "Window.h"
#include <OpenLoco/Engine/World.hpp>
#include <OpenLoco/Localisation/FormatArguments.hpp>
#include <OpenLoco/Localisation/StringManager.h>
#include <OpenLoco/Map/Track/TrackModSection.h>
#include <cstddef>
#include <functional>
#include <string_view>

namespace OpenLoco
{
    enum class LoadOrQuitMode : uint16_t;
    enum class ObjectType : uint8_t;
}
namespace OpenLoco::Gfx
{
    struct RenderTarget;
}
namespace OpenLoco::Input
{
    enum class Shortcut : uint32_t;
}
namespace OpenLoco::Ui
{
    struct Viewport;
    struct Window;
}
namespace OpenLoco::World
{
    struct TrackElement;
    struct RoadElement;
    struct TreeElement;
}

namespace OpenLoco::Ui::WindowManager
{
    enum class ViewportVisibility
    {
        reset,
        undergroundView,
        heightMarksOnTrack,
        overgroundView,
    };

    void init();

    void setWindowColours(WindowColour slot, AdvancedColour colour);
    AdvancedColour getWindowColour(WindowColour slot);

    WindowType getCurrentModalType();
    void setCurrentModalType(WindowType type);

    void resetThousandthTickCounter();

    Window* get(size_t index);
    size_t indexOf(const Window& pWindow);
    size_t count();

    void updateViewports();
    void tick();
    Window* getMainWindow();
    Viewport* getMainViewport();
    Window* find(WindowType type);
    Window* find(WindowType type, WindowNumber_t number);
    Window* findWindowForViewport(const Viewport* viewport);
    Window* findAt(int32_t x, int32_t y);
    Window* findAt(Ui::Point point);
    Window* findAtAlt(int32_t x, int32_t y);
    Window* bringToFront(Window& window);
    Window* bringToFront(WindowType type, WindowNumber_t id = 0);
    void invalidate(WindowType type);
    void invalidate(WindowType type, WindowNumber_t number);
    void invalidateWidget(WindowType type, WindowNumber_t number, WidgetIndex_t widgetIndex);
    void invalidateAllWindowsAfterInput();
    void close(WindowType type);
    void close(WindowType type, WindowNumber_t id);
    void close(Window* window);
    Window* createWindow(WindowType type, Ui::Size size, WindowFlags flags, const WindowEventList& events);
    Window* createWindow(WindowType type, Ui::Point origin, Ui::Size size, WindowFlags flags, const WindowEventList& events);
    Window* createWindowCentred(WindowType type, Ui::Size size, WindowFlags flags, const WindowEventList& events);
    Window* createWindow(WindowType type, Ui::Size size, WindowFlags flags, const WindowEventList& events);
    void dispatchTickAll();
    void dispatchUpdateAll();
    void callHandleInputBeginEventOnAllWindows();
    void callHandleInputEndEventOnAllWindows();
    void callViewportRotateEventOnAllWindows();
    bool callKeyUpEventBackToFront(uint32_t charCode, uint32_t keyCode);
    void relocateWindows();
    void moveOtherWindowsDown(const Window& self);
    void invalidateOrderPageByVehicleNumber(WindowNumber_t number);
    void closeConstructionWindows();
    void closeTopmost();
    void wheelInput(int wheel);
    bool isInFront(Ui::Window* w);
    bool isInFrontAlt(Ui::Window* w);
    Ui::Window* findWindowShowing(const viewport_pos& position);
    void closeAllFloatingWindows();
    int32_t getCurrentRotation();
    void setCurrentRotation(int32_t value);
    // A quarter turn per step of direction, clockwise positive
    void rotateMainView(int32_t direction);
    // The player's rotation: a renderer plugin may animate it first
    void rotateMainViewAnimated(int32_t direction);

    void viewportShiftPixels(Ui::Window* window, Ui::Viewport* viewport, int32_t dX, int32_t dY);
    void viewportSetVisibility(ViewportVisibility flags);

    // 0x0052622E
    uint16_t getVehiclePreviewRotationFrame();
    void setVehiclePreviewRotationFrame(uint16_t);

    uint8_t getVehiclePreviewRotationFrameYaw();
    uint8_t getVehiclePreviewRotationFrameRoll();

    void render(Gfx::DrawingContext& ctx, const Rect& rect);
}

namespace OpenLoco::Vehicles
{
    struct VehicleBase;
    struct VehicleBogie;
    struct Car;
}

namespace OpenLoco::Ui::Windows
{
    namespace About
    {
        void open();
    }

    namespace AboutMusic
    {
        void open();
    }

    namespace BuildVehicle
    {
        Window* openByVehicleId(EntityId vehicleId);
        Window* openByType(VehicleType vehicleType);
        Window* openByVehicleObjectId(uint16_t vehicleObjectId);
        void sub_4B92A5(Ui::Window& window);
    }

    namespace Cheats
    {
        Window* open();
    }

    namespace CompanyFaceSelection
    {
        void open(const CompanyId id, const WindowType callingWindowType);
    }

    namespace CompanyInfoPanel
    {
        Window* open();
    }

    namespace CompanyList
    {
        void openPerformanceIndexes();
        Window* open();
        void removeCompany(CompanyId id);
    }

    namespace CompanyWindow
    {
        Window* open(CompanyId companyId);
        Window* openAndSetName();
        Window* openChallenge(CompanyId companyId);
        Window* openFinances(CompanyId companyId);
        bool rotate(Window& self);
    }

    namespace Construction
    {
        Window* openWithFlags(uint32_t flags);
        Window* openAtTrack(const Window& main, World::TrackElement* track, const World::Pos2 pos);
        Window* openAtRoad(const Window& main, World::RoadElement* track, const World::Pos2 pos);
        void updateAvailableRoadAndRailOptions();
        void updateAvailableAirportAndDockOptions();
        void sub_4A6FAC();
        bool isStationTabOpen();
        bool isOverheadTabOpen();
        bool isSignalTabOpen();
        bool rotate(Window& self);
        void removeConstructionGhosts();
        void resetGhostVisibilityFlags();
        uint16_t getLastSelectedMods();
        uint8_t getCurrentTrackType();
        World::Track::ModSection getLastSelectedTrackModSection();
    }

    namespace DragVehiclePart
    {
        void open(Vehicles::Car& car);
        Vehicles::VehicleBogie* getDragCarComponent();
    }

    namespace EditKeyboardShortcut
    {
        Window* open(Input::Shortcut shortcutId);
    }

    namespace EditorStepController
    {
        enum class StepDirection : uint8_t
        {
            previous,
            next,
        };

        void open(StepDirection direction);
    }

    namespace EditorStatusLine
    {
        void open();
    }

    namespace Error
    {
        void open(StringId title, StringId message = StringIds::null);
        void openQuiet(StringId title, StringId message = StringIds::null);
        void openWithCompetitor(StringId title, StringId message, CompanyId competitorId);
    }

    namespace Industry
    {
        Window* open(IndustryId id);
    }

    namespace IndustryList
    {
        Window* open();
        void refreshList();
        void reset();
        void removeIndustry(const IndustryId id);
    }

    namespace KeyboardShortcuts
    {
        Window& open();
    }

    namespace LandscapeGeneration
    {
        Window& open();
    }

    namespace Main
    {
        void open();
        void showGridlines();
        void hideGridlines();
        void showDirectionArrows();
        void hideDirectionArrows();

        void viewportFocusOnEntity(Window& main, EntityId targetEntity);
        bool viewportIsFocusedOnEntity(const Window& main, EntityId targetEntity);
        bool viewportIsFocusedOnAnyEntity(const Window& main);
        void viewportUnfocusFromEntity(Window& main);
    }

    namespace MapToolTip
    {
        void open();
        void setOwner(CompanyId company);
        uint16_t getTooltipTimeout();
        void reset();
    }

    namespace MapWindow
    {
        void open();
        void centerOnViewPoint();
    }

    namespace MessageWindow
    {
        void open();
    }

    namespace MusicJukebox
    {
        Window& open();
    }

    namespace MusicSelection
    {
        Window& open();
    }

    namespace NetworkStatus
    {
        using CloseCallback = std::function<void()>;

        Window& open(std::string_view text, CloseCallback cbClose);
        void setText(std::string_view text);
        void setText(std::string_view text, CloseCallback cbClose);
        void close();
    }

    namespace NewsWindow
    {
        void open(MessageId messageIndex);
        void openLastMessage();
        void close(Ui::Window* window);
    }

    namespace ObjectLoadError
    {
        Window* open(const std::vector<ObjectHeader>& list);
    }

    namespace ObjectSelectionWindow
    {
        Window* open();
        Window& openInTab(ObjectType objectType);
        bool tryCloseWindow();
    }

    namespace Options
    {
        Window* open();
        Window* openAudioSettings();
    }

    namespace ProgressBar
    {
        Window* open(std::string_view captionString);
        void setProgress(uint8_t value);
        void close();
    }

    namespace PromptBrowse
    {
        enum browse_type : uint8_t
        {
            load = 1,
            save = 2
        };
        std::optional<std::string> open(browse_type type, std::string_view path, const char* filter, StringId titleId);
    }

    namespace PromptOkCancel
    {
        bool open(StringId captionId, StringId descriptionId, FormatArguments& descriptionArgs, StringId okButtonStringId);
    }

    namespace PromptSaveWindow
    {
        Window* open(LoadOrQuitMode savePromptType);
    }

    namespace ScenarioOptions
    {
        Window* open();
    }

    namespace ScenarioSelect
    {
        Window* open();
    }

    namespace Station
    {
        Window* open(StationId id);
        void reset();
        void showStationCatchment(StationId id);
        void sub_491BC6();

        namespace VehiclesStopping
        {
            void removeTrainFromList(Window& self, EntityId head);
        }
    }

    namespace StationList
    {
        Window* open(CompanyId companyId);
        Window* open(CompanyId companyId, uint8_t type);
        void removeStationFromList(const StationId stationId);
    }

    namespace Terraform
    {
        Window* open();
        void openClearArea();
        void openAdjustLand();
        void openAdjustWater();
        void openPlantTrees();
        void openBuildWalls();
        bool rotate(Window&);
        void setAdjustLandToolSize(uint8_t size);
        void setAdjustWaterToolSize(uint8_t size);
        void setClearAreaToolSize(uint8_t size);
        void setLastPlacedTree(World::TreeElement* elTree);
        void resetDefaultObjectIds();
    }

    namespace TextInput
    {
        void openTextInput(Window& w, StringId title, StringId message, StringId value, int callingWidget, FormatArgumentsView valueArgs, uint32_t inputSize = StringManager::kUserStringSize - 1);
        void sub_4CE6C9(WindowType type, WindowNumber_t number);
        void cancel();
        void sub_4CE6FF();
    }

    namespace TileInspector
    {
        Window* open();
    }

    namespace TimePanel
    {
        Window* open();
        void beginSendChatMessage(Window& self);
    }

    namespace TitleExit
    {
        Window* open();
    }

    namespace TitleLogo
    {
        Window* open();
    }

    namespace TitleMenu
    {
        Window* open();
        void beginSendChatMessage(Window& self);
    }

    namespace TitleOptions
    {
        Window* open();
    }

    namespace TitleVersion
    {
        Window* open();
    }

    namespace ToolbarTop
    {
        void open();
    }

    namespace ToolTip
    {
        void open(Ui::Window* window, int32_t widgetIndex, int32_t x, int32_t y);
        void update(Ui::Window* window, int32_t widgetIndex, StringId stringId, int32_t x, int32_t y);
        void closeAndReset();
    }

    namespace Town
    {
        Window* open(uint16_t townId);
    }

    namespace TownList
    {
        Window* open();
        void refreshList();
        void removeTown(TownId);
        void reset();
        bool rotate(Window& self);
    }

    namespace Tutorial
    {
        Window* open();
    }

    namespace Vehicle
    {
        namespace Main
        {
            Window* open(const Vehicles::VehicleBase* vehicle);
        }
        namespace Details
        {
            Window* open(const Vehicles::VehicleBase* vehicle);
            void scrollDrag(const Ui::Point& pos);
            void scrollDragEnd(const Ui::Point& pos);
        }
        bool rotate();
        bool cancelVehicleTools();
    }

    namespace VehicleList
    {
        Window* open(CompanyId companyId, VehicleType type);
        void removeTrainFromList(Window& self, EntityId head);
    }

    namespace Debug
    {
        Window* open();
    }
}
