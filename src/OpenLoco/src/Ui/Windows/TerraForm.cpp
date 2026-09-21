#include "Audio/Audio.h"
#include "Economy/Economy.h"
#include "GameCommands/GameCommands.h"
#include "GameCommands/Terraform/ChangeLandMaterial.h"
#include "GameCommands/Terraform/ClearLand.h"
#include "GameCommands/Terraform/CreateTree.h"
#include "GameCommands/Terraform/CreateWall.h"
#include "GameCommands/Terraform/LowerLand.h"
#include "GameCommands/Terraform/LowerRaiseLandMountain.h"
#include "GameCommands/Terraform/LowerWater.h"
#include "GameCommands/Terraform/RaiseLand.h"
#include "GameCommands/Terraform/RaiseWater.h"
#include "GameCommands/Terraform/RemoveTree.h"
#include "GameCommands/Terraform/RemoveWall.h"
#include "GameState.h"
#include "Graphics/Colour.h"
#include "Graphics/ImageIds.h"
#include "Graphics/RenderTarget.h"
#include "Graphics/TextRenderer.h"
#include "Input.h"
#include "Localisation/FormatArguments.hpp"
#include "Localisation/StringIds.h"
#include "Map/MapSelection.h"
#include "Map/Tile.h"
#include "Map/TileManager.h"
#include "Map/Tree.h"
#include "Map/TreeElement.h"
#include "Map/WallElement.h"
#include "Objects/InterfaceSkinObject.h"
#include "Objects/LandObject.h"
#include "Objects/ObjectManager.h"
#include "Objects/TreeObject.h"
#include "Objects/WallObject.h"
#include "Objects/WaterObject.h"
#include "Scenario/Scenario.h"
#include "SceneManager.h"
#include "Ui/Dropdown.h"
#include "Ui/ScrollView.h"
#include "Ui/ToolManager.h"
#include "Ui/ViewportInteraction.h"
#include "Ui/Widget.h"
#include "Ui/Widgets/CaptionWidget.h"
#include "Ui/Widgets/CheckboxWidget.h"
#include "Ui/Widgets/ColourButtonWidget.h"
#include "Ui/Widgets/FrameWidget.h"
#include "Ui/Widgets/ImageButtonAltWidget.h"
#include "Ui/Widgets/ImageButtonWidget.h"
#include "Ui/Widgets/PanelWidget.h"
#include "Ui/Widgets/ScrollViewWidget.h"
#include "Ui/Widgets/TabWidget.h"
#include "Ui/Widgets/Wt3Widget.h"
#include "Ui/WindowManager.h"
#include "World/CompanyManager.h"
#include <OpenLoco/Core/Numerics.hpp>
#include <OpenLoco/Engine/World.hpp>
#include <OpenLoco/Math/Trigonometry.hpp>

using namespace OpenLoco::World;
using namespace OpenLoco::GameCommands;

namespace OpenLoco::Ui::Windows::Terraform
{
    namespace Common
    {
        enum widx
        {
            frame = 0,
            caption = 1,
            close_button = 2,
            panel = 3,
            tab_clear_area,
            tab_adjust_land,
            tab_adjust_water,
            tab_plant_trees,
            tab_build_walls,
        };

        namespace Widx
        {
            constexpr WidgetId kFrame{ "frame" };
            constexpr WidgetId kCaption{ "caption" };
            constexpr WidgetId kCloseButton{ "close_button" };
            constexpr WidgetId kPanel{ "panel" };
            constexpr WidgetId kTabClearArea{ "tab_clear_area" };
            constexpr WidgetId kTabAdjustLand{ "tab_adjust_land" };
            constexpr WidgetId kTabAdjustWater{ "tab_adjust_water" };
            constexpr WidgetId kTabPlantTrees{ "tab_plant_trees" };
            constexpr WidgetId kTabBuildWalls{ "tab_build_walls" };
        }

        static constexpr auto makeCommonWidgets(int32_t frameWidth, int32_t frameHeight, StringId windowCaptionId)
        {
            return makeWidgets(
                Widgets::Frame(Widx::kFrame, { 0, 0 }, { frameWidth, frameHeight }, WindowColour::primary),
                Widgets::Caption(Widx::kCaption, { 1, 1 }, { frameWidth - 2, 13 }, Widgets::Caption::Style::colourText, WindowColour::primary, windowCaptionId),
                Widgets::ImageButton(Widx::kCloseButton, { frameWidth - 15, 2 }, { 13, 13 }, WindowColour::primary, ImageIds::close_button, StringIds::tooltip_close_window),
                Widgets::Panel(Widx::kPanel, { 0, 41 }, { 130, 74 }, WindowColour::secondary),
                Widgets::Tab(Widx::kTabClearArea, { 3, 15 }, { 31, 27 }, WindowColour::secondary, ImageIds::tab, StringIds::tooltip_clear_land),
                Widgets::Tab(Widx::kTabAdjustLand, { 3, 15 }, { 31, 27 }, WindowColour::secondary, ImageIds::tab, StringIds::tooltip_adjust_land),
                Widgets::Tab(Widx::kTabAdjustWater, { 3, 15 }, { 31, 27 }, WindowColour::secondary, ImageIds::tab, StringIds::tooltip_adjust_water),
                Widgets::Tab(Widx::kTabPlantTrees, { 3, 15 }, { 31, 27 }, WindowColour::secondary, ImageIds::tab, StringIds::tooltip_plant_trees),
                Widgets::Tab(Widx::kTabBuildWalls, { 3, 15 }, { 31, 27 }, WindowColour::secondary, ImageIds::tab, StringIds::tooltip_build_walls));
        }

        static void applyTheme(Window& self)
        {
            auto* skin = ObjectManager::get<InterfaceSkinObject>();
            self.setColour(WindowColour::secondary, skin->windowTerraFormColour);
        }

        static void switchTab(Window& self, WidgetIndex_t widgetIndex);
        static void drawTabs(Window& self, Gfx::DrawingContext& drawingCtx);
        static void prepareDraw(Window& self);
        static void onTick(Window& self);
        static void onMouseUp(Window& self, WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id);
        static void sub_4A69DD();

        enum class GhostPlacedFlags : uint8_t
        {
            none = 0U,
            tree = 1 << 0,
            wall = 1 << 1,
        };
        OPENLOCO_ENABLE_ENUM_OPERATORS(GhostPlacedFlags);
    }

    static int16_t _adjustToolSize;             // 0x0050A000
    static uint8_t _adjustLandToolSize;         // 0x009C870E
    static uint8_t _clearAreaToolSize;          // 0x009C870F
    static uint8_t _adjustWaterToolSize;        // 0x009C8710
    static uint8_t _lastSelectedLand;           // 0x00F003D2
    static uint32_t _raiseLandCost;             // 0x00F2530C
    static uint32_t _lowerLandCost;             // 0x00F25310
    static World::TreeElement* _lastPlacedTree; // 0x01136470
    static uint32_t _lastTreeCost;              // 0x01136484
    static World::Pos2 _terraformGhostPos;      // 0x01136488
    static uint16_t _lastTreeColourFlag;        // 0x01136490
    static bool _terraformGhostTreeBuildImmediate;
    static uint8_t _treeRotation;                               // 0x01136496
    static Colour _treeColour;                                  // 0x01136497
    static uint8_t _terraformGhostBaseZ;                        // 0x01136499
    static Common::GhostPlacedFlags _terraformGhostPlacedFlags; // 0x0113649A
    static uint8_t _terraformGhostType;                         // 0x0113649C
    static uint8_t _terraformGhostQuadrant;                     // (trees)
    static uint8_t _terraformGhostRotation;                     // (walls and trees)
    static uint8_t _treeClusterType;                            // 0x0113649E
    static uint32_t _lowerWaterCost;                            // 0x01136528
    static uint32_t _raiseWaterCost;                            // 0x0113652C

    namespace PlantTrees
    {
        static constexpr Ui::Size kWindowSize = { 634, 162 };

        static constexpr uint8_t kRowHeight = 102;
        static constexpr uint8_t kColumnWidth = 66;
        static constexpr uint8_t kColsPerRow = 9;

        enum widx
        {
            scrollview = 9,
            rotate_object,
            object_colour,
            plant_cluster_selected,
            plant_cluster_random,
        };

        namespace Widx
        {
            constexpr WidgetId kScrollview{ "scrollview" };
            constexpr WidgetId kRotateObject{ "rotate_object" };
            constexpr WidgetId kObjectColour{ "object_colour" };
            constexpr WidgetId kPlantClusterSelected{ "plant_cluster_selected" };
            constexpr WidgetId kPlantClusterRandom{ "plant_cluster_random" };
        }

        const uint64_t holdableWidgets = 0;

        static constexpr auto widgets = makeWidgets(
            Common::makeCommonWidgets(634, 162, StringIds::title_plant_trees),
            Widgets::ScrollView(Widx::kScrollview, { 3, 45 }, { 605, kRowHeight }, WindowColour::secondary, Scrollbars::vertical),
            Widgets::ImageButton(Widx::kRotateObject, { 609, 46 }, { 24, 24 }, WindowColour::secondary, ImageIds::rotate_object, StringIds::rotate_object_90),
            Widgets::ColourButton(Widx::kObjectColour, { 609, 70 }, { 24, 24 }, WindowColour::secondary, Widget::kContentNull, StringIds::tooltip_object_colour),
            Widgets::ImageButton(Widx::kPlantClusterSelected, { 609, 94 }, { 24, 24 }, WindowColour::secondary, ImageIds::plant_cluster_selected_tree, StringIds::plant_cluster_selected_tree),
            Widgets::ImageButton(Widx::kPlantClusterRandom, { 609, 118 }, { 24, 24 }, WindowColour::secondary, ImageIds::plant_cluster_random_tree, StringIds::plant_cluster_random_tree)

        );

        enum treeCluster
        {
            none = 0,
            selected,
            random,
        };

        // 0x004BB6B2
        static void updateTreeColours(Window& self)
        {
            if (self.rowHover != -1)
            {
                auto treeObj = ObjectManager::get<TreeObject>(self.rowHover);
                if (treeObj->colours != 0)
                {
                    auto bit = Numerics::bitScanReverse(treeObj->colours);
                    auto colour = bit == -1 ? Colour::black : static_cast<Colour>(bit);
                    _treeColour = colour;
                }
            }
        }

        // 0x004BC4B7
        static void updateActiveThumb(Window& self)
        {
            int32_t scrollWidth = 0, scrollHeight = 0;
            self.callGetScrollSize(0, scrollWidth, scrollHeight);
            self.scrollAreas[0].contentHeight = scrollHeight;

            auto activeCell = 0;
            for (; activeCell <= self.rowCount; activeCell++)
            {
                if (self.rowInfo[activeCell] == self.rowHover)
                {
                    break;
                }
            }

            if (activeCell >= self.rowCount)
            {
                activeCell = 0;
            }

            auto focusRow = activeCell / kColsPerRow;
            auto offsetY = focusRow * kRowHeight;

            self.scrollAreas[0].contentOffsetY = offsetY;
            Ui::ScrollView::updateThumbs(self, widx::scrollview);
        }

        // 0x004BB63F
        static void refreshTreeList(Window& self)
        {
            auto treeCount = 0;
            for (uint16_t i = 0; i < ObjectManager::getMaxObjects(ObjectType::tree); i++)
            {
                auto treeObj = ObjectManager::get<TreeObject>(i);
                if (treeObj == nullptr)
                {
                    continue;
                }
                self.rowInfo[treeCount] = i;
                treeCount++;
            }

            self.rowCount = treeCount;
            auto rowHover = -1;

            if (getGameState().defaultTreeObjectId != 0xFF)
            {
                for (auto i = 0; i < self.rowCount; i++)
                {
                    if (getGameState().defaultTreeObjectId == self.rowInfo[i])
                    {
                        rowHover = getGameState().defaultTreeObjectId;
                        break;
                    }
                }
            }

            if (rowHover == -1 && self.rowCount != 0)
            {
                rowHover = self.rowInfo[0];
            }

            self.rowHover = rowHover;

            updateActiveThumb(self);
            updateTreeColours(self);
        }

        static void removeTreeGhost();

        // 0x004BBB0A
        static void onClose([[maybe_unused]] Window& self)
        {
            removeTreeGhost();
            Ui::Windows::Main::hideGridlines();
        }

        // 0x004BBC7D
        static void tabReset(Window& self)
        {
            ToolManager::toolSet(self, Common::widx::panel, CursorId::plantTree);
            Input::setFlag(Input::Flags::flag6);
            _terraformGhostPlacedFlags = Common::GhostPlacedFlags::none;
            _lastTreeCost = GameCommands::kFailure;
            self.rowCount = 0;
            self.rowHover = -1;
            refreshTreeList(self);
            updateTreeColours(self);
        }

        // 0x004BBAB5
        static void onMouseUp(Window& self, WidgetIndex_t widgetIndex, const WidgetId id)
        {
            switch (id)
            {
                case Common::Widx::kCloseButton:
                    WindowManager::close(&self);
                    break;

                case Common::Widx::kTabAdjustLand:
                case Common::Widx::kTabAdjustWater:
                case Common::Widx::kTabBuildWalls:
                case Common::Widx::kTabClearArea:
                case Common::Widx::kTabPlantTrees:
                    Common::switchTab(self, widgetIndex);
                    break;

                case Widx::kRotateObject:
                {
                    _treeRotation++;
                    _treeRotation &= 3;
                    self.invalidate();
                    break;
                }

                case Widx::kPlantClusterSelected:
                {
                    if (_treeClusterType == treeCluster::selected)
                    {
                        _treeClusterType = treeCluster::none;
                    }
                    else
                    {
                        _treeClusterType = treeCluster::selected;
                    }
                    self.invalidate();
                    break;
                }

                case Widx::kPlantClusterRandom:
                {
                    if (_treeClusterType == treeCluster::random)
                    {
                        _treeClusterType = treeCluster::none;
                    }
                    else
                    {
                        _treeClusterType = treeCluster::random;
                    }
                    self.invalidate();
                }
            }
        }

        // 0x004BBFBD
        static void onResize(Window& self)
        {
            updateActiveThumb(self);
        }

        // 0x004BBAEA
        static void onMouseDown(Window& self, WidgetIndex_t widgetIndex, const WidgetId id)
        {
            if (id == Widx::kObjectColour && self.rowHover != -1)
            {
                auto obj = ObjectManager::get<TreeObject>(self.rowHover);
                Dropdown::showColour(&self, &self.widgets[widgetIndex], obj->colours, _treeColour, self.getColour(WindowColour::secondary));
            }
        }

        // 0x004BBAF5
        static void onDropdown(Window& self, [[maybe_unused]] WidgetIndex_t widgetIndex, const WidgetId id, int16_t itemIndex)
        {
            if (id != Widx::kObjectColour)
            {
                return;
            }
            if (itemIndex == -1)
            {
                return;
            }

            _treeColour = static_cast<Colour>(Dropdown::getHighlightedItem());
            self.invalidate();
        }

        // 0x004BBDA5
        static void onTick(Window& self)
        {
            if (!Input::hasFlag(Input::Flags::toolActive))
            {
                WindowManager::close(&self);
                return;
            }

            if (ToolManager::getToolWindowType() != WindowType::terraform)
            {
                WindowManager::close(&self);
                return;
            }

            if (!Input::hasFlag(Input::Flags::rightMousePressed))
            {
                auto cursor = Input::getMouseLocation();
                Window* activeWindow = WindowManager::findAt(cursor.x, cursor.y);
                if (activeWindow == &self)
                {
                    auto xPos = cursor.x - self.x;
                    auto yPos = cursor.y - self.y;
                    if ((yPos < 42) || (xPos + 26 <= self.width))
                    {
                        auto activeWidget = self.findWidgetAt(cursor.x, cursor.y);
                        if (activeWidget > Common::widx::panel)
                        {
                            self.expandContentCounter += 1;
                            if (self.expandContentCounter >= 8)
                            {
                                auto newHeight = std::min(self.scrollAreas[0].contentHeight - 1 + 60, 562);
                                if (Ui::height() < 600)
                                {
                                    newHeight = std::min(newHeight, 358);
                                }
                                self.setSizeFixed({ kWindowSize.width, newHeight });
                            }
                            else
                            {
                                if (Input::state() != Input::State::scrollLeft)
                                {
                                    self.setSizeFixed(kWindowSize);
                                }
                            }
                        }
                    }
                }
                else
                {
                    self.expandContentCounter = 0;
                    if (Input::state() != Input::State::scrollLeft)
                    {
                        self.setSizeFixed(kWindowSize);
                    }
                }
            }
            self.frameNo++;

            self.callPrepareDraw();
            WindowManager::invalidateWidget(WindowType::terraform, self.number, self.currentTab + Common::widx::tab_clear_area);
        }

        // 0x004BBEDF
        static void onHandleInputBegin(Window& self)
        {
            if (self.var_846 != 0xFFFFU)
            {
                self.var_846 = 0xFFFFU;
                self.invalidate();
            }
        }
        // 0x004BD297 (bits of)
        static void removeTreeGhost()
        {
            if ((_terraformGhostPlacedFlags & Common::GhostPlacedFlags::tree) != Common::GhostPlacedFlags::none)
            {
                _terraformGhostPlacedFlags = _terraformGhostPlacedFlags & ~Common::GhostPlacedFlags::tree;
                GameCommands::TreeRemovalArgs args;
                args.pos = World::Pos3((_terraformGhostPos).x, (_terraformGhostPos).y, _terraformGhostBaseZ * World::kSmallZStep);
                args.type = _terraformGhostType;
                args.rotation = _terraformGhostRotation;
                args.quadrant = _terraformGhostQuadrant;
                GameCommands::doCommand(args, GameCommands::Flags::apply | GameCommands::Flags::noErrorWindow | GameCommands::Flags::noPayment | GameCommands::Flags::ghost);
            }
        }

        // 0x004BD237
        static currency32_t placeTreeGhost(const GameCommands::TreePlacementArgs& placementArgs)
        {
            removeTreeGhost();

            auto res = GameCommands::doCommand(placementArgs, GameCommands::Flags::apply | GameCommands::Flags::noErrorWindow | GameCommands::Flags::noPayment | GameCommands::Flags::ghost);
            if (res != GameCommands::kFailure)
            {
                _terraformGhostPos = placementArgs.pos;
                _terraformGhostRotation = placementArgs.rotation;
                _terraformGhostQuadrant = placementArgs.quadrant;
                _terraformGhostType = placementArgs.type;
                _terraformGhostBaseZ = (_lastPlacedTree)->baseZ();
                _terraformGhostPlacedFlags |= Common::GhostPlacedFlags::tree;

                _terraformGhostTreeBuildImmediate = placementArgs.buildImmediately;
            }
            return res;
        }

        // 0x004BD1D9
        static std::optional<GameCommands::TreePlacementArgs> getTreePlacementArgsFromCursor(const int16_t x, const int16_t y)
        {
            auto* self = WindowManager::find(WindowType::terraform);
            if (self == nullptr)
            {
                return {};
            }

            auto res = ViewportInteraction::getSurfaceLocFromUi({ x, y });
            if (!res)
            {
                return {};
            }

            if (self->rowHover == -1)
            {
                return {};
            }

            GameCommands::TreePlacementArgs args;
            // 0 for Z value means game command finds first available height
            args.pos = World::Pos3(res->first.x & 0xFFE0, res->first.y & 0xFFE0, 0);
            args.type = self->rowHover;
            args.quadrant = World::getQuadrantFromPos(res->first) ^ (1 << 1);
            args.colour = _treeColour;
            args.rotation = (_treeRotation - WindowManager::getCurrentRotation()) & 0x3;
            if (SceneManager::isEditorMode())
            {
                args.buildImmediately = true;
            }
            return { args };
        }

        // 0x004BBB15
        static void onToolUpdate([[maybe_unused]] Window& self, const WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id, const int16_t x, const int16_t y)
        {
            if (widgetIndex != Common::widx::panel)
            {
                return;
            }
            World::mapInvalidateSelectionRect();
            World::resetMapSelectionFlag(World::MapSelectionFlags::enable);
            auto placementArgs = getTreePlacementArgsFromCursor(x, y);
            if (!placementArgs)
            {
                removeTreeGhost();
                return;
            }

            auto cornerValue = enumValue(MapSelectionType::quarter0) + (placementArgs->quadrant ^ (1 << 1));
            World::setMapSelectionFlags(World::MapSelectionFlags::enable);
            World::setMapSelectionCorner(static_cast<MapSelectionType>(cornerValue));
            World::setMapSelectionArea(placementArgs->pos, placementArgs->pos);
            World::mapInvalidateSelectionRect();

            if ((_terraformGhostPlacedFlags & Common::GhostPlacedFlags::tree) != Common::GhostPlacedFlags::none)
            {
                if (_terraformGhostPos == placementArgs->pos
                    && _terraformGhostQuadrant == placementArgs->quadrant
                    && _terraformGhostType == placementArgs->type
                    && _terraformGhostRotation == placementArgs->rotation
                    && _terraformGhostTreeBuildImmediate == placementArgs->buildImmediately)
                {
                    return;
                }
            }

            removeTreeGhost();
            _terraformGhostQuadrant = placementArgs->quadrant;
            _terraformGhostRotation = placementArgs->rotation;
            _terraformGhostTreeBuildImmediate = placementArgs->buildImmediately;
            _lastTreeCost = placeTreeGhost(*placementArgs);
        }

        // 0x004BBB20
        static void onToolDown([[maybe_unused]] Window& self, const WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id, const int16_t x, const int16_t y)
        {
            if (widgetIndex != Common::widx::panel)
            {
                return;
            }
            removeTreeGhost();
            auto placementArgs = getTreePlacementArgsFromCursor(x, y);
            if (placementArgs)
            {
                GameCommands::setErrorTitle(StringIds::cant_plant_this_here);
                switch (_treeClusterType)
                {
                    case treeCluster::none:
                        if (GameCommands::doCommand(*placementArgs, GameCommands::Flags::apply) != GameCommands::kFailure)
                        {
                            Audio::playSound(Audio::SoundId::construct, Audio::ChannelId::effects, GameCommands::getPosition());
                        }
                        break;
                    case treeCluster::selected:
                    {
                        auto previousId = GameCommands::getUpdatingCompanyId();
                        if (SceneManager::isEditorMode())
                        {
                            GameCommands::setUpdatingCompanyId(CompanyId::neutral);
                        }

                        if (World::placeTreeCluster(World::toTileSpace(placementArgs->pos), 320, 3, placementArgs->type))
                        {
                            auto height = TileManager::getHeight(placementArgs->pos);
                            Audio::playSound(Audio::SoundId::construct, Audio::ChannelId::effects, World::Pos3{ placementArgs->pos.x, placementArgs->pos.y, height.landHeight });
                        }
                        else
                        {
                            Error::open(StringIds::cant_plant_this_here, StringIds::empty);
                        }

                        if (SceneManager::isEditorMode())
                        {
                            GameCommands::setUpdatingCompanyId(previousId);
                        }
                        break;
                    }
                    case treeCluster::random:
                        auto previousId = GameCommands::getUpdatingCompanyId();
                        if (SceneManager::isEditorMode())
                        {
                            GameCommands::setUpdatingCompanyId(CompanyId::neutral);
                        }

                        if (World::placeTreeCluster(World::toTileSpace(placementArgs->pos), 384, 4, std::nullopt))
                        {
                            auto height = TileManager::getHeight(placementArgs->pos);
                            Audio::playSound(Audio::SoundId::construct, Audio::ChannelId::effects, World::Pos3{ placementArgs->pos.x, placementArgs->pos.y, height.landHeight });
                        }
                        else
                        {
                            Error::open(StringIds::cant_plant_this_here, StringIds::empty);
                        }

                        if (SceneManager::isEditorMode())
                        {
                            GameCommands::setUpdatingCompanyId(previousId);
                        }
                        break;
                }
            }
        }

        static void onToolAbort([[maybe_unused]] Window& self, [[maybe_unused]] const WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id)
        {
            removeTreeGhost();
        }

        // 0x004BBEC1
        static void getScrollSize(Window& self, [[maybe_unused]] uint32_t scrollIndex, [[maybe_unused]] int32_t& scrollWidth, int32_t& scrollHeight)
        {
            scrollWidth = kColumnWidth * kColsPerRow;
            scrollHeight = (self.rowCount + (kColsPerRow - 1)) / kColsPerRow;
            if (scrollHeight == 0)
            {
                scrollHeight += 1;
            }
            scrollHeight *= kRowHeight;
        }

        static int getRowIndex(int16_t x, int16_t y)
        {
            return (x / kColumnWidth) + (y / kRowHeight) * kColsPerRow;
        }

        // 0x004BBF3B
        static void scrollMouseDown(Window& self, int16_t x, int16_t y, [[maybe_unused]] uint8_t scroll_index)
        {
            auto index = getRowIndex(x, y);

            for (auto i = 0; i < self.rowCount; i++)
            {
                auto rowInfo = self.rowInfo[i];
                index--;
                if (index < 0)
                {
                    self.rowHover = rowInfo;
                    getGameState().defaultTreeObjectId = static_cast<uint8_t>(rowInfo);

                    updateTreeColours(self);

                    int32_t pan = (self.width >> 1) + self.x;
                    Audio::playSound(Audio::SoundId::clickDown, Audio::ChannelId::ui, pan);
                    self.expandContentCounter = -16;
                    _lastTreeCost = GameCommands::kFailure;
                    self.invalidate();
                    break;
                }
            }
        }

        // 0x004BBEF8
        static void scrollMouseOver(Window& self, int16_t x, int16_t y, [[maybe_unused]] uint8_t scroll_index)
        {
            auto index = getRowIndex(x, y);
            uint16_t rowInfo = y;
            auto i = 0;
            for (; i < self.rowCount; i++)
            {
                rowInfo = self.rowInfo[i];
                index--;
                if (index < 0)
                {
                    self.var_846 = rowInfo;
                    self.invalidate();
                    break;
                }
            }
        }

        // 0x004BBB00
        static std::optional<FormatArguments> tooltip([[maybe_unused]] Window& self, [[maybe_unused]] WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id)
        {
            FormatArguments args{};
            args.push(StringIds::tooltip_scroll_trees_list);
            return args;
        }

        // 0x004BB756
        static void prepareDraw(Window& self)
        {
            Common::prepareDraw(self);

            self.activatedWidgets &= ~((1ULL << widx::plant_cluster_selected) | (1ULL << widx::plant_cluster_random));

            if (_treeClusterType == treeCluster::selected)
            {
                self.activatedWidgets |= (1ULL << widx::plant_cluster_selected);
            }

            if (_treeClusterType == treeCluster::random)
            {
                self.activatedWidgets |= (1ULL << widx::plant_cluster_random);
            }

            self.widgets[widx::rotate_object].hidden = true;
            self.widgets[widx::object_colour].hidden = true;

            if (self.rowHover != -1)
            {
                auto treeObj = ObjectManager::get<TreeObject>(self.rowHover);
                if (treeObj->name != 0xFFFF)
                {
                    if (treeObj->numRotations != 1)
                    {
                        self.widgets[widx::rotate_object].hidden = false;
                    }

                    if (treeObj->colours != 0)
                    {
                        self.widgets[widx::object_colour].image = Widget::kImageIdColourSet | Gfx::recolour(ImageIds::colour_swatch_recolourable, _treeColour);
                        self.widgets[widx::object_colour].hidden = false;
                    }
                }
            }

            self.widgets[widx::scrollview].right = self.width - 26;
            self.widgets[widx::scrollview].bottom = self.height - 14;

            self.widgets[widx::rotate_object].left = self.width - 25;
            self.widgets[widx::object_colour].left = self.width - 25;
            self.widgets[widx::plant_cluster_selected].left = self.width - 25;
            self.widgets[widx::plant_cluster_random].left = self.width - 25;

            self.widgets[widx::rotate_object].right = self.width - 2;
            self.widgets[widx::object_colour].right = self.width - 2;
            self.widgets[widx::plant_cluster_selected].right = self.width - 2;
            self.widgets[widx::plant_cluster_random].right = self.width - 2;

            Widget::leftAlignTabs(self, Common::widx::tab_clear_area, Common::widx::tab_build_walls);
        }

        // 0x004BB8C9
        static void draw(Window& self, Gfx::DrawingContext& drawingCtx)
        {
            auto tr = Gfx::TextRenderer(drawingCtx);

            self.draw(drawingCtx);
            Common::drawTabs(self, drawingCtx);

            auto treeId = self.var_846;
            if (treeId == 0xFFFF)
            {
                treeId = self.rowHover;
                if (treeId == 0xFFFF)
                {
                    return;
                }
            }

            auto treeObj = ObjectManager::get<TreeObject>(treeId);

            uint32_t treeCost = GameCommands::kFailure;
            if (self.var_846 == 0xFFFF)
            {
                treeCost = _lastTreeCost;
                if (treeCost == GameCommands::kFailure)
                {
                    treeCost = Economy::getInflationAdjustedCost(treeObj->buildCostFactor, treeObj->costIndex, 12);
                }
            }
            else
            {
                treeCost = Economy::getInflationAdjustedCost(treeObj->buildCostFactor, treeObj->costIndex, 12);
            }

            if (!SceneManager::isEditorMode())
            {
                FormatArguments args{};
                args.push<uint32_t>(treeCost);

                auto point = Point(3 + self.width - 17, self.height - 13);
                tr.drawStringRight(point, Colour::black, StringIds::build_cost, args);
            }

            {
                FormatArguments args{};
                args.push(treeObj->name);

                auto point = Point(3, self.height - 13);
                auto width = self.width - 19;
                tr.drawStringLeftClipped(point, width, Colour::black, StringIds::black_stringid, args);
            }
        }

        static void drawTreeThumb(const TreeObject* treeObj, Gfx::DrawingContext& drawingCtx)
        {
            uint32_t image = treeObj->getTreeGrowthDisplayOffset() * treeObj->numRotations;
            auto rotation = (treeObj->numRotations - 1) & _treeRotation;
            image += rotation;
            image += treeObj->sprites[treeObj->seasonState];

            auto colourOptions = treeObj->colours;
            if (colourOptions != 0)
            {
                auto colour = _treeColour;
                if (!(_lastTreeColourFlag & (1 << 5)))
                {
                    auto bit = Numerics::bitScanReverse(colourOptions);
                    colour = bit == -1 ? Colour::black : static_cast<Colour>(bit);
                }
                image = Gfx::recolour(image, colour);
            }
            drawingCtx.drawImage(ZoomLevel::full, 32, 96, image);
        }

        // 0x004BB982
        static void drawScroll(Window& self, Gfx::DrawingContext& drawingCtx, [[maybe_unused]] const uint32_t scrollIndex)
        {
            const auto& rt = drawingCtx.currentRenderTarget();

            auto shade = Colours::getShade(self.getColour(WindowColour::secondary).c(), 3);
            drawingCtx.clear(shade);

            uint16_t xPos = 0;
            uint16_t yPos = 0;
            for (uint16_t i = 0; i < self.rowCount; i++)
            {
                _lastTreeColourFlag = 0xFFFF;
                if (self.rowInfo[i] != self.rowHover)
                {
                    if (self.rowInfo[i] == self.var_846)
                    {
                        _lastTreeColourFlag = AdvancedColour::translucentFlag;
                        drawingCtx.drawRectInset(xPos, yPos, kColumnWidth, kRowHeight, self.getColour(WindowColour::secondary), Gfx::RectInsetFlags::colourLight);
                    }
                }
                else
                {
                    _lastTreeColourFlag = AdvancedColour::translucentFlag | AdvancedColour::outlineFlag;
                    drawingCtx.drawRectInset(xPos, yPos, kColumnWidth, kRowHeight, self.getColour(WindowColour::secondary), (Gfx::RectInsetFlags::colourLight | Gfx::RectInsetFlags::borderInset));
                }

                const auto* treeObj = ObjectManager::get<TreeObject>(self.rowInfo[i]);
                auto clipped = Gfx::clipRenderTarget(rt, Ui::Rect(xPos + 1, yPos + 1, kColumnWidth - 2, kRowHeight - 2));
                if (clipped)
                {
                    drawingCtx.pushRenderTarget(*clipped);

                    drawTreeThumb(treeObj, drawingCtx);

                    drawingCtx.popRenderTarget();
                }

                xPos += kColumnWidth;

                if (xPos >= kColumnWidth * kColsPerRow) // full row
                {
                    xPos = 0;
                    yPos += kRowHeight;
                }
            }
        }

        static constexpr WindowEventList kEvents = {
            .onClose = onClose,
            .onMouseUp = onMouseUp,
            .onResize = onResize,
            .onMouseDown = onMouseDown,
            .onDropdown = onDropdown,
            .onTick = onTick,
            .onHandleInputBegin = onHandleInputBegin,
            .onToolUpdate = onToolUpdate,
            .onToolDown = onToolDown,
            .onToolAbort = onToolAbort,
            .getScrollSize = getScrollSize,
            .scrollMouseDown = scrollMouseDown,
            .scrollMouseOver = scrollMouseOver,
            .tooltip = tooltip,
            .prepareDraw = prepareDraw,
            .draw = draw,
            .drawScroll = drawScroll,
            .applyTheme = Common::applyTheme,
        };

        static const WindowEventList& getEvents()
        {
            return kEvents;
        }
    }

    // 0x004BB4A3
    Window* open()
    {
        auto window = WindowManager::bringToFront(WindowType::terraform, 0);
        if (window != nullptr)
        {
            window->callOnMouseUp(Common::widx::tab_plant_trees, window->widgets[Common::widx::tab_plant_trees].id);
        }
        else
        {
            // 0x004BB586
            window = WindowManager::createWindow(
                WindowType::terraform,
                { Ui::width() - PlantTrees::kWindowSize.width, 30 },
                PlantTrees::kWindowSize,
                WindowFlags::lighterFrame,
                PlantTrees::getEvents());

            window->number = 0;
            window->currentTab = Common::widx::tab_plant_trees - Common::widx::tab_clear_area;
            window->frameNo = 0;
            _terraformGhostPlacedFlags = Common::GhostPlacedFlags::none;
            _lastTreeCost = GameCommands::kFailure;
            window->owner = CompanyManager::getControllingId();
            window->var_846 = 0xFFFF;
            window->expandContentCounter = 0;
            _treeClusterType = PlantTrees::treeCluster::none;

            WindowManager::moveOtherWindowsDown(*window);

            window->setSizeFixed(PlantTrees::kWindowSize);
            // End of 0x004BB586

            Ui::Windows::Main::showGridlines();
            _treeRotation = 2;

            window->invalidate();

            window->setWidgets(PlantTrees::widgets);
            window->holdableWidgets = 0;
            window->activatedWidgets = 0;

            window->disabledWidgets = 0;

            window->callOnResize();
            window->callPrepareDraw();
            window->initScrollWidgets();

            window->rowCount = 0;
            window->rowHover = -1;

            PlantTrees::refreshTreeList(*window);

            ToolManager::toolSet(*window, Common::widx::panel, CursorId::landTool);

            Input::setFlag(Input::Flags::flag6);
        }
        return window;
    }

    namespace ClearArea
    {
        enum widx
        {
            tool_area = 9,
            decrease_area,
            increase_area,
            remove_scenery,
            remove_buildings,
            remove_tracks_and_roads,
        };

        namespace Widx
        {
            constexpr WidgetId kToolArea{ "tool_area" };
            constexpr WidgetId kDecreaseArea{ "decrease_area" };
            constexpr WidgetId kIncreaseArea{ "increase_area" };
            constexpr WidgetId kRemoveScenery{ "remove_scenery" };
            constexpr WidgetId kRemoveBuildings{ "remove_buildings" };
            constexpr WidgetId kRemoveTracksAndRoads{ "remove_tracks_and_roads" };
        }

        const uint64_t holdableWidgets = (1 << decrease_area) | (1 << increase_area);

        constexpr auto kFrameWidth = 161;
        constexpr auto kFrameHeight = 147;

        static constexpr auto widgets = makeWidgets(
            Common::makeCommonWidgets(kFrameWidth, kFrameHeight, StringIds::clear_area),
            Widgets::Wt3Widget(Widx::kToolArea, { 33 + 16, 45 }, { 64, 44 }, WindowColour::secondary, ImageIds::tool_area, StringIds::tooltip_clear_area),
            Widgets::ImageButtonAlt(Widx::kDecreaseArea, { 34 + 16, 46 }, { 16, 16 }, WindowColour::secondary, Gfx::recolour(ImageIds::decrease_tool_area, Colour::white), StringIds::tooltip_decrease_clear_area),
            Widgets::ImageButtonAlt(Widx::kIncreaseArea, { 80 + 16, 72 }, { 16, 16 }, WindowColour::secondary, Gfx::recolour(ImageIds::increase_tool_area, Colour::white), StringIds::tooltip_increase_clear_area),
            Widgets::Checkbox(Widx::kRemoveScenery, { 10, 105 }, { kFrameWidth - 10, 12 }, WindowColour::secondary, StringIds::clear_scenery),
            Widgets::Checkbox(Widx::kRemoveBuildings, { 10, 119 }, { kFrameWidth - 10, 12 }, WindowColour::secondary, StringIds::clear_buildings),
            Widgets::Checkbox(Widx::kRemoveTracksAndRoads, { 10, 133 }, { kFrameWidth - 10, 12 }, WindowColour::secondary, StringIds::clear_tracks_and_roads)

        );

        // TODO find a home for these bits instead of it being static here
        static World::TileClearance::ClearFilters filters;

        // 0x004BC671
        static void onClose([[maybe_unused]] Window& self)
        {
            Ui::Windows::Main::hideGridlines();
        }

        // 0x004BBBC7
        static void tabReset(Window& self)
        {
            ToolManager::toolSet(self, Common::widx::panel, CursorId::bulldozerTool);
            Input::setFlag(Input::Flags::flag6);
            _raiseLandCost = GameCommands::kFailure;
            _adjustToolSize = _clearAreaToolSize;
            filters = (World::TileClearance::ClearFilters::scenery | World::TileClearance::ClearFilters::buildings);
        }

        static void onMouseUp(Window& self, WidgetIndex_t wi, [[maybe_unused]] const WidgetId id)
        {
            Common::onMouseUp(self, wi, id);

            switch (id)
            {
                case Widx::kRemoveScenery:
                    filters ^= World::TileClearance::ClearFilters::scenery;
                    break;
                case Widx::kRemoveBuildings:
                    filters ^= World::TileClearance::ClearFilters::buildings;
                    break;
                case Widx::kRemoveTracksAndRoads:
                    filters ^= World::TileClearance::ClearFilters::trackAndRoad;
                    break;
            }
        }

        // 0x004BC65C
        static void onMouseDown(Window& self, [[maybe_unused]] WidgetIndex_t widgetIndex, const WidgetId id)
        {
            switch (id)
            {
                case Widx::kDecreaseArea:
                {
                    _adjustToolSize--;
                    if (_adjustToolSize < 1)
                    {
                        _adjustToolSize = 1;
                    }
                    _clearAreaToolSize = _adjustToolSize;
                    self.invalidate();
                    break;
                }

                case Widx::kIncreaseArea:
                {
                    _adjustToolSize++;
                    if (_adjustToolSize > 64)
                    {
                        _adjustToolSize = 64;
                    }
                    _clearAreaToolSize = _adjustToolSize;
                    self.invalidate();
                    break;
                }
            }
        }

        // 0x004BC677
        static void onToolUpdate([[maybe_unused]] Window& self, [[maybe_unused]] const WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id, const int16_t x, const int16_t y)
        {
            World::mapInvalidateSelectionRect();
            World::resetMapSelectionFlag(World::MapSelectionFlags::enable);

            uint32_t cost = GameCommands::kFailure;
            auto res = Ui::ViewportInteraction::getSurfaceLocFromUi({ x, y });
            if (res)
            {
                if (setMapSelectionTiles(res->first, MapSelectionType::full, _adjustToolSize) == 0)
                {
                    return;
                }
                const auto [pointA, pointB] = World::getMapSelectionArea();
                const Pos2 centre = (pointA + pointB) / 2;

                ClearLandArgs args{};
                args.centre = centre;
                args.pointA = pointA;
                args.pointB = pointB;
                args.filters = filters;
                cost = GameCommands::doCommand(args, GameCommands::Flags::allowNegativeCashFlow | GameCommands::Flags::ghost);
            }

            if (cost != _raiseLandCost)
            {
                _raiseLandCost = cost;
                WindowManager::invalidate(WindowType::terraform);
            }
        }

        static void clearLand(GameCommands::Flags flags)
        {
            if (World::hasMapSelectionFlag(World::MapSelectionFlags::enable))
            {
                auto [pointA, pointB] = World::getMapSelectionArea();
                Pos2 centre = (pointA + pointB) / 2;
                GameCommands::setErrorTitle(StringIds::error_cant_clear_entire_area);

                ClearLandArgs args{};
                args.centre = centre;
                args.pointA = pointA;
                args.pointB = pointB;
                args.filters = filters;
                GameCommands::doCommand(args, flags);
            }
        }

        // 0x004BC689
        static void onToolDown([[maybe_unused]] Window& self, const WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id, [[maybe_unused]] const int16_t x, [[maybe_unused]] const int16_t y)
        {
            if (widgetIndex != Common::widx::panel)
            {
                return;
            }
            clearLand(Flags::apply);
        }

        // 0x004BC682
        static void toolDrag([[maybe_unused]] Window& self, const WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id, [[maybe_unused]] const int16_t x, [[maybe_unused]] const int16_t y)
        {
            if (widgetIndex != Common::widx::panel)
            {
                return;
            }

            auto window = WindowManager::find(WindowType::error);
            if (window == nullptr)
            {
                clearLand(Flags::apply);
            }
        }

        // 0x004BC701
        static void toolUp([[maybe_unused]] Window& self, const WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id, [[maybe_unused]] const int16_t x, [[maybe_unused]] const int16_t y)
        {
            if (widgetIndex == Common::widx::panel)
            {
                World::mapInvalidateSelectionRect();
                World::resetMapSelectionFlag(World::MapSelectionFlags::enable);
            }
        }

        // 0x004BC555
        static void prepareDraw(Window& self)
        {
            Common::prepareDraw(self);

            self.activatedWidgets |= (1ULL << widx::tool_area);

            if (_adjustToolSize <= 10)
            {
                self.widgets[widx::tool_area].image = _adjustToolSize + ImageIds::tool_area;
            }
            else
            {
                self.widgets[widx::tool_area].image = Widget::kContentNull;
            }

            if ((filters & World::TileClearance::ClearFilters::scenery) != World::TileClearance::ClearFilters::none)
            {
                self.activatedWidgets |= (1ULL << widx::remove_scenery);
            }
            else
            {
                self.activatedWidgets &= ~(1ULL << widx::remove_scenery);
            }
            if ((filters & World::TileClearance::ClearFilters::buildings) != World::TileClearance::ClearFilters::none)
            {
                self.activatedWidgets |= (1ULL << widx::remove_buildings);
            }
            else
            {
                self.activatedWidgets &= ~(1ULL << widx::remove_buildings);
            }
            if ((filters & World::TileClearance::ClearFilters::trackAndRoad) != World::TileClearance::ClearFilters::none)
            {
                self.activatedWidgets |= (1ULL << widx::remove_tracks_and_roads);
            }
            else
            {
                self.activatedWidgets &= ~(1ULL << widx::remove_tracks_and_roads);
            }

            Widget::leftAlignTabs(self, Common::widx::tab_clear_area, Common::widx::tab_build_walls);
        }

        // 0x004BC5E7
        static void draw(Window& self, Gfx::DrawingContext& drawingCtx)
        {
            auto tr = Gfx::TextRenderer(drawingCtx);

            self.draw(drawingCtx);
            Common::drawTabs(self, drawingCtx);

            auto& toolArea = self.widgets[widx::tool_area];

            // Draw as a number if we can't fit a sprite
            if (_adjustToolSize > 10)
            {
                auto xPos = toolArea.midX();
                auto yPos = toolArea.midY() - 5;
                auto point = Point(xPos, yPos);

                FormatArguments args{};
                args.push<uint16_t>(_adjustToolSize);
                tr.drawStringCentred(point, Colour::black, StringIds::tile_inspector_coord, args);
            }

            if (_raiseLandCost == GameCommands::kFailure)
            {
                return;
            }

            if (_raiseLandCost == 0)
            {
                return;
            }

            {
                auto xPos = toolArea.midX();
                auto yPos = toolArea.bottom + 5;
                auto point = Point(xPos, yPos);

                FormatArguments args{};
                args.push<uint32_t>(_raiseLandCost);

                tr.drawStringCentred(point, Colour::black, StringIds::clear_land_cost, args);
            }
        }

        static constexpr WindowEventList kEvents = {
            .onClose = onClose,
            .onMouseUp = onMouseUp,
            .onMouseDown = onMouseDown,
            .onTick = Common::onTick,
            .onToolUpdate = onToolUpdate,
            .onToolDown = onToolDown,
            .toolDrag = toolDrag,
            .toolUp = toolUp,
            .prepareDraw = prepareDraw,
            .draw = draw,
            .applyTheme = Common::applyTheme,
        };

        static const WindowEventList& getEvents()
        {
            return kEvents;
        }
    }

    namespace AdjustLand
    {
        enum widx
        {
            tool_area = 9,
            decrease_area,
            increase_area,
            mountain_mode,
            paint_mode,
            land_material
        };

        namespace Widx
        {
            constexpr WidgetId kToolArea{ "tool_area" };
            constexpr WidgetId kDecreaseArea{ "decrease_area" };
            constexpr WidgetId kIncreaseArea{ "increase_area" };
            constexpr WidgetId kMountainMode{ "mountain_mode" };
            constexpr WidgetId kPaintMode{ "paint_mode" };
            constexpr WidgetId kLandMaterial{ "land_material" };
        }

        const uint64_t holdableWidgets = (1 << decrease_area) | (1 << increase_area);
        static bool isMountainMode = false;
        static bool isPaintMode = false;

        static constexpr auto widgets = makeWidgets(
            Common::makeCommonWidgets(130, 105, StringIds::title_adjust_land),
            Widgets::Wt3Widget(Widx::kToolArea, { 49, 45 }, { 64, 44 }, WindowColour::secondary, Widget::kContentNull, StringIds::tooltip_adjust_land_tool),
            Widgets::ImageButtonAlt(Widx::kDecreaseArea, { 50, 46 }, { 16, 16 }, WindowColour::secondary, Gfx::recolour(ImageIds::decrease_tool_area, Colour::white), StringIds::tooltip_decrease_adjust_land_area),
            Widgets::ImageButtonAlt(Widx::kIncreaseArea, { 96, 72 }, { 16, 16 }, WindowColour::secondary, Gfx::recolour(ImageIds::increase_tool_area, Colour::white), StringIds::tooltip_increase_adjust_land_area),
            Widgets::ImageButton(Widx::kMountainMode, { 57, 92 }, { 24, 24 }, WindowColour::secondary, ImageIds::construction_slope_up, StringIds::mountainModeTooltip),
            Widgets::ImageButton(Widx::kPaintMode, { 83, 92 }, { 24, 24 }, WindowColour::secondary, ImageIds::paintbrush, StringIds::tooltip_paint_landscape_tool),
            Widgets::ImageButton(Widx::kLandMaterial, { 112, 94 }, { 20, 20 }, WindowColour::primary)

        );

        // 0x004BC9D1
        static void onClose([[maybe_unused]] Window& self)
        {
            Ui::Windows::Main::hideGridlines();
        }

        // 0x004BBBF7
        static void tabReset(Window& self)
        {
            if (isPaintMode)
            {
                ToolManager::toolSet(self, widx::paint_mode, CursorId::landTool);
            }
            else if (isMountainMode)
            {
                ToolManager::toolSet(self, widx::mountain_mode, CursorId::landTool);
            }
            else
            {
                ToolManager::toolSet(self, Common::widx::panel, CursorId::landTool);
            }

            Input::setFlag(Input::Flags::flag6);
            for (auto i = 0; i < 32; i++)
            {
                auto landObj = ObjectManager::get<LandObject>(i);
                if (landObj == nullptr)
                {
                    continue;
                }

                _lastSelectedLand = i;
                _raiseLandCost = GameCommands::kFailure;
                _lowerLandCost = GameCommands::kFailure;
                _adjustToolSize = _adjustLandToolSize;
                break;
            }
        }

        // 0x004BCBF8
        static void onResize(Window& self)
        {
            if (SceneManager::isEditorMode())
            {
                self.setSizeFixed({ 161, 115 });
            }
            else
            {
                self.setSizeFixed({ 161, 140 });
            }
        }

        // 0x004BCB47
        static void showDropdown(Window& self, WidgetIndex_t widgetIndex)
        {
            auto landCount = 0;
            for (auto i = 0; i < 32; i++)
            {
                auto landObj = ObjectManager::get<LandObject>(i);
                if (landObj != nullptr)
                {
                    landCount++;
                }
            }

            auto xPos = self.widgets[widgetIndex].left + self.x;
            auto yPos = self.widgets[widgetIndex].bottom + self.y;
            auto heightOffset = self.widgets[widgetIndex].height() - 18;
            auto colour = self.getColour(WindowColour::secondary).translucent();
            auto count = Dropdown::getItemsPerRow(landCount);

            Dropdown::showImage(xPos, yPos, 20, 20, heightOffset, colour, count, landCount);

            auto landIndex = 0;
            for (uint16_t i = 0; i < ObjectManager::getMaxObjects(ObjectType::land); i++)
            {
                auto landObj = ObjectManager::get<LandObject>(i);
                if (landObj == nullptr)
                {
                    continue;
                }

                if (i == _lastSelectedLand)
                {
                    Dropdown::setHighlightedItem(landIndex);
                }

                auto args = FormatArguments::common();
                args.push(landObj->mapPixelImage + Land::ImageIds::landscape_generator_tile_icon);
                args.push<uint16_t>(i);

                Dropdown::add(landIndex, 0xFFFE, args);

                landIndex++;
            }
        }

        // 0x004BC9A7
        static void onMouseDown(Window& self, WidgetIndex_t widgetIndex, const WidgetId id)
        {
            switch (id)
            {
                case Widx::kLandMaterial:
                {
                    showDropdown(self, widgetIndex);
                    break;
                }

                case Widx::kDecreaseArea:
                {
                    _adjustToolSize--;
                    if (_adjustToolSize < 1)
                    {
                        _adjustToolSize = 1;
                    }
                    _adjustLandToolSize = _adjustToolSize;
                    self.invalidate();
                    break;
                }

                case Widx::kIncreaseArea:
                {
                    _adjustToolSize++;
                    if (_adjustToolSize > 64)
                    {
                        _adjustToolSize = 64;
                    }
                    _adjustLandToolSize = _adjustToolSize;
                    self.invalidate();
                    break;
                }
            }
        }

        static void onMouseUp(Window& self, WidgetIndex_t widgetIndex, const WidgetId id)
        {
            switch (id)
            {
                case Common::Widx::kCloseButton:
                    WindowManager::close(&self);
                    break;

                case Common::Widx::kTabAdjustLand:
                case Common::Widx::kTabAdjustWater:
                case Common::Widx::kTabBuildWalls:
                case Common::Widx::kTabClearArea:
                case Common::Widx::kTabPlantTrees:
                    Common::switchTab(self, widgetIndex);
                    break;

                case Widx::kMountainMode:
                {
                    isMountainMode = !isMountainMode;
                    isPaintMode = false;
                    tabReset(self);
                    self.invalidate();
                    break;
                }

                case Widx::kPaintMode:
                {
                    isMountainMode = false;
                    isPaintMode = !isPaintMode;
                    tabReset(self);
                    self.invalidate();
                    break;
                }
            }
        }

        // 0x004BC9C6
        static void onDropdown(Window& self, [[maybe_unused]] WidgetIndex_t widgetIndex, const WidgetId id, int16_t itemIndex)
        {
            if (id != Widx::kLandMaterial)
            {
                return;
            }
            if (itemIndex == -1)
            {
                return;
            }
            _lastSelectedLand = Dropdown::getItemArgument(itemIndex, 2);
            self.invalidate();
        }

        // 0x00468DFD
        static uint32_t lowerLand(GameCommands::Flags flags)
        {
            uint32_t cost;
            if (GameCommands::hasFlags(flags, Flags::apply))
            {
                Common::sub_4A69DD();
            }

            auto [pointA, pointB] = World::getMapSelectionArea();
            auto centre = (pointA + pointB) / 2;
            GameCommands::setErrorTitle(StringIds::error_cant_lower_land_here);

            if (isMountainMode)
            {
                GameCommands::LowerRaiseLandMountainArgs args{};
                args.centre = centre;
                args.pointA = pointA;
                args.pointB = pointB;
                args.adjustment = -1;
                cost = GameCommands::doCommand(args, flags);
            }
            else
            {
                GameCommands::LowerLandArgs args{};
                args.centre = centre;
                args.pointA = pointA;
                args.pointB = pointB;
                args.corner = World::getMapSelectionCorner();
                cost = GameCommands::doCommand(args, flags);
            }
            return cost;
        }

        // 0x00468D1D
        static uint32_t raiseLand(GameCommands::Flags flags)
        {
            uint32_t cost;
            if (GameCommands::hasFlags(flags, Flags::apply))
            {
                Common::sub_4A69DD();
            }

            auto [pointA, pointB] = World::getMapSelectionArea();
            auto centre = (pointA + pointB) / 2;
            GameCommands::setErrorTitle(StringIds::error_cant_raise_land_here);

            if (isMountainMode)
            {
                GameCommands::LowerRaiseLandMountainArgs args{};
                args.centre = centre;
                args.pointA = pointA;
                args.pointB = pointB;
                args.adjustment = 1;
                cost = GameCommands::doCommand(args, flags);
            }
            else
            {
                GameCommands::RaiseLandArgs args{};
                args.centre = centre;
                args.pointA = pointA;
                args.pointB = pointB;
                args.corner = World::getMapSelectionCorner();
                cost = GameCommands::doCommand(args, flags);
            }
            return cost;
        }

        static void setAdjustCost(uint32_t raiseCost, uint32_t lowerCost)
        {
            if (_raiseLandCost == raiseCost)
            {
                if (_lowerLandCost == lowerCost)
                {
                    return;
                }
            }

            _raiseLandCost = raiseCost;
            _lowerLandCost = lowerCost;

            WindowManager::invalidate(WindowType::terraform, 0);
        }

        static void onPaintToolUpdate([[maybe_unused]] Window& self, [[maybe_unused]] const WidgetIndex_t widgetIndex, const int16_t x, const int16_t y)
        {
            World::mapInvalidateSelectionRect();
            World::resetMapSelectionFlag(World::MapSelectionFlags::enable);

            uint32_t cost = GameCommands::kFailure;
            auto res = Ui::ViewportInteraction::getSurfaceLocFromUi({ x, y });
            if (res)
            {
                if (setMapSelectionTiles(res->first, MapSelectionType::full, _adjustToolSize) == 0)
                {
                    return;
                }
                const auto [pointA, pointB] = World::getMapSelectionArea();
                const Pos2 centre = (pointA + pointB) / 2;

                ClearLandArgs args{};
                args.centre = centre;
                args.pointA = pointA;
                args.pointB = pointB;
                cost = GameCommands::doCommand(args, GameCommands::Flags::allowNegativeCashFlow | GameCommands::Flags::ghost);
            }

            if (cost != _raiseLandCost)
            {
                _raiseLandCost = cost;
                WindowManager::invalidate(WindowType::terraform);
            }
        }

        static void onAdjustLandToolUpdate([[maybe_unused]] const OpenLoco::Ui::WidgetIndex_t& widgetIndex, const int16_t& x, const int16_t& y)
        {
            uint16_t xPos = 0;

            World::mapInvalidateSelectionRect();

            if (ToolManager::getToolCursor() != CursorId::upDownArrow)
            {
                World::resetMapSelectionFlag(World::MapSelectionFlags::enable);
                auto res = Ui::ViewportInteraction::getSurfaceLocFromUi({ x, y });
                if (res)
                {
                    if (_adjustLandToolSize == 1 && !(isMountainMode || isPaintMode))
                    {
                        auto count = setMapSelectionSingleTile(res->first, true);

                        if (!count)
                        {
                            return;
                        }
                    }
                    else
                    {
                        auto count = setMapSelectionTiles(res->first, MapSelectionType::full, _adjustToolSize);

                        if (!count)
                        {
                            return;
                        }
                    }
                }
                else
                {
                    xPos = 0x8000;
                }
            }
            else
            {
                if (!World::hasMapSelectionFlag(World::MapSelectionFlags::enable))
                {
                    return;
                }
            }

            uint32_t raiseCost = 0;
            uint32_t lowerCost = 0;

            if (SceneManager::isEditorMode() || xPos == 0x8000)
            {
                raiseCost = GameCommands::kFailure;
                lowerCost = GameCommands::kFailure;
            }
            else
            {
                lowerCost = lowerLand(Flags::allowNegativeCashFlow);
                raiseCost = raiseLand(Flags::allowNegativeCashFlow);
            }
            setAdjustCost(raiseCost, lowerCost);
        }

        // 0x004BC9D7
        static void onToolUpdate(Window& self, const WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id, const int16_t x, const int16_t y)
        {
            switch (widgetIndex)
            {
                case widx::paint_mode:
                    onPaintToolUpdate(self, widgetIndex, x, y);
                    break;

                case widx::mountain_mode:
                case Common::widx::panel:
                    onAdjustLandToolUpdate(widgetIndex, x, y);
                    break;
            }
        }

        static void paintLand()
        {
            // CHANGE: Allows the player to change land type outside of the scenario editor.
            if (_adjustToolSize != 0)
            {
                if (_lastSelectedLand != 0xFF)
                {
                    GameCommands::setErrorTitle(StringIds::error_cant_change_land_type);
                    auto [pointA, pointB] = World::getMapSelectionArea();

                    ChangeLandMaterialArgs args{};
                    args.pointA = pointA;
                    args.pointB = pointB;
                    args.landType = _lastSelectedLand;
                    GameCommands::doCommand(args, Flags::apply);
                }
            }
        }

        // 0x004BC9ED
        static void onToolDown([[maybe_unused]] Window& self, const WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id, [[maybe_unused]] const int16_t x, [[maybe_unused]] const int16_t y)
        {
            switch (widgetIndex)
            {
                case widx::paint_mode:
                    paintLand();
                    break;

                case widx::mountain_mode:
                case Common::widx::panel:
                {
                    if (!World::hasMapSelectionFlag(World::MapSelectionFlags::enable))
                    {
                        return;
                    }

                    ToolManager::setToolCursor(CursorId::upDownArrow);
                    break;
                }
            }
        }

        // 0x004BC9E2
        static void toolDrag([[maybe_unused]] Window& self, const WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id, const int16_t x, const int16_t y)
        {
            switch (widgetIndex)
            {
                case widx::paint_mode:
                {
                    auto window = WindowManager::find(WindowType::error);
                    if (window == nullptr)
                    {
                        paintLand();
                    }
                    break;
                }

                case widx::mountain_mode:
                case Common::widx::panel:
                {
                    auto window = WindowManager::findAt(x, y);
                    if (window == nullptr)
                    {
                        break;
                    }

                    WidgetIndex_t newWidgetIndex = window->findWidgetAt(x, y);
                    if (newWidgetIndex == kWidgetIndexNull)
                    {
                        break;
                    }

                    auto widget = window->widgets[newWidgetIndex];
                    if (widget.type != WidgetType::viewport)
                    {
                        break;
                    }

                    auto viewport = window->viewports[0];
                    if (viewport == nullptr)
                    {
                        break;
                    }

                    auto zoom = viewport->zoom;

                    auto dY = -zoom.applyInversedTo(16);
                    if (dY == 0)
                    {
                        dY = -1;
                    }
                    auto deltaY = y - Input::getDragLastLocation().y;
                    auto flags = Flags::apply;

                    if (deltaY <= dY)
                    {
                        Input::setDragLastLocation(Input::getDragLastLocation() + Ui::Point{ 0, dY });
                        raiseLand(flags);
                    }
                    else
                    {
                        dY = -dY;
                        if (deltaY < dY)
                        {
                            break;
                        }
                        Input::setDragLastLocation(Input::getDragLastLocation() + Ui::Point{ 0, dY });
                        lowerLand(flags);
                    }
                    _raiseLandCost = GameCommands::kFailure;
                    _lowerLandCost = GameCommands::kFailure;
                    break;
                }
            }
        }

        // 0x004BCA5D
        static void toolUp([[maybe_unused]] Window& self, const WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id, [[maybe_unused]] const int16_t x, [[maybe_unused]] const int16_t y)
        {
            switch (widgetIndex)
            {
                case widx::mountain_mode:
                case widx::paint_mode:
                case Common::widx::panel:
                {
                    World::mapInvalidateSelectionRect();
                    World::resetMapSelectionFlag(World::MapSelectionFlags::enable);
                    ToolManager::setToolCursor(CursorId::landTool);
                    break;
                }
            }
        }

        // 0x004BC83B
        static void prepareDraw(Window& self)
        {
            Common::prepareDraw(self);

            self.activatedWidgets |= (1ULL << widx::tool_area);

            if (isMountainMode)
            {
                self.activatedWidgets |= (1 << widx::mountain_mode);
            }
            else
            {
                self.activatedWidgets &= ~(1 << widx::mountain_mode);
            }

            if (isPaintMode)
            {
                self.activatedWidgets |= (1 << widx::paint_mode);
            }
            else
            {
                self.activatedWidgets &= ~(1 << widx::paint_mode);
            }

            auto landObj = ObjectManager::get<LandObject>(_lastSelectedLand);
            auto pixelColour = static_cast<Colour>(Gfx::getG1Element(landObj->mapPixelImage)->offset[0]);
            self.widgets[widx::paint_mode].image = Gfx::recolour2(ImageIds::paintbrush, Colour::white, pixelColour);

            if (isPaintMode)
            {
                self.widgets[widx::land_material].hidden = false;
                self.widgets[widx::land_material].image = landObj->mapPixelImage + OpenLoco::Land::ImageIds::landscape_generator_tile_icon;
            }
            else
            {
                self.widgets[widx::land_material].hidden = true;
            }

            Widget::leftAlignTabs(self, Common::widx::tab_clear_area, Common::widx::tab_build_walls);
        }

        // 0x004BC909
        static void draw(Window& self, Gfx::DrawingContext& drawingCtx)
        {
            auto tr = Gfx::TextRenderer(drawingCtx);

            self.draw(drawingCtx);

            Common::drawTabs(self, drawingCtx);

            auto& toolArea = self.widgets[widx::tool_area];

            // Draw land tool size as a grid
            if (_adjustToolSize < 10)
            {
                // For mountain mode, we first draw the background grid
                if (isMountainMode)
                {
                    auto areaImage = ImageId(ImageIds::tool_area);
                    Ui::Point placeForImage(toolArea.left, toolArea.top);

                    if ((_adjustToolSize & 1) == 0)
                    {
                        // For even sizes, we need to draw the image twice
                        // TODO: replace with proper grid images
                        placeForImage -= { 4, 0 };
                        drawingCtx.drawImage(ZoomLevel::full, placeForImage, areaImage);

                        placeForImage += { 8, 0 };
                        drawingCtx.drawImage(ZoomLevel::full, placeForImage, areaImage);
                    }
                    else
                    {
                        // For odd sizes, we just need the one
                        drawingCtx.drawImage(ZoomLevel::full, placeForImage, areaImage);
                    }
                }

                // Draw tool size
                if (!isMountainMode || _adjustToolSize > 1)
                {
                    auto areaImage = ImageId(ImageIds::tool_area).withIndexOffset(_adjustToolSize);
                    Ui::Point placeForImage(toolArea.left, toolArea.top);
                    drawingCtx.drawImage(ZoomLevel::full, placeForImage, areaImage);
                }
            }
            // Or draw as a number, if we can't fit a sprite
            else
            {
                auto xPos = toolArea.midX();
                auto yPos = toolArea.midY() - 5;
                auto point = Point(xPos, yPos);

                FormatArguments args{};
                args.push<uint16_t>(_adjustToolSize);
                tr.drawStringCentred(point, Colour::black, StringIds::tile_inspector_coord, args);
            }

            auto xPos = toolArea.midX();
            auto yPos = toolArea.bottom + 28;

            if (_raiseLandCost != GameCommands::kFailure)
            {
                if (_raiseLandCost != 0)
                {
                    FormatArguments args{};
                    args.push<uint32_t>(_raiseLandCost);

                    auto point = Point(xPos, yPos);
                    tr.drawStringCentred(point, Colour::black, StringIds::increase_height_cost, args);
                }
            }

            yPos += 10;

            if (_lowerLandCost != GameCommands::kFailure)
            {
                if (_lowerLandCost != 0)
                {
                    FormatArguments args{};
                    args.push<uint32_t>(_lowerLandCost);

                    auto point = Point(xPos, yPos);
                    tr.drawStringCentred(point, Colour::black, StringIds::decrease_height_cost, args);
                }
            }
        }

        static constexpr WindowEventList kEvents = {
            .onClose = onClose,
            .onMouseUp = onMouseUp,
            .onResize = onResize,
            .onMouseDown = onMouseDown,
            .onDropdown = onDropdown,
            .onTick = Common::onTick,
            .onToolUpdate = onToolUpdate,
            .onToolDown = onToolDown,
            .toolDrag = toolDrag,
            .toolUp = toolUp,
            .prepareDraw = prepareDraw,
            .draw = draw,
            .applyTheme = Common::applyTheme,
        };

        static const WindowEventList& getEvents()
        {
            return kEvents;
        }
    }

    namespace AdjustWater
    {
        enum widx
        {
            tool_area = 9,
            decrease_area,
            increase_area,
        };

        namespace Widx
        {
            constexpr WidgetId kToolArea{ "tool_area" };
            constexpr WidgetId kDecreaseArea{ "decrease_area" };
            constexpr WidgetId kIncreaseArea{ "increase_area" };
        }

        const uint64_t holdableWidgets = (1 << decrease_area) | (1 << increase_area);

        static constexpr auto widgets = makeWidgets(
            Common::makeCommonWidgets(130, 105, StringIds::title_adjust_water),
            Widgets::Wt3Widget(Widx::kToolArea, { 33 + 16, 45 }, { 64, 44 }, WindowColour::secondary, ImageIds::tool_area, StringIds::tooltip_adjust_water_tool),
            Widgets::ImageButtonAlt(Widx::kDecreaseArea, { 34 + 16, 46 }, { 16, 16 }, WindowColour::secondary, Gfx::recolour(ImageIds::decrease_tool_area, Colour::white), StringIds::tooltip_decrease_adjust_water_area),
            Widgets::ImageButtonAlt(Widx::kIncreaseArea, { 80 + 16, 72 }, { 16, 16 }, WindowColour::secondary, Gfx::recolour(ImageIds::increase_tool_area, Colour::white), StringIds::tooltip_increase_adjust_water_area)

        );

        // 0x004BCDAE
        static void onClose([[maybe_unused]] Window& self)
        {
            Ui::Windows::Main::hideGridlines();
        }

        // 0x004BBC46
        static void tabReset(Window& self)
        {
            ToolManager::toolSet(self, Common::widx::panel, CursorId::waterTool);
            Input::setFlag(Input::Flags::flag6);
            _raiseWaterCost = GameCommands::kFailure;
            _lowerWaterCost = GameCommands::kFailure;
            _adjustToolSize = _adjustWaterToolSize;
        }

        // 0x004BCD9D
        static void onMouseDown(Window& self, [[maybe_unused]] WidgetIndex_t widgetIndex, const WidgetId id)
        {
            switch (id)
            {
                case Widx::kDecreaseArea:
                {
                    _adjustToolSize--;
                    if (_adjustToolSize < 1)
                    {
                        _adjustToolSize = 1;
                    }
                    _adjustWaterToolSize = _adjustToolSize;
                    self.invalidate();
                    break;
                }

                case Widx::kIncreaseArea:
                {
                    _adjustToolSize++;
                    if (_adjustToolSize > 64)
                    {
                        _adjustToolSize = 64;
                    }
                    _adjustWaterToolSize = _adjustToolSize;
                    self.invalidate();
                    break;
                }
            }
        }

        static void setAdjustCost(uint32_t raiseCost, uint32_t lowerCost)
        {
            if (_raiseWaterCost == raiseCost)
            {
                if (_lowerWaterCost == lowerCost)
                {
                    return;
                }
            }

            _raiseWaterCost = raiseCost;
            _lowerWaterCost = lowerCost;

            WindowManager::invalidate(WindowType::terraform);
        }

        static uint32_t raiseWater(GameCommands::Flags flags);
        static uint32_t lowerWater(GameCommands::Flags flags);

        // 0x004BCDB4
        static void onToolUpdate([[maybe_unused]] Window& self, const WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id, const int16_t x, const int16_t y)
        {
            if (widgetIndex != Common::widx::panel)
            {
                return;
            }
            World::mapInvalidateSelectionRect();

            if (ToolManager::getToolCursor() != CursorId::upDownArrow)
            {
                World::resetMapSelectionFlag(World::MapSelectionFlags::enable);

                auto res = ViewportInteraction::getMapCoordinatesFromPos(x, y, ~(ViewportInteraction::InteractionItemFlags::surface | ViewportInteraction::InteractionItemFlags::water));
                auto& interaction = res.first;
                if (interaction.type == ViewportInteraction::InteractionItem::noInteraction)
                {
                    setAdjustCost(GameCommands::kFailure, GameCommands::kFailure);
                    return;
                }
                if (!setMapSelectionTiles(interaction.pos + World::Pos2(16, 16), MapSelectionType::fullWater, _adjustToolSize))
                {
                    // no change in selection
                    return;
                }
            }
            else
            {
                if (!World::hasMapSelectionFlag(World::MapSelectionFlags::enable))
                {
                    return;
                }
            }

            if (SceneManager::isEditorMode())
            {
                setAdjustCost(GameCommands::kFailure, GameCommands::kFailure);
            }
            else
            {
                setAdjustCost(raiseWater(GameCommands::Flags::none), lowerWater(GameCommands::Flags::none));
            }
        }

        // 0x004BCDCA
        static void onToolDown([[maybe_unused]] Window& self, const WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id, [[maybe_unused]] const int16_t x, [[maybe_unused]] const int16_t y)
        {
            if (widgetIndex != Common::widx::panel)
            {
                return;
            }
            if (!World::hasMapSelectionFlag(World::MapSelectionFlags::enable))
            {
                return;
            }

            ToolManager::setToolCursor(CursorId::upDownArrow);
        }

        static uint32_t raiseWater(GameCommands::Flags flags)
        {
            if (hasFlags(flags, GameCommands::Flags::apply))
            {
                Common::sub_4A69DD();
                GameCommands::setErrorTitle(StringIds::error_cant_raise_water_here);
            }

            auto [pointA, pointB] = World::getMapSelectionArea();
            GameCommands::RaiseWaterArgs args{};
            args.pointA = pointA;
            args.pointB = pointB;
            return GameCommands::doCommand(args, flags);
        }

        static uint32_t lowerWater(GameCommands::Flags flags)
        {
            if (hasFlags(flags, GameCommands::Flags::apply))
            {
                Common::sub_4A69DD();
                GameCommands::setErrorTitle(StringIds::error_cant_raise_water_here);
            }

            auto [pointA, pointB] = World::getMapSelectionArea();
            GameCommands::LowerWaterArgs args{};
            args.pointA = pointA;
            args.pointB = pointB;
            return GameCommands::doCommand(args, flags);
        }

        // 0x004BCDBF
        static void toolDrag([[maybe_unused]] Window& self, const WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id, const int16_t x, const int16_t y)
        {
            if (widgetIndex != Common::widx::panel)
            {
                return;
            }

            auto window = WindowManager::findAt(x, y);
            if (window == nullptr)
            {
                return;
            }

            WidgetIndex_t newWidgetIndex = window->findWidgetAt(x, y);
            if (newWidgetIndex == kWidgetIndexNull)
            {
                return;
            }

            auto widget = window->widgets[newWidgetIndex];
            if (widget.type != WidgetType::viewport)
            {
                return;
            }

            auto viewport = window->viewports[0];
            if (viewport == nullptr)
            {
                return;
            }

            auto zoom = viewport->zoom;

            auto dY = -zoom.applyInversedTo(16);
            if (dY == 0)
            {
                dY = -1;
            }

            auto deltaY = y - Input::getDragLastLocation().y;
            auto flags = Flags::apply;

            if (deltaY <= dY)
            {
                Input::setDragLastLocation(Input::getDragLastLocation() + Ui::Point{ 0, dY });
                raiseWater(flags);
            }
            else
            {
                dY = -dY;
                if (deltaY < dY)
                {
                    return;
                }
                Input::setDragLastLocation(Input::getDragLastLocation() + Ui::Point{ 0, dY });
                lowerWater(flags);
            }
            _raiseWaterCost = GameCommands::kFailure;
            _lowerWaterCost = GameCommands::kFailure;
        }

        // 0x004BCDE8
        static void toolUp([[maybe_unused]] Window& self, const WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id, [[maybe_unused]] const int16_t x, [[maybe_unused]] const int16_t y)
        {
            if (widgetIndex == Common::widx::panel)
            {
                World::mapInvalidateSelectionRect();

                World::resetMapSelectionFlag(World::MapSelectionFlags::enable);
                ToolManager::setToolCursor(CursorId::waterTool);
            }
        }

        // 0x004BCC6D
        static void prepareDraw(Window& self)
        {
            Common::prepareDraw(self);

            self.activatedWidgets |= (1ULL << widx::tool_area);

            if (_adjustToolSize <= 10)
            {
                self.widgets[widx::tool_area].image = _adjustToolSize + ImageIds::tool_area;
            }
            else
            {
                self.widgets[widx::tool_area].image = Widget::kContentNull;
            }

            Widget::leftAlignTabs(self, Common::widx::tab_clear_area, Common::widx::tab_build_walls);
        }

        // 0x004BCCFF
        static void draw(Window& self, Gfx::DrawingContext& drawingCtx)
        {
            auto tr = Gfx::TextRenderer(drawingCtx);

            self.draw(drawingCtx);
            Common::drawTabs(self, drawingCtx);

            auto& toolArea = self.widgets[widx::tool_area];

            // Draw as a number if we can't fit a sprite
            if (_adjustToolSize > 10)
            {
                auto xPos = toolArea.midX();
                auto yPos = toolArea.midY() - 5;
                auto point = Point(xPos, yPos);

                FormatArguments args{};
                args.push<uint16_t>(_adjustToolSize);
                tr.drawStringCentred(point, Colour::black, StringIds::tile_inspector_coord, args);
            }

            auto xPos = toolArea.midX();
            auto yPos = toolArea.bottom + 5;

            if (_raiseWaterCost != GameCommands::kFailure)
            {
                if (_raiseWaterCost != 0)
                {
                    FormatArguments args{};
                    args.push<uint32_t>(_raiseWaterCost);

                    auto point = Point(xPos, yPos);
                    tr.drawStringCentred(point, Colour::black, StringIds::increase_height_cost, args);
                }
            }

            yPos += 10;

            if (_lowerWaterCost != GameCommands::kFailure)
            {
                if (_lowerWaterCost != 0)
                {
                    FormatArguments args{};
                    args.push<uint32_t>(_lowerWaterCost);

                    auto point = Point(xPos, yPos);
                    tr.drawStringCentred(point, Colour::black, StringIds::decrease_height_cost, args);
                }
            }
        }

        static constexpr WindowEventList kEvents = {
            .onClose = onClose,
            .onMouseUp = Common::onMouseUp,
            .onMouseDown = onMouseDown,
            .onTick = Common::onTick,
            .onToolUpdate = onToolUpdate,
            .onToolDown = onToolDown,
            .toolDrag = toolDrag,
            .toolUp = toolUp,
            .prepareDraw = prepareDraw,
            .draw = draw,
            .applyTheme = Common::applyTheme,
        };

        static const WindowEventList& getEvents()
        {
            return kEvents;
        }
    }

    namespace BuildWalls
    {
        static constexpr Ui::Size kWindowSize = { 418, 108 };

        static constexpr uint8_t kColumnWidth = 40;
        static constexpr uint8_t kRowHeight = 48;
        static constexpr uint8_t kColsPerRow = 10;

        enum widx
        {
            scrollview = 9,
        };

        namespace Widx
        {
            constexpr WidgetId kScrollview{ "scrollview" };
        }

        const uint64_t holdableWidgets = 0;

        static constexpr auto widgets = makeWidgets(
            Common::makeCommonWidgets(418, 108, StringIds::title_build_walls),
            Widgets::ScrollView(Widx::kScrollview, { 2, 45 }, { 391, kRowHeight }, WindowColour::secondary, Scrollbars::vertical)

        );

        // 0x004BC506
        static void updateActiveThumb(Window& self)
        {
            int32_t scrollWidth = 0, scrollHeight = 0;
            self.callGetScrollSize(0, scrollWidth, scrollHeight);
            self.scrollAreas[0].contentHeight = scrollHeight;

            auto activeCell = 0;
            for (; activeCell <= self.rowCount; activeCell++)
            {
                if (self.rowInfo[activeCell] == self.rowHover)
                {
                    break;
                }
            }

            if (activeCell >= self.rowCount)
            {
                activeCell = 0;
            }

            auto focusRow = activeCell / kColsPerRow;
            auto offsetY = focusRow * kRowHeight;

            self.scrollAreas[0].contentOffsetY = offsetY;
            Ui::ScrollView::updateThumbs(self, widx::scrollview);
        }

        // 0x004BB6D5
        static void refreshWallList(Window& self)
        {
            auto wallCount = 0;
            for (uint16_t i = 0; i < ObjectManager::getMaxObjects(ObjectType::wall); i++)
            {
                auto wallObj = ObjectManager::get<WallObject>(i);
                if (wallObj == nullptr)
                {
                    continue;
                }
                self.rowInfo[wallCount] = i;
                wallCount++;
            }

            self.rowCount = wallCount;
            auto rowHover = -1;

            if (getGameState().defaultWallObjectId != 0xFF)
            {
                for (auto i = 0; i < self.rowCount; i++)
                {
                    if (getGameState().defaultWallObjectId == self.rowInfo[i])
                    {
                        rowHover = getGameState().defaultWallObjectId;
                        break;
                    }
                }
            }

            if (rowHover == -1 && self.rowCount != 0)
            {
                rowHover = self.rowInfo[0];
            }

            self.rowHover = rowHover;

            updateActiveThumb(self);
        }

        static void removeWallGhost();

        // 0x004BC21C
        static void onClose([[maybe_unused]] Window& self)
        {
            removeWallGhost();
            Ui::Windows::Main::hideGridlines();
        }

        // 0x004BBCBF
        static void tabReset(Window& self)
        {
            ToolManager::toolSet(self, Common::widx::panel, CursorId::placeFence);
            Input::setFlag(Input::Flags::flag6);
            _terraformGhostPlacedFlags = Common::GhostPlacedFlags::none;
            self.rowCount = 0;
            self.rowHover = -1;
            refreshWallList(self);
        }

        // 0x004BC44B
        static void onResize(Window& self)
        {
            updateActiveThumb(self);
        }

        // 0x004BC23D
        static void onTick(Window& self)
        {
            if (!Input::hasFlag(Input::Flags::toolActive))
            {
                WindowManager::close(&self);
                return;
            }

            if (ToolManager::getToolWindowType() != WindowType::terraform)
            {
                WindowManager::close(&self);
                return;
            }

            if (!Input::hasFlag(Input::Flags::rightMousePressed))
            {
                auto cursor = Input::getMouseLocation();
                Window* activeWindow = WindowManager::findAt(cursor.x, cursor.y);
                if (activeWindow == &self)
                {
                    auto xPos = cursor.x - self.x;
                    auto yPos = cursor.y - self.y;
                    if ((yPos < 42) || (xPos + 26 <= self.width))
                    {
                        auto activeWidget = self.findWidgetAt(cursor.x, cursor.y);
                        if (activeWidget > Common::widx::panel)
                        {
                            self.expandContentCounter += 1;
                            if (self.expandContentCounter >= 8)
                            {
                                auto newHeight = std::min(self.scrollAreas[0].contentHeight - 1 + 60, 562);
                                if (Ui::height() < 600)
                                {
                                    newHeight = std::min(newHeight, 358);
                                }
                                self.setSizeFixed({ kWindowSize.width, newHeight });
                            }
                            else
                            {
                                if (Input::state() != Input::State::scrollLeft)
                                {
                                    self.setSizeFixed(kWindowSize);
                                }
                            }
                        }
                    }
                }
                else
                {
                    self.expandContentCounter = 0;
                    if (Input::state() != Input::State::scrollLeft)
                    {
                        self.setSizeFixed(kWindowSize);
                    }
                }
            }
            self.frameNo++;

            self.callPrepareDraw();
            WindowManager::invalidateWidget(WindowType::terraform, self.number, self.currentTab + Common::widx::tab_clear_area);
        }

        // 0x004BC377
        static void onHandleInputBegin(Window& self)
        {
            if (self.var_846 != 0xFFFFU)
            {
                self.var_846 = 0xFFFFU;
                self.invalidate();
            }
        }

        // 0x004BD297 (bits of)
        static void removeWallGhost()
        {
            if ((_terraformGhostPlacedFlags & Common::GhostPlacedFlags::wall) != Common::GhostPlacedFlags::none)
            {
                _terraformGhostPlacedFlags = _terraformGhostPlacedFlags & ~Common::GhostPlacedFlags::wall;
                GameCommands::WallRemovalArgs args;
                args.pos = World::Pos3((_terraformGhostPos).x, (_terraformGhostPos).y, _terraformGhostBaseZ * World::kSmallZStep);
                args.rotation = _terraformGhostRotation;
                GameCommands::doCommand(args, GameCommands::Flags::apply | GameCommands::Flags::noErrorWindow | GameCommands::Flags::noPayment | GameCommands::Flags::ghost);
            }
        }

        // 0x004BD4C8
        static void placeWallGhost(const GameCommands::WallPlacementArgs& placementArgs)
        {
            removeWallGhost();

            if (GameCommands::doCommand(placementArgs, GameCommands::Flags::apply | GameCommands::Flags::noErrorWindow | GameCommands::Flags::noPayment | GameCommands::Flags::ghost) != GameCommands::kFailure)
            {
                _terraformGhostPos = placementArgs.pos;
                _terraformGhostRotation = placementArgs.rotation;
                _terraformGhostType = placementArgs.type;
                _terraformGhostBaseZ = getLegacyReturnState().lastPlacedWall->baseZ();
                _terraformGhostPlacedFlags |= Common::GhostPlacedFlags::wall;
            }
        }

        // 0x004BD48E
        static std::optional<GameCommands::WallPlacementArgs> getWallPlacementArgsFromCursor(const int16_t x, const int16_t y)
        {
            auto* self = WindowManager::find(WindowType::terraform);
            if (self == nullptr)
            {
                return {};
            }

            auto res = ViewportInteraction::getSurfaceLocFromUi({ x, y });
            if (!res)
            {
                return {};
            }

            if (self->rowHover == -1)
            {
                return {};
            }

            GameCommands::WallPlacementArgs args;
            // 0 for Z value means game command finds first available height
            args.pos = World::Pos3(res->first.x & 0xFFE0, res->first.y & 0xFFE0, 0);
            args.type = self->rowHover;
            args.rotation = World::getSideFromPos(res->first);
            args.primaryColour = Colour::black;
            args.secondaryColour = Colour::black;
            args.tertiaryColour = Colour::black;
            return { args };
        }

        // 0x004BC227
        static void onToolUpdate([[maybe_unused]] Window& self, const WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id, const int16_t x, const int16_t y)
        {
            if (widgetIndex != Common::widx::panel)
            {
                return;
            }
            World::mapInvalidateSelectionRect();
            World::resetMapSelectionFlag(World::MapSelectionFlags::enable);
            auto placementArgs = getWallPlacementArgsFromCursor(x, y);
            if (!placementArgs)
            {
                removeWallGhost();
                return;
            }

            auto cornerValue = enumValue(MapSelectionType::edge0) + placementArgs->rotation;
            World::setMapSelectionFlags(World::MapSelectionFlags::enable);
            World::setMapSelectionCorner(static_cast<MapSelectionType>(cornerValue));
            World::setMapSelectionArea(placementArgs->pos, placementArgs->pos);
            World::mapInvalidateSelectionRect();

            if ((_terraformGhostPlacedFlags & Common::GhostPlacedFlags::wall) != Common::GhostPlacedFlags::none)
            {
                if (_terraformGhostPos == placementArgs->pos && _terraformGhostRotation == placementArgs->rotation && _terraformGhostType == placementArgs->type)
                {
                    return;
                }
            }

            removeWallGhost();
            _terraformGhostRotation = placementArgs->rotation;
            placeWallGhost(*placementArgs);
        }

        // 0x004BC232
        static void onToolDown([[maybe_unused]] Window& self, const WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id, const int16_t x, const int16_t y)
        {
            if (widgetIndex != Common::widx::panel)
            {
                return;
            }
            removeWallGhost();
            auto placementArgs = getWallPlacementArgsFromCursor(x, y);
            if (placementArgs)
            {
                GameCommands::setErrorTitle(StringIds::error_cant_build_this_here);
                if (GameCommands::doCommand(*placementArgs, GameCommands::Flags::apply) != GameCommands::kFailure)
                {
                    Audio::playSound(Audio::SoundId::construct, Audio::ChannelId::effects, GameCommands::getPosition());
                }
            }
        }

        static void onToolAbort([[maybe_unused]] Window& self, [[maybe_unused]] const WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id)
        {
            removeWallGhost();
        }

        // 0x004BC359
        static void getScrollSize(Window& self, [[maybe_unused]] uint32_t scrollIndex, [[maybe_unused]] int32_t& scrollWidth, int32_t& scrollHeight)
        {
            scrollWidth = kColumnWidth * kColsPerRow;
            scrollHeight = (self.rowCount + (kColsPerRow - 1)) / kColsPerRow;
            if (scrollHeight == 0)
            {
                scrollHeight += 1;
            }
            scrollHeight *= kRowHeight;
        }

        static int getRowIndex(int16_t x, int16_t y)
        {
            return (x / kColumnWidth) + (y / kRowHeight) * kColsPerRow;
        }

        // 0x004BC3D3
        static void scrollMouseDown(Window& self, int16_t x, int16_t y, [[maybe_unused]] uint8_t scroll_index)
        {
            auto index = getRowIndex(x, y);

            for (auto i = 0; i < self.rowCount; i++)
            {
                auto rowInfo = self.rowInfo[i];
                index--;
                if (index < 0)
                {
                    self.rowHover = rowInfo;
                    getGameState().defaultWallObjectId = static_cast<uint8_t>(rowInfo);

                    int32_t pan = (self.width >> 1) + self.x;
                    Audio::playSound(Audio::SoundId::clickDown, Audio::ChannelId::ui, pan);
                    self.expandContentCounter = -16;
                    self.invalidate();
                    break;
                }
            }
        }

        // 0x004BC390
        static void scrollMouseOver(Window& self, int16_t x, int16_t y, [[maybe_unused]] uint8_t scroll_index)
        {
            auto index = getRowIndex(x, y);
            uint16_t rowInfo = 0xFFFF;
            auto i = 0;

            for (; i < self.rowCount; i++)
            {
                rowInfo = self.rowInfo[i];
                index--;
                if (index < 0)
                {
                    break;
                }
            }
            if (i >= self.rowCount)
            {
                rowInfo = 0xFFFF;
            }
            self.var_846 = rowInfo;
            self.invalidate();
        }

        // 0x004BC212
        static std::optional<FormatArguments> tooltip([[maybe_unused]] Window& self, [[maybe_unused]] WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id)
        {
            FormatArguments args{};
            args.push(StringIds::tooltip_scroll_walls_list);
            return args;
        }

        // 0x004BC029
        static void prepareDraw(Window& self)
        {
            Common::prepareDraw(self);

            self.widgets[widx::scrollview].right = self.width - 4;
            self.widgets[widx::scrollview].bottom = self.height - 14;

            Widget::leftAlignTabs(self, Common::widx::tab_clear_area, Common::widx::tab_build_walls);
        }

        // 0x004BC0C2
        static void draw(Window& self, Gfx::DrawingContext& drawingCtx)
        {
            auto tr = Gfx::TextRenderer(drawingCtx);

            self.draw(drawingCtx);
            Common::drawTabs(self, drawingCtx);

            auto wallId = self.var_846;
            if (wallId == 0xFFFF)
            {
                wallId = self.rowHover;
                if (wallId == 0xFFFF)
                {
                    return;
                }
            }

            auto wallObj = ObjectManager::get<WallObject>(wallId);
            auto xPos = 3;
            auto yPos = self.height - 13;
            auto width = self.width - 19;
            auto point = Point(xPos, yPos);

            FormatArguments args{};
            args.push(wallObj->name);

            tr.drawStringLeftClipped(point, width, Colour::black, StringIds::black_stringid, args);
        }

        // 0x004BC11C
        static void drawScroll(Window& self, Gfx::DrawingContext& drawingCtx, [[maybe_unused]] uint32_t scrollIndex)
        {
            const auto& rt = drawingCtx.currentRenderTarget();

            auto shade = Colours::getShade(self.getColour(WindowColour::secondary).c(), 3);
            drawingCtx.clear(shade);

            uint16_t xPos = 0;
            uint16_t yPos = 0;
            for (uint16_t i = 0; i < self.rowCount; i++)
            {
                if (self.rowInfo[i] != self.rowHover)
                {
                    if (self.rowInfo[i] == self.var_846)
                    {
                        drawingCtx.drawRectInset(xPos, yPos, kColumnWidth, kRowHeight, self.getColour(WindowColour::secondary), Gfx::RectInsetFlags::colourLight);
                    }
                }
                else
                {
                    drawingCtx.drawRectInset(xPos, yPos, kColumnWidth, kRowHeight, self.getColour(WindowColour::secondary), (Gfx::RectInsetFlags::colourLight | Gfx::RectInsetFlags::borderInset));
                }

                auto wallObj = ObjectManager::get<WallObject>(self.rowInfo[i]);

                auto clipped = Gfx::clipRenderTarget(rt, Ui::Rect(xPos + 1, yPos + 1, kColumnWidth - 2, kRowHeight - 2));
                if (clipped)
                {
                    drawingCtx.pushRenderTarget(*clipped);

                    drawingCtx.drawImage(ZoomLevel::full, kColumnWidth - 6, kRowHeight - 20, wallObj->sprite);

                    drawingCtx.popRenderTarget();
                }

                xPos += kColumnWidth;

                if (xPos >= kColumnWidth * kColsPerRow) // full row
                {
                    xPos = 0;
                    yPos += kRowHeight;
                }
            }
        }

        static constexpr WindowEventList kEvents = {
            .onClose = onClose,
            .onMouseUp = Common::onMouseUp,
            .onResize = onResize,
            .onTick = onTick,
            .onHandleInputBegin = onHandleInputBegin,
            .onToolUpdate = onToolUpdate,
            .onToolDown = onToolDown,
            .onToolAbort = onToolAbort,
            .getScrollSize = getScrollSize,
            .scrollMouseDown = scrollMouseDown,
            .scrollMouseOver = scrollMouseOver,
            .tooltip = tooltip,
            .prepareDraw = prepareDraw,
            .draw = draw,
            .drawScroll = drawScroll,
            .applyTheme = Common::applyTheme,
        };

        static const WindowEventList& getEvents()
        {
            return kEvents;
        }
    }

    namespace Common
    {
        struct TabInformation
        {
            std::span<const Widget> widgets;
            const widx widgetIndex;
            const WindowEventList& events;
            const uint64_t holdableWidgets;
            const Size windowSize;
        };

        // clang-format off
        static TabInformation tabInformationByTabOffset[] = {
            { ClearArea::widgets,   widx::tab_clear_area,   ClearArea::getEvents(),   ClearArea::holdableWidgets,   { ClearArea::kFrameWidth, ClearArea::kFrameHeight } },
            { AdjustLand::widgets,  widx::tab_adjust_land,  AdjustLand::getEvents(),  AdjustLand::holdableWidgets,  { 161, 140 } },
            { AdjustWater::widgets, widx::tab_adjust_water, AdjustWater::getEvents(), AdjustWater::holdableWidgets, { 161, 115 } },
            { PlantTrees::widgets,  widx::tab_plant_trees,  PlantTrees::getEvents(),  PlantTrees::holdableWidgets,  PlantTrees::kWindowSize },
            { BuildWalls::widgets,  widx::tab_build_walls,  BuildWalls::getEvents(),  BuildWalls::holdableWidgets,  BuildWalls::kWindowSize },
        };
        // clang-format on

        // 0x004BC78A, 0x004BCB0B
        static void onTick(Window& self)
        {
            if (!Input::hasFlag(Input::Flags::toolActive))
            {
                WindowManager::close(&self);
                return;
            }

            if (ToolManager::getToolWindowType() != WindowType::terraform)
            {
                WindowManager::close(&self);
                return;
            }

            self.frameNo++;
            self.callPrepareDraw();
            WindowManager::invalidateWidget(WindowType::terraform, self.number, self.currentTab + Common::widx::tab_clear_area);
        }

        // 0x004BCD82
        static void onMouseUp(Window& self, WidgetIndex_t widgetIndex, const WidgetId id)
        {
            switch (id)
            {
                case Common::Widx::kCloseButton:
                    WindowManager::close(&self);
                    break;

                case Common::Widx::kTabAdjustLand:
                case Common::Widx::kTabAdjustWater:
                case Common::Widx::kTabBuildWalls:
                case Common::Widx::kTabClearArea:
                case Common::Widx::kTabPlantTrees:
                    Common::switchTab(self, widgetIndex);
                    break;
            }
        }

        static void prepareDraw(Window& self)
        {
            // Activate the current tab..
            self.activatedWidgets &= ~((1ULL << tab_adjust_land) | (1ULL << tab_adjust_water) | (1ULL << tab_build_walls) | (1ULL << tab_clear_area) | (1ULL << tab_plant_trees));
            self.activatedWidgets |= (1ULL << tabInformationByTabOffset[self.currentTab].widgetIndex);

            self.widgets[widx::frame].right = self.width - 1;
            self.widgets[widx::frame].bottom = self.height - 1;

            self.widgets[widx::panel].right = self.width - 1;
            self.widgets[widx::panel].bottom = self.height - 1;

            self.widgets[widx::caption].right = self.width - 2;

            self.widgets[widx::close_button].left = self.width - 15;
            self.widgets[widx::close_button].right = self.width - 3;
        }

        // 0x004BCF7F
        void drawTabs(Window& self, Gfx::DrawingContext& drawingCtx)
        {
            auto skin = ObjectManager::get<InterfaceSkinObject>();

            // Clear Land Tab
            {
                uint32_t imageId = skin->img;
                imageId += InterfaceSkin::ImageIds::toolbar_menu_bulldozer;

                Widget::drawTab(self, drawingCtx, imageId, widx::tab_clear_area);
            }
            // Adjust Land Tab
            {
                auto landObj = ObjectManager::get<LandObject>(getGameState().defaultLandObjectId);
                uint32_t imageId = landObj->mapPixelImage + Land::ImageIds::toolbar_terraform_land;

                Widget::drawTab(self, drawingCtx, imageId, widx::tab_adjust_land);
            }
            // Adjust Water Tab
            {
                auto waterObj = ObjectManager::get<WaterObject>();
                uint32_t imageId = waterObj->image + Water::ImageIds::kToolbarTerraformWater;
                if (self.currentTab == widx::tab_adjust_water - widx::tab_clear_area)
                {
                    imageId += (self.frameNo / 2) % 16;
                }

                Widget::drawTab(self, drawingCtx, imageId, widx::tab_adjust_water);
            }
            // Plant Trees Tab
            {
                uint32_t imageId = skin->img;
                imageId += InterfaceSkin::ImageIds::toolbar_menu_plant_trees;

                Widget::drawTab(self, drawingCtx, imageId, widx::tab_plant_trees);
            }
            // Build Walls Tab
            {
                uint32_t imageId = skin->img;
                imageId += InterfaceSkin::ImageIds::toolbar_menu_build_walls;

                Widget::drawTab(self, drawingCtx, imageId, widx::tab_build_walls);
            }
        }

        // 0x004BBB2B
        static void switchTab(Window& self, WidgetIndex_t widgetIndex)
        {
            if (ToolManager::isToolActive(self.type, self.number))
            {
                ToolManager::toolCancel();
            }

            self.currentTab = widgetIndex - widx::tab_clear_area;
            self.frameNo = 0;

            self.viewportRemove(0);

            const auto& tabInfo = tabInformationByTabOffset[widgetIndex - widx::tab_clear_area];

            self.holdableWidgets = tabInfo.holdableWidgets;
            self.eventHandlers = &tabInfo.events;
            self.activatedWidgets = 0;
            self.setWidgets(tabInfo.widgets);

            self.disabledWidgets = 0;
            self.invalidate();

            self.setSizeFixed(tabInfo.windowSize);

            switch (widgetIndex)
            {
                case Common::widx::tab_adjust_land:
                    AdjustLand::tabReset(self);
                    break;

                case Common::widx::tab_adjust_water:
                    AdjustWater::tabReset(self);
                    break;

                case Common::widx::tab_build_walls:
                    BuildWalls::tabReset(self);
                    break;

                case Common::widx::tab_clear_area:
                    ClearArea::tabReset(self);
                    break;

                case Common::widx::tab_plant_trees:
                    PlantTrees::tabReset(self);
                    break;
            }

            self.callOnResize();
            self.callPrepareDraw();
            self.initScrollWidgets();
            self.invalidate();
            self.moveInsideScreenEdges();
        }

        // 0x004A69DD
        static void sub_4A69DD()
        {
            auto* window = WindowManager::find(WindowType::construction);
            if (window != nullptr)
            {
                Ui::Windows::Construction::removeConstructionGhosts();
            }
        }
    }

    // 0x004BB566
    void openClearArea()
    {
        auto terraformWindow = open();
        terraformWindow->callOnMouseUp(Common::widx::tab_clear_area, terraformWindow->widgets[Common::widx::tab_clear_area].id);
    }

    // 0x004BB546
    void openAdjustLand()
    {
        auto terraformWindow = open();
        terraformWindow->callOnMouseUp(Common::widx::tab_adjust_land, terraformWindow->widgets[Common::widx::tab_adjust_land].id);
    }

    // 0x004BB556
    void openAdjustWater()
    {
        auto terraformWindow = open();
        terraformWindow->callOnMouseUp(Common::widx::tab_adjust_water, terraformWindow->widgets[Common::widx::tab_adjust_water].id);
    }

    // 0x004BB4A3
    void openPlantTrees()
    {
        auto terraformWindow = open();
        terraformWindow->callOnMouseUp(Common::widx::tab_plant_trees, terraformWindow->widgets[Common::widx::tab_plant_trees].id);
    }

    // 0x004BB576
    void openBuildWalls()
    {
        auto terraformWindow = open();
        terraformWindow->callOnMouseUp(Common::widx::tab_build_walls, terraformWindow->widgets[Common::widx::tab_build_walls].id);
    }

    bool rotate(Window& self)
    {
        if (self.currentTab == Common::widx::tab_plant_trees - Common::widx::tab_clear_area)
        {
            if (!self.isDisabled(PlantTrees::widx::rotate_object))
            {
                if (!self.widgets[PlantTrees::widx::rotate_object].hidden)
                {
                    self.callOnMouseUp(PlantTrees::widx::rotate_object, self.widgets[PlantTrees::widx::rotate_object].id);
                    return true;
                }
            }
        }

        return false;
    }

    void setAdjustLandToolSize(uint8_t size)
    {
        _adjustLandToolSize = size;
    }

    void setAdjustWaterToolSize(uint8_t size)
    {
        _adjustWaterToolSize = size;
    }

    void setClearAreaToolSize(uint8_t size)
    {
        _clearAreaToolSize = size;
    }

    void setLastPlacedTree(World::TreeElement* elTree)
    {
        _lastPlacedTree = elTree;
    }

    // 0x004BAEC4
    void resetDefaultObjectIds()
    {
        _treeRotation = 2;

        auto& gameState = getGameState();
        gameState.defaultTreeObjectId = 0xFF;
        gameState.defaultWallObjectId = 0xFF;
    }
}
