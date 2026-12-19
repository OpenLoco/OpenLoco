#include "Config.h"
#include "Date.h"
#include "GameCommands/GameCommands.h"
#include "Graphics/Colour.h"
#include "Graphics/Gfx.h"
#include "Graphics/ImageIds.h"
#include "Graphics/TextRenderer.h"
#include "Input.h"
#include "Intro.h"
#include "Localisation/FormatArguments.hpp"
#include "Localisation/StringIds.h"
#include "Objects/CompetitorObject.h"
#include "Objects/InterfaceSkinObject.h"
#include "Objects/ObjectManager.h"
#include "OpenLoco.h"
#include "Ui.h"
#include "Ui/Dropdown.h"
#include "Ui/ToolTip.h"
#include "Ui/Widget.h"
#include "Ui/Widgets/ImageButtonWidget.h"
#include "Ui/Widgets/Wt3Widget.h"
#include "Ui/WindowManager.h"
#include "World/Company.h"
#include "World/CompanyManager.h"
#include <map>

namespace OpenLoco::Ui::Windows::CompanyInfoPanel
{
    static constexpr Ui::Size kWindowSize = { 140, 27 };

    enum widx
    {
        outer_frame,
        inner_frame,
        competitor,
        company_value,
        performanceIndex
    };

    namespace Widx
    {
        constexpr WidgetId kOuterFrame{ "outer_frame" };
        constexpr WidgetId kInnerFrame{ "inner_frame" };
        constexpr WidgetId kPlayer{ "competitor" };
        constexpr WidgetId kCompanyValue{ "company_value" };
        constexpr WidgetId kPerformanceIndex{ "performanceIndex" };
    }

    static void performanceIndexMouseUp();
    static void companyValueTooltip(FormatArguments& args);
    static void performanceIndexTooltip(FormatArguments& args);
    static void companyValueMouseUp();

    // 0x00509d08
    static constexpr auto _widgets = makeWidgets(
        Widgets::Wt3Widget(Widx::kOuterFrame, { 0, 0 }, kWindowSize + Size{ 0, 2 }, WindowColour::primary),
        Widgets::Wt3Widget(Widx::kInnerFrame, { 2, 2 }, kWindowSize - Size{ 4, 2 }, WindowColour::primary),
        Widgets::ImageButton(Widx::kPlayer, { 1, 1 }, { 26, 26 }, WindowColour::primary),
        Widgets::ImageButton(Widx::kCompanyValue, { 27, 2 }, { 111, 12 }, WindowColour::primary, Widget::kContentNull, StringIds::tooltip_company_value),
        Widgets::ImageButton(Widx::kPerformanceIndex, { 27, 14 }, { 111, 12 }, WindowColour::primary, Widget::kContentNull, StringIds::tooltip_performance_index)

    );

    std::vector<const Company*> _sortedCompanies;

    // 0x43AA4C
    static void competitorMouseDown(Ui::Window& self, WidgetIndex_t widgetIndex)
    {
        _sortedCompanies.clear();

        for (const auto& c : CompanyManager::companies())
        {
            _sortedCompanies.push_back(&c);
        }

        sort(
            _sortedCompanies.begin(),
            _sortedCompanies.end(),
            [](const Company* a, const Company* b) {
                return a->performanceIndex > b->performanceIndex;
            });

        const StringId positionArray[15] = {
            StringIds::position_1st,
            StringIds::position_2nd,
            StringIds::position_3rd,
            StringIds::position_4th,
            StringIds::position_5th,
            StringIds::position_6th,
            StringIds::position_7th,
            StringIds::position_8th,
            StringIds::position_9th,
            StringIds::position_10th,
            StringIds::position_11th,
            StringIds::position_12th,
            StringIds::position_13th,
            StringIds::position_14th,
            StringIds::position_15th,
        };

        int index = 0;
        auto highlightIndex = -1;
        for (auto company : _sortedCompanies)
        {
            auto competitorObj = ObjectManager::get<CompetitorObject>(company->competitorId);

            auto args = FormatArguments();
            args.push(positionArray[index]);
            args.push(Gfx::recolour(competitorObj->images[enumValue(company->ownerEmotion)], company->mainColours.primary));
            args.push(company->name);
            args.push<uint16_t>(0); // Needed after a user string id
            formatPerformanceIndex(company->performanceIndex, args);

            Dropdown::add(index, StringIds::dropdown_company_performance, args);

            if (CompanyManager::isPlayerCompany(company->id()))
            {
                highlightIndex = index;
            }

            index++;
        }

        Dropdown::add(index++, StringIds::dropdown_companies_list, ImageIds::company_list_dropdown_icon);
        Dropdown::showBelow(&self, widgetIndex, index, 25, (1 << 6));
        if (highlightIndex != -1)
        {
            Dropdown::setHighlightedItem(highlightIndex);
        }

        Dropdown::setFlags(Dropdown::Flags::unk2);
    }

    // 0x43AB87
    static void competitorDropdownClick(int16_t itemIndex)
    {
        if (itemIndex == -1)
        {
            itemIndex = Dropdown::getHighlightedItem();
        }

        // If its index is bigger than the list then its the company list extra item
        if (static_cast<uint16_t>(itemIndex) >= _sortedCompanies.size())
        {
            CompanyList::open();
        }
        else
        {
            auto company = _sortedCompanies[itemIndex];
            if (!company->empty())
            {
                CompanyWindow::open(company->id());
            }
        }
    }

    static const WindowEventList& getEvents();

    // 0x00438BC7
    Window* open()
    {
        auto* window = WindowManager::createWindow(
            WindowType::companyInfoPanel,
            { 0, Ui::height() - kWindowSize.height },
            kWindowSize,
            Ui::WindowFlags::stickToFront | Ui::WindowFlags::transparent | Ui::WindowFlags::noBackground,
            getEvents());
        window->setWidgets(_widgets);
        window->var_854 = 0;
        window->initScrollWidgets();

        return window;
    }

    static void applyTheme(Window& self)
    {
        auto* skin = ObjectManager::get<InterfaceSkinObject>();
        if (skin != nullptr)
        {
            self.setColour(WindowColour::primary, AdvancedColour(skin->companyInfoPanelColour).translucent());
            self.setColour(WindowColour::secondary, AdvancedColour(skin->companyInfoPanelColour).translucent());
        }
    }

    // 0x004393E7
    static void prepareDraw(Window& window)
    {
        window.widgets[widx::inner_frame].hidden = true;
    }

    // 0x43944B
    static void draw(Ui::Window& window, Gfx::DrawingContext& drawingCtx)
    {
        using Config::ToolbarLayout;
        const auto layout = Config::get().toolbarLayout;
        const bool infoPanelsOnTop = layout == ToolbarLayout::panelsOnTop || layout == ToolbarLayout::allCombined;
        auto offsetY = infoPanelsOnTop ? -2 : 1;
        auto height = infoPanelsOnTop ? 0 : -2;

        Widget& frame = window.widgets[widx::outer_frame];
        drawingCtx.drawRect(frame.left, frame.top + offsetY, frame.width(), frame.height() + height, enumValue(ExtColour::unk34), Gfx::RectFlags::transparent);

        window.draw(drawingCtx);

        drawingCtx.drawRectInset(frame.left + 1, frame.top + offsetY, frame.width() - 2, frame.height() + height, window.getColour(WindowColour::secondary), Gfx::RectInsetFlags::borderInset | Gfx::RectInsetFlags::fillNone);

        auto playerCompany = CompanyManager::get(CompanyManager::getControllingId());
        auto competitor = ObjectManager::get<CompetitorObject>(playerCompany->competitorId);
        auto image = Gfx::recolour(competitor->images[enumValue(playerCompany->ownerEmotion)], playerCompany->mainColours.primary);
        drawingCtx.drawImage(ZoomLevel::full, frame.left + 2, frame.top + 2, image);

        auto tr = Gfx::TextRenderer(drawingCtx);

        auto x = frame.width() / 2 + 12;
        {
            auto companyValueString = StringIds::player_info_bankrupt;
            if ((playerCompany->challengeFlags & CompanyFlags::bankrupt) == CompanyFlags::none)
            {
                if (static_cast<int16_t>(playerCompany->cash.var_04) < 0)
                {
                    companyValueString = StringIds::player_info_company_value_negative;
                }
                else
                {
                    companyValueString = StringIds::player_info_company_value;
                }
            }

            auto colour = window.getColour(WindowColour::primary).opaque();
            if (Input::isHovering(WindowType::companyInfoPanel, 0, widx::company_value))
            {
                colour = Colour::white;
            }
            auto args = FormatArguments();
            args.push(playerCompany->cash.var_00);
            args.push(playerCompany->cash.var_04);

            auto point = Point(x, frame.top + 2);
            tr.drawStringCentred(point, colour, companyValueString, args);
        }

        {
            auto performanceString = StringIds::player_info_performance;

            if ((playerCompany->challengeFlags & CompanyFlags::increasedPerformance) != CompanyFlags::none)
            {
                performanceString = StringIds::player_info_performance_increase;
            }
            else if ((playerCompany->challengeFlags & CompanyFlags::decreasedPerformance) != CompanyFlags::none)
            {
                performanceString = StringIds::player_info_performance_decrease;
            }

            auto colour = window.getColour(WindowColour::primary).opaque();
            if (Input::isHovering(WindowType::companyInfoPanel, 0, widx::performanceIndex))
            {
                colour = Colour::white;
            }

            auto args = FormatArguments();
            args.push(playerCompany->performanceIndex);

            auto point = Point(x, frame.top + 14);
            tr.drawStringCentred(point, colour, performanceString, args);
        }
    }

    // 0x004395A4
    static void onMouseUp([[maybe_unused]] Ui::Window& window, [[maybe_unused]] WidgetIndex_t widgetIndex, const WidgetId id)
    {
        switch (id)
        {
            case Widx::kCompanyValue:
                companyValueMouseUp();
                break;
            case Widx::kPerformanceIndex:
                performanceIndexMouseUp();
                break;
        }
    }

    // 0x004395B1
    static void onMouseDown(Ui::Window& window, WidgetIndex_t widgetIndex, const WidgetId id)
    {
        switch (id)
        {
            case Widx::kPlayer:
                competitorMouseDown(window, widgetIndex);
                break;
        }
    }

    // 0x004395BC
    static void onDropdown([[maybe_unused]] Window& w, [[maybe_unused]] WidgetIndex_t widgetIndex, const WidgetId id, int16_t item_index)
    {
        switch (id)
        {
            case Widx::kPlayer:
                competitorDropdownClick(item_index);
                break;
        }
    }

    // 0x4395C7
    static void companyValueMouseUp()
    {
        CompanyWindow::openFinances(CompanyManager::getControllingId());
    }

    // 0x4395D6
    static void performanceIndexMouseUp()
    {
        CompanyList::openPerformanceIndexes();
    }

    // 0x004395DE
    static Ui::CursorId onCursor([[maybe_unused]] Ui::Window& window, [[maybe_unused]] WidgetIndex_t widgetIndex, const WidgetId id, [[maybe_unused]] int16_t xPos, [[maybe_unused]] int16_t yPos, Ui::CursorId fallback)
    {
        switch (id)
        {
            case Widx::kCompanyValue:
            case Widx::kPerformanceIndex:
                Ui::ToolTip::setTooltipTimeout(2000);
                break;
        }
        return fallback;
    }

    // 0x004395F5
    static std::optional<FormatArguments> tooltip([[maybe_unused]] Ui::Window& window, [[maybe_unused]] WidgetIndex_t widgetIndex, const WidgetId id)
    {
        FormatArguments args{};
        switch (id)
        {
            case Widx::kCompanyValue:
                companyValueTooltip(args);
                break;

            case Widx::kPerformanceIndex:
                performanceIndexTooltip(args);
                break;
        }
        return args;
    }

    static void companyValueTooltip(FormatArguments& args)
    {
        auto playerCompany = CompanyManager::get(CompanyManager::getControllingId());
        args.push(playerCompany->companyValueHistory[0]);
        args.push(playerCompany->vehicleProfit);
    }

    // 0x439643
    static void performanceIndexTooltip(FormatArguments& args)
    {
        auto playerCompany = CompanyManager::get(CompanyManager::getControllingId());

        formatPerformanceIndex(playerCompany->performanceIndex, args);
    }

    // 0x00439670
    static void onTick(Window& w)
    {
        w.var_854++;
        if (w.var_854 >= 24)
        {
            w.var_854 = 0;
        }
    }

    static constexpr WindowEventList kEvents = {
        .onMouseUp = onMouseUp,
        .onMouseHover = onMouseDown,
        .onMouseDown = onMouseDown,
        .onDropdown = onDropdown,
        .onTick = onTick,
        .tooltip = tooltip,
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
