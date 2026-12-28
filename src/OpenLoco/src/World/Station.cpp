#include "World/Station.h"
#include "Graphics/Colour.h"
#include "Graphics/DrawingContext.h"
#include "Graphics/Font.h"
#include "Graphics/ImageId.h"
#include "Graphics/ImageIds.h"
#include "Graphics/RenderTarget.h"
#include "Graphics/TextRenderer.h"
#include "Localisation/FormatArguments.hpp"
#include "Localisation/Formatting.h"
#include "Localisation/StringIds.h"
#include "Map/BuildingElement.h"
#include "Map/IndustryElement.h"
#include "Map/RoadElement.h"
#include "Map/StationElement.h"
#include "Map/SurfaceElement.h"
#include "Map/Tile.h"
#include "Map/TileElement.h"
#include "Map/TileElementEntry.h"
#include "Map/TileLoop.hpp"
#include "Map/TileManager.h"
#include "Map/Track/TrackData.h"
#include "Map/TrackElement.h"
#include "Message.h"
#include "MessageManager.h"
#include "Objects/AirportObject.h"
#include "Objects/BridgeObject.h"
#include "Objects/BuildingObject.h"
#include "Objects/CargoObject.h"
#include "Objects/IndustryObject.h"
#include "Objects/Object.h"
#include "Objects/ObjectManager.h"
#include "Objects/RoadObject.h"
#include "Objects/RoadStationObject.h"
#include "Objects/TrackObject.h"
#include "Objects/TrainStationObject.h"
#include "OpenLoco/Core/Numerics.hpp"
#include "OpenLoco/Engine/Types.hpp"
#include "OpenLoco/Engine/Ui/Point.hpp"
#include "OpenLoco/Engine/World.hpp"
#include "OpenLoco/Math/Bound.hpp"
#include "OpenLoco/Math/Vector.hpp"
#include "Random.h"
#include "S5/Limits.h"
#include "Speed.hpp"
#include "Types.hpp"
#include "Ui/WindowManager.h"
#include "Ui/WindowType.h"
#include "Viewport.hpp"
#include "ViewportManager.h"
#include "World/Company.h"
#include "World/CompanyManager.h"
#include "World/Industry.h"
#include "World/StationManager.h"
#include "World/TownManager.h"
#include "ZoomLevel.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <iterator>
#include <optional>
#include <vector>

using namespace OpenLoco::World;
using namespace OpenLoco::Ui;
using namespace OpenLoco::Literals;

namespace OpenLoco
{
    constexpr uint8_t kMinCargoRating = 0;
    constexpr uint8_t kMaxCargoRating = 200;
    constexpr uint8_t kCatchmentSize = 4;

    struct CargoMap
    {
        std::vector<uint8_t> data;

        // The map size is not known at static initialisation time (and can change), so the buffer
        // is sized lazily on first use and whenever the map size changes.
        void ensureSize()
        {
            const auto mapSize = World::TileManager::getMapSize();
            if (data.size() != mapSize)
            {
                data.assign(mapSize, 0);
            }
        }

        bool mapHas1(const tile_coord_t x, const tile_coord_t y) const
        {
            return (data[y * World::TileManager::getMapColumns() + x] & (1 << enumValue(CatchmentFlags::flag_0))) != 0;
        }
        bool mapHas2(const tile_coord_t x, const tile_coord_t y) const
        {
            return (data[y * World::TileManager::getMapColumns() + x] & (1 << enumValue(CatchmentFlags::flag_1))) != 0;
        }

        void mapRemove2(const tile_coord_t x, const tile_coord_t y)
        {
            data[y * World::TileManager::getMapColumns() + x] &= ~(1 << enumValue(CatchmentFlags::flag_1));
        }

        void setTile(const tile_coord_t x, const tile_coord_t y, const CatchmentFlags flag)
        {
            data[y * World::TileManager::getMapColumns() + x] |= (1 << enumValue(flag));
        }

        void resetTile(const tile_coord_t x, const tile_coord_t y, const CatchmentFlags flag)
        {
            data[y * World::TileManager::getMapColumns() + x] &= ~(1 << enumValue(flag));
        }

        void setTileRegion(tile_coord_t x, tile_coord_t y, int16_t xTileCount, int16_t yTileCount, const CatchmentFlags flag)
        {
            auto xStart = x;
            auto xTileStartCount = xTileCount;
            while (yTileCount > 0)
            {
                while (xTileCount > 0)
                {
                    setTile(x, y, flag);
                    x++;
                    xTileCount--;
                }

                x = xStart;
                xTileCount = xTileStartCount;
                y++;
                yTileCount--;
            }
        }

        void resetTileRegion(tile_coord_t x, tile_coord_t y, int16_t xTileCount, int16_t yTileCount, const CatchmentFlags flag)
        {
            auto xStart = x;
            auto xTileStartCount = xTileCount;
            while (yTileCount > 0)
            {
                while (xTileCount > 0)
                {
                    resetTile(x, y, flag);
                    x++;
                    xTileCount--;
                }

                x = xStart;
                xTileCount = xTileStartCount;
                y++;
                yTileCount--;
            }
        }
    };

    static CargoMap _cargoMap; // 0x00F00484

    struct CargoSearchState
    {
    private:
        uint32_t _filter = 0U;                            // 0x0112C68C
        std::array<uint32_t, kMaxCargoStats> _score = {}; // 0x0112C690
        uint32_t _producedCargoTypes = 0U;                // 0x0112C710
        std::array<IndustryId, kMaxCargoStats> _industry; // 0x0112C7D2
        uint8_t _byte_112C7F2 = 1;                        // 0x0112C7F2

    public:
        CargoSearchState()
        {
            _industry.fill(IndustryId::null);
        }

        uint32_t filter() const
        {
            return _filter;
        }

        void filter(const uint32_t value)
        {
            _filter = value;
        }

        void resetScores()
        {
            _score.fill(0);
        }

        uint32_t score(const uint8_t cargo)
        {
            return _score[cargo];
        }

        void addScore(const uint8_t cargo, const int32_t value)
        {
            _score[cargo] += value;
        }

        uint32_t producedCargoTypes() const
        {
            return _producedCargoTypes;
        }

        void resetProducedCargoTypes()
        {
            _producedCargoTypes = 0;
        }

        void addProducedCargoType(const uint8_t cargoId)
        {
            _producedCargoTypes = _producedCargoTypes | (1 << cargoId);
        }

        void byte_112C7F2(const uint8_t value)
        {
            _byte_112C7F2 = value;
        }

        bool cargoFilterHasBeenRecalculated() const { return _byte_112C7F2 == 0; }

        void resetIndustryMap()
        {
            _industry.fill(IndustryId::null);
        }

        IndustryId getIndustry(const uint8_t cargo) const
        {
            return _industry[cargo];
        }

        void setIndustry(const uint8_t cargo, const IndustryId id)
        {
            _industry[cargo] = id;
        }
    };

    // 0x0048B23E
    void Station::tick()
    {
        updateCargoAcceptance();
    }

    // 0x00492640
    void Station::updateCargoAcceptance()
    {
        CargoSearchState cargoSearchState;
        uint32_t currentAcceptedCargo = calcAcceptedCargo(cargoSearchState);
        uint32_t originallyAcceptedCargo = 0;
        for (uint32_t cargoId = 0; cargoId < kMaxCargoStats; cargoId++)
        {
            auto& stationCargoStats = cargoStats[cargoId];
            stationCargoStats.industryId = cargoSearchState.getIndustry(cargoId);
            if (stationCargoStats.isAccepted())
            {
                originallyAcceptedCargo |= (1 << cargoId);
            }

            bool isNowAccepted = (currentAcceptedCargo & (1 << cargoId)) != 0;
            stationCargoStats.isAccepted(isNowAccepted);
        }

        if (originallyAcceptedCargo != currentAcceptedCargo)
        {
            if (owner == CompanyManager::getControllingId())
            {
                alertCargoAcceptanceChange(originallyAcceptedCargo, currentAcceptedCargo);
            }
            invalidateWindow();
        }
    }

    // 0x00492683
    void Station::alertCargoAcceptanceChange(uint32_t oldCargoAcc, uint32_t newCargoAcc)
    {
        for (uint32_t cargoId = 0; cargoId < kMaxCargoStats; cargoId++)
        {
            bool acceptedBefore = (oldCargoAcc & (1 << cargoId)) != 0;
            bool acceptedNow = (newCargoAcc & (1 << cargoId)) != 0;
            if (acceptedBefore && !acceptedNow)
            {
                MessageManager::post(
                    MessageType::cargoNoLongerAccepted,
                    owner,
                    enumValue(id()),
                    cargoId);
            }
            else if (!acceptedBefore && acceptedNow)
            {
                MessageManager::post(
                    MessageType::cargoNowAccepted,
                    owner,
                    enumValue(id()),
                    cargoId);
            }
        }
    }

    // 0x00492026
    static uint32_t doCalcAcceptedCargo(const Station* station, CargoSearchState& cargoSearchState)
    {
        _cargoMap.ensureSize();
        cargoSearchState.resetScores();
        cargoSearchState.resetProducedCargoTypes();

        if (station != nullptr)
        {
            // See also recalculateStationModes which has a similar loop
            for (uint16_t i = 0; i < station->stationTileSize; i++)
            {
                auto pos = station->stationTiles[i];
                auto* stationElement = getStationElement(pos);

                if (stationElement == nullptr)
                {
                    continue;
                }

                cargoSearchState.byte_112C7F2(0);

                if (stationElement->stationType() == StationType::roadStation)
                {
                    auto obj = ObjectManager::get<RoadStationObject>(stationElement->objectId());

                    if (obj->hasFlags(RoadStationFlags::passenger))
                    {
                        cargoSearchState.filter(cargoSearchState.filter() | (1 << obj->cargoType));
                    }
                    else if (obj->hasFlags(RoadStationFlags::freight))
                    {
                        cargoSearchState.filter(cargoSearchState.filter() | ~(1 << obj->cargoType));
                    }
                }
                else
                {
                    cargoSearchState.filter(~0U);
                }
            }
        }

        if (cargoSearchState.filter() == 0)
        {
            cargoSearchState.filter(~0U);
        }

        for (tile_coord_t ty = 0; ty < World::TileManager::getMapColumns(); ty++)
        {
            for (tile_coord_t tx = 0; tx < World::TileManager::getMapRows(); tx++)
            {
                if (_cargoMap.mapHas2(tx, ty))
                {
                    auto pos = Pos2(tx * kTileSize, ty * kTileSize);
                    auto tile = TileManager::get(pos);

                    for (auto& el : tile)
                    {
                        if (el.isGhost())
                        {
                            continue;
                        }
                        switch (el.type())
                        {
                            case ElementType::industry:
                            {
                                auto& industryEl = el.get<IndustryElement>();
                                auto* industry = industryEl.industry();

                                if (industry == nullptr || industry->under_construction != 0xFF)
                                {
                                    break;
                                }
                                const auto* obj = industry->getObject();

                                if (obj == nullptr)
                                {
                                    break;
                                }

                                for (auto cargoId : obj->requiredCargoType)
                                {
                                    if (cargoId != 0xFF && (cargoSearchState.filter() & (1 << cargoId)))
                                    {
                                        cargoSearchState.addScore(cargoId, 8);
                                        cargoSearchState.setIndustry(cargoId, industry->id());
                                    }
                                }

                                for (auto cargoId : obj->producedCargoType)
                                {
                                    if (cargoId != 0xFF && (cargoSearchState.filter() & (1 << cargoId)))
                                    {
                                        cargoSearchState.addProducedCargoType(cargoId);
                                    }
                                }

                                break;
                            }
                            case ElementType::building:
                            {
                                auto& buildingEl = el.get<BuildingElement>();

                                if (buildingEl.isMiscBuilding() || !buildingEl.isConstructed())
                                {
                                    break;
                                }

                                const auto* obj = buildingEl.getObject();

                                if (obj == nullptr)
                                {
                                    break;
                                }
                                for (int i = 0; i < 2; i++)
                                {
                                    const auto cargoId = obj->producedCargoType[i];
                                    if (cargoId != 0xFF && (cargoSearchState.filter() & (1 << cargoId)))
                                    {
                                        cargoSearchState.addScore(cargoId, obj->producedCargoQty[i]);

                                        if (obj->producedQuantity[i] != 0)
                                        {
                                            cargoSearchState.addProducedCargoType(cargoId);
                                        }
                                    }
                                }

                                for (int i = 0; i < 2; i++)
                                {
                                    if (obj->consumedCargoType[i] != 0xFF && (cargoSearchState.filter() & (1 << obj->consumedCargoType[i])))
                                    {
                                        cargoSearchState.addScore(obj->consumedCargoType[i], obj->consumedCargoQty[i]);
                                    }
                                }

                                // Multi tile buildings should only be counted once so remove the other tiles from the search
                                if (obj->hasFlags(BuildingObjectFlags::largeTile))
                                {
                                    auto index = buildingEl.sequenceIndex();
                                    tile_coord_t xPos = (pos.x - World::kOffsets[index].x) / kTileSize;
                                    tile_coord_t yPos = (pos.y - World::kOffsets[index].y) / kTileSize;

                                    _cargoMap.mapRemove2(xPos + 0, yPos + 0);
                                    _cargoMap.mapRemove2(xPos + 0, yPos + 1);
                                    _cargoMap.mapRemove2(xPos + 1, yPos + 0);
                                    _cargoMap.mapRemove2(xPos + 1, yPos + 1);
                                }

                                break;
                            }
                            default:
                                continue;
                        }
                    }
                }
            }
        }

        uint32_t acceptedCargos = 0;

        for (uint8_t cargoId = 0; cargoId < kMaxCargoStats; cargoId++)
        {
            if (cargoSearchState.score(cargoId) >= 8)
            {
                acceptedCargos |= (1 << cargoId);
            }
        }

        return acceptedCargos;
    }

    // 0x0049239A
    PotentialCargo calcAcceptedCargoAi(const TilePos2 minPos, const TilePos2 maxPos)
    {
        CargoSearchState cargoSearchState;
        cargoSearchState.filter(0);

        setCatchmentDisplay(nullptr, CatchmentFlags::flag_1);

        for (auto& tilePos : getClampedRange(minPos, maxPos))
        {
            const auto pos = World::toWorldSpace(tilePos);
            sub_491BF5(pos, CatchmentFlags::flag_1);
        }

        cargoSearchState.resetIndustryMap();
        PotentialCargo res{};
        res.accepted = doCalcAcceptedCargo(nullptr, cargoSearchState);
        res.produced = cargoSearchState.producedCargoTypes();
        return res;
    }

    // 0x00491FE0
    // THIS FUNCTION ONLY TO BE CALLED ON NORMAL STATIONS
    uint32_t Station::calcAcceptedCargo(CargoSearchState& cargoSearchState) const
    {
        cargoSearchState.byte_112C7F2(1);
        cargoSearchState.filter(0);

        cargoSearchState.resetIndustryMap();

        setCatchmentDisplay(this, CatchmentFlags::flag_1);

        return doCalcAcceptedCargo(this, cargoSearchState);
    }

    // 0x00491FE0
    // WARNING: this may be called with station (ebp) = -1
    // THIS FUNCTION ONLY TO BE CALLED ON GHOST TRACK STATIONS
    PotentialCargo calcAcceptedCargoTrainStationGhost(const Station* ghostStation, const Pos2& location, const uint32_t filter)
    {
        CargoSearchState cargoSearchState;
        cargoSearchState.byte_112C7F2(1);
        cargoSearchState.filter(0);

        cargoSearchState.filter(filter);

        cargoSearchState.resetIndustryMap();

        setCatchmentDisplay(ghostStation, CatchmentFlags::flag_1);

        sub_491BF5(location, CatchmentFlags::flag_1);

        PotentialCargo res{};
        res.accepted = doCalcAcceptedCargo(ghostStation, cargoSearchState);
        res.produced = cargoSearchState.producedCargoTypes();
        return res;
    }

    // 0x00491F43
    // WARNING: this may be called with station (ebp) = -1
    // THIS FUNCTION ONLY TO BE CALLED ON GHOST AIRPORT STATIONS
    PotentialCargo calcAcceptedCargoAirportGhost(const Station* ghostStation, const uint8_t type, const Pos2& location, const uint8_t rotation, const uint32_t filter)
    {
        CargoSearchState cargoSearchState;
        cargoSearchState.byte_112C7F2(1);
        cargoSearchState.filter(0);

        cargoSearchState.filter(filter);

        cargoSearchState.resetIndustryMap();

        setCatchmentDisplay(ghostStation, CatchmentFlags::flag_1);

        sub_491C6F(type, location, rotation, CatchmentFlags::flag_1);

        PotentialCargo res{};
        res.accepted = doCalcAcceptedCargo(ghostStation, cargoSearchState);
        res.produced = cargoSearchState.producedCargoTypes();
        return res;
    }

    // 0x00491F93
    // WARNING: this may be called with station (ebp) = -1
    // THIS FUNCTION ONLY TO BE CALLED ON GHOST DOCK STATIONS
    PotentialCargo calcAcceptedCargoDockGhost(const Station* ghostStation, const Pos2& location, const uint32_t filter)
    {
        CargoSearchState cargoSearchState;
        cargoSearchState.byte_112C7F2(1);
        cargoSearchState.filter(0);

        cargoSearchState.filter(filter);

        cargoSearchState.resetIndustryMap();

        setCatchmentDisplay(ghostStation, CatchmentFlags::flag_1);

        sub_491D20(location, CatchmentFlags::flag_1);

        PotentialCargo res{};
        res.accepted = doCalcAcceptedCargo(ghostStation, cargoSearchState);
        res.produced = cargoSearchState.producedCargoTypes();
        return res;
    }

    static void setStationCatchmentRegion(TilePos2 minPos, TilePos2 maxPos, const CatchmentFlags flags);

    // 0x00491D70
    // catchment flag should not be shifted (1, 2, 3, 4) and NOT (1 << 0, 1 << 1)
    void setCatchmentDisplay(const Station* station, const CatchmentFlags catchmentFlag)
    {
        _cargoMap.ensureSize();
        _cargoMap.resetTileRegion(0, 0, World::TileManager::getMapColumns(), World::TileManager::getMapRows(), catchmentFlag);

        if (station == nullptr)
        {
            return;
        }

        if (station->stationTileSize == 0)
        {
            return;
        }

        for (uint16_t i = 0; i < station->stationTileSize; i++)
        {
            auto pos = station->stationTiles[i];
            pos.z = World::heightFloor(pos.z);

            auto* stationElement = getStationElement(pos);

            if (stationElement == nullptr)
            {
                continue;
            }

            switch (stationElement->stationType())
            {
                case StationType::airport:
                {
                    auto airportObject = ObjectManager::get<AirportObject>(stationElement->objectId());

                    auto [minPos, maxPos] = airportObject->getAirportExtents(World::toTileSpace(pos), stationElement->rotation());

                    minPos.x -= kCatchmentSize;
                    minPos.y -= kCatchmentSize;
                    maxPos.x += kCatchmentSize;
                    maxPos.y += kCatchmentSize;

                    setStationCatchmentRegion(minPos, maxPos, catchmentFlag);
                }
                break;
                case StationType::docks:
                {
                    auto minPos = World::toTileSpace(pos);
                    auto maxPos = minPos;

                    minPos.x -= kCatchmentSize;
                    minPos.y -= kCatchmentSize;
                    // Docks are always size 2x2
                    maxPos.x += kCatchmentSize + 1;
                    maxPos.y += kCatchmentSize + 1;

                    setStationCatchmentRegion(minPos, maxPos, catchmentFlag);
                }
                break;
                default:
                {
                    auto minPos = World::toTileSpace(pos);
                    auto maxPos = minPos;

                    minPos.x -= kCatchmentSize;
                    minPos.y -= kCatchmentSize;
                    maxPos.x += kCatchmentSize;
                    maxPos.y += kCatchmentSize;

                    setStationCatchmentRegion(minPos, maxPos, catchmentFlag);
                }
            }
        }
    }

    bool isWithinCatchmentDisplay(const World::Pos2 pos)
    {
        _cargoMap.ensureSize();
        const auto tilePos = World::toTileSpace(pos);
        return _cargoMap.mapHas1(tilePos.x, tilePos.y);
    }

    // 0x0049B4E0
    void Station::deliverCargoToTown(uint8_t cargoType, uint16_t cargoQuantity)
    {
        auto twn = TownManager::get(town);
        twn->monthlyCargoDelivered[cargoType] = Math::Bound::add(twn->monthlyCargoDelivered[cargoType], cargoQuantity);
    }

    // 0x0042F489
    void Station::deliverCargoToStation(const uint8_t cargoType, const uint8_t cargoQuantity)
    {
        auto& stationCargoStat = cargoStats[cargoType];
        stationCargoStat.quantity = Math::Bound::add(stationCargoStat.quantity, cargoQuantity);
        stationCargoStat.enrouteAge = 0;
        stationCargoStat.origin = id();
        updateCargoDistribution();
    }

    // 0x00492A98
    char* Station::getStatusString(char* buffer)
    {
        char* ptr = buffer;
        *ptr = '\0';

        for (uint32_t cargoId = 0; cargoId < kMaxCargoStats; cargoId++)
        {
            auto& stationCargoStat = cargoStats[cargoId];

            if (stationCargoStat.quantity == 0)
            {
                continue;
            }

            if (*buffer != '\0')
            {
                ptr = StringManager::formatString(ptr, StringIds::waiting_cargo_separator);
            }

            FormatArguments args{};
            args.push<uint32_t>(stationCargoStat.quantity);

            auto cargo = ObjectManager::get<CargoObject>(cargoId);
            auto unitName = stationCargoStat.quantity == 1 ? cargo->unitNameSingular : cargo->unitNamePlural;
            ptr = StringManager::formatString(ptr, unitName, args);
        }

        StringId suffix = *buffer == '\0' ? StringIds::nothing_waiting : StringIds::waiting;
        return StringManager::formatString(ptr, suffix);
    }

    // 0x00492793
    bool Station::tickCargo()
    {
        bool atLeastOneGoodRating = false;
        bool quantityUpdated = false;

        var_3B0 = std::min(var_3B0 + 1, 255);
        var_3B1 = std::min(var_3B1 + 1, 255);

        auto& rng = gPrng1();
        for (uint32_t i = 0; i < kMaxCargoStats; i++)
        {
            auto& stationCargo = cargoStats[i];
            if (!stationCargo.empty())
            {
                if (stationCargo.quantity != 0 && stationCargo.origin != id())
                {
                    stationCargo.enrouteAge = std::min(stationCargo.enrouteAge + 1, 255);
                }
                else
                {
                    // Change from vanilla to deal with the cargo transfer bug:
                    // Reset en-route age once the station cargo gets cleared
                    // or else the age keeps increasing
                    stationCargo.enrouteAge = 0;
                }
                stationCargo.age = std::min(stationCargo.age + 1, 255);

                auto targetRating = calculateCargoRating(stationCargo);
                // Limit to +/- 2 minimum change
                auto ratingDelta = std::clamp(targetRating - stationCargo.rating, -2, 2);
                stationCargo.rating += ratingDelta;

                if (stationCargo.rating <= 50)
                {
                    // Rating < 25%, decrease cargo
                    if (stationCargo.quantity >= 400)
                    {
                        stationCargo.quantity -= rng.randNext(1, 32);
                        quantityUpdated = true;
                    }
                    else if (stationCargo.quantity >= 200)
                    {
                        stationCargo.quantity -= rng.randNext(1, 8);
                        quantityUpdated = true;
                    }
                }
                if (stationCargo.rating >= 100)
                {
                    atLeastOneGoodRating = true;
                }
                if (stationCargo.rating <= 100 && stationCargo.quantity != 0)
                {
                    if (stationCargo.rating <= rng.randNext(0, 127))
                    {
                        stationCargo.quantity = std::max(0, stationCargo.quantity - rng.randNext(1, 4));
                        quantityUpdated = true;
                    }
                }
            }
        }

        updateCargoDistribution();

        auto w = WindowManager::find(WindowType::station, enumValue(id()));
        if (w != nullptr && (w->currentTab == 2 || w->currentTab == 1 || quantityUpdated))
        {
            w->invalidate();
        }

        return atLeastOneGoodRating;
    }

    // 0x004927F6
    int32_t Station::calculateCargoRating(const StationCargoStats& cargo) const
    {
        int32_t rating = 0;

        // Bonus if cargo is fresh
        if (cargo.age <= 7)
        {
            rating += 165; // 40 + 45 + 45 + 35
        }
        else if (cargo.age <= 15)
        {
            rating += 130; // 40 + 45 + 45
        }
        else if (cargo.age <= 30)
        {
            rating += 85; // 40 + 45
        }
        else if (cargo.age <= 45)
        {
            rating += 40;
        }

        // Penalty if lots of cargo waiting
        rating -= 130;
        if (cargo.quantity <= 100)
        {
            rating += 130; // 30 + 30 + 30 + 20 + 20
        }
        else if (cargo.quantity <= 200)
        {
            rating += 110; // 30 + 30 + 30 + 20
        }
        else if (cargo.quantity <= 300)
        {
            rating += 90; // 30 + 30 + 30
        }
        else if (cargo.quantity <= 500)
        {
            rating += 60; // 30 + 30
        }
        else if (cargo.quantity <= 1000)
        {
            rating += 30;
        }

        if ((flags & (StationFlags::flag_7 | StationFlags::flag_8)) == StationFlags::none && !CompanyManager::isPlayerCompany(owner))
        {
            rating = 120;
        }

        Speed16 vehicleSpeed = std::min(cargo.vehicleSpeed, 250_mph);
        if (vehicleSpeed > 35_mph)
        {
            rating += ((vehicleSpeed - 35_mph).getRaw()) / 4;
        }

        if (cargo.vehicleAge < 1)
        {
            rating += 33; // 10 + 10 + 13
        }
        else if (cargo.vehicleAge < 2)
        {
            rating += 20; // 10 + 10
        }
        else if (cargo.vehicleAge < 4)
        {
            rating += 10;
        }

        return std::clamp<int32_t>(rating, kMinCargoRating, kMaxCargoRating);
    }

    // 0x004929DB
    void Station::updateCargoDistribution()
    {
        invalidateWindow();
        WindowManager::invalidate(Ui::WindowType::stationList);
        bool hasChanged = false;
        for (uint8_t i = 0; i < kMaxCargoStats; ++i)
        {
            auto& stationCargo = cargoStats[i];
            auto newDensity = 0;
            if (stationCargo.quantity != 0)
            {
                if (stationTileSize != 0)
                {
                    newDensity = stationCargo.quantity / stationTileSize;
                    auto* cargoObj = ObjectManager::get<CargoObject>(i);
                    newDensity += (1 << cargoObj->stationCargoDensity) - 1;
                    newDensity >>= cargoObj->stationCargoDensity;

                    newDensity = std::min<int32_t>(newDensity, Limits::kMaxStationCargoDensity);
                }
            }
            if (stationCargo.densityPerTile != newDensity)
            {
                stationCargo.densityPerTile = newDensity;
                hasChanged = true;
            }
        }

        if (hasChanged)
        {
            for (auto i = 0; i < stationTileSize; ++i)
            {
                const auto& tile = stationTiles[i];
                Ui::ViewportManager::invalidate({ tile.x, tile.y }, World::heightFloor(tile.z), World::heightFloor(tile.z) + 32, ZoomLevel::full);
            }
        }
    }

    struct StationBorder
    {
        uint32_t left;
        uint32_t right;
        uint16_t width;
        uint16_t height;
    };
    static constexpr std::array<StationBorder, ZoomLevel::count> kZoomToStationBorder = {
        StationBorder{
            ImageIds::curved_border_left_medium,
            ImageIds::curved_border_right_medium,
            3,
            11,
        },
        StationBorder{
            ImageIds::curved_border_left_medium,
            ImageIds::curved_border_right_medium,
            3,
            11,
        },
        StationBorder{
            ImageIds::curved_border_left_medium,
            ImageIds::curved_border_right_medium,
            3,
            11,
        },
        StationBorder{
            ImageIds::curved_border_left_medium,
            ImageIds::curved_border_right_medium,
            3,
            11,
        },
        StationBorder{
            ImageIds::curved_border_left_small,
            ImageIds::curved_border_right_small,
            1,
            7,
        },
        StationBorder{
            ImageIds::curved_border_left_small,
            ImageIds::curved_border_right_small,
            1,
            7,
        },
    };

    static constexpr std::array<Gfx::Font, ZoomLevel::count> kZoomToStationFonts = {
        Gfx::Font::medium_bold,
        Gfx::Font::medium_bold,
        Gfx::Font::medium_bold,
        Gfx::Font::medium_bold,
        Gfx::Font::small,
        Gfx::Font::small,
    };

    // 0x0048DF4D, 0x0048E13B
    void drawStationName(Gfx::DrawingContext& drawingCtx, const Station& station, ZoomLevel zoom, bool isHovered)
    {
        const Gfx::RenderTarget& rt = drawingCtx.currentRenderTarget();
        if (!station.labelFrame.contains(rt.getUiRect(), zoom))
        {
            return;
        }

        auto& borderImages = kZoomToStationBorder[zoom.index()];

        const auto companyColour = [&station]() {
            if (station.owner == CompanyId::null)
            {
                return Colour::grey;
            }
            else
            {
                return CompanyManager::getCompanyColour(station.owner);
            }
        }();
        const auto colour = Colours::getTranslucent(companyColour, isHovered ? 0 : 1);

        Ui::Point topLeft = { station.labelFrame.left[zoom.index()],
                              station.labelFrame.top[zoom.index()] };
        Ui::Point bottomRight = { station.labelFrame.right[zoom.index()],
                                  station.labelFrame.bottom[zoom.index()] };

        drawingCtx.drawImage(ZoomLevel::full, topLeft, ImageId(borderImages.left).withTranslucency(ExtColour::unk34));
        drawingCtx.drawImage(ZoomLevel::full, topLeft, ImageId(borderImages.left).withTranslucency(colour));

        Ui::Point topRight = { bottomRight.x - borderImages.width + 1, topLeft.y };
        drawingCtx.drawImage(ZoomLevel::full, topRight, ImageId(borderImages.right).withTranslucency(ExtColour::unk34));
        drawingCtx.drawImage(ZoomLevel::full, topRight, ImageId(borderImages.right).withTranslucency(colour));

        drawingCtx.drawRect(topLeft.x + borderImages.width + 1, topLeft.y, bottomRight.x - topLeft.x - 2 * borderImages.width, bottomRight.y - topLeft.y + 1, enumValue(ExtColour::unk34), Gfx::RectFlags::transparent);
        drawingCtx.drawRect(topLeft.x + borderImages.width + 1, topLeft.y, bottomRight.x - topLeft.x - 2 * borderImages.width, bottomRight.y - topLeft.y + 1, enumValue(colour), Gfx::RectFlags::transparent);

        char buffer[512]{};

        FormatArguments args;
        args.push<uint16_t>(enumValue(station.town));
        auto* str = buffer;
        *str++ = ControlCodes::Colour::black;
        str = StringManager::formatString(str, station.name, args);
        *str++ = ' ';
        StringManager::formatString(str, getTransportIconsFromStationFlags(station.flags));

        auto tr = Gfx::TextRenderer(drawingCtx);
        tr.setCurrentFont(kZoomToStationFonts[zoom.index()]);
        auto point = topLeft + Point(borderImages.width, 0);
        tr.drawString(point, Colour::black, buffer);
    }

    // 0x0048DCA5
    void Station::updateLabel()
    {
        // duplicate of drawStationName in Viewport.cpp
        char buffer[256]{};
        FormatArguments args{};
        args.push(town);
        auto* strEnd = StringManager::formatString(buffer, 256, name, args);

        *strEnd++ = ' ';
        *strEnd = '\0';

        const auto remainingLength = strEnd - buffer;
        StringManager::formatString(strEnd, remainingLength, getTransportIconsFromStationFlags(flags));

        for (auto level = ZoomLevel::min; level <= ZoomLevel::max; ++level)
        {
            Ui::Viewport virtualVp{};
            virtualVp.zoom = ZoomLevel{ level };
            const auto index = virtualVp.zoom.index();

            const auto labelCenter = World::Pos3{ x, y, z };
            const auto vpPos = World::gameToScreen(labelCenter, WindowManager::getCurrentRotation());

            const auto font = kZoomToStationFonts[index];
            const auto width = Gfx::TextRenderer::getStringWidth(font, buffer) + kZoomToStationBorder[index].width * 2;
            const auto height = kZoomToStationBorder[index].height;

            const auto [zoomWidth, zoomHeight] = WindowToViewport::scaleTransform(Ui::Point(width, height), virtualVp);

            const auto left = vpPos.x - zoomWidth / 2;
            const auto top = vpPos.y - zoomHeight / 2 - 32;

            const auto [uiLeft, uiTop] = ViewportToWindow::scaleTransform(Ui::Point(left, top), virtualVp);

            labelFrame.left[index] = uiLeft;
            labelFrame.right[index] = uiLeft + width;
            labelFrame.top[index] = uiTop;
            labelFrame.bottom[index] = uiTop + height;
        }
    }

    // 0x004CBA2D
    void Station::invalidate()
    {
        Ui::ViewportManager::invalidate(this);
    }

    void Station::invalidateWindow()
    {
        WindowManager::invalidate(WindowType::station, enumValue(id()));
    }

    // 0x0048F6D4
    StationElement* getStationElement(const Pos3& pos)
    {
        auto tile = TileManager::get(pos.x, pos.y);
        auto baseZ = pos.z / 4;

        for (auto& element : tile)
        {
            auto* stationElement = element.as<StationElement>();

            if (stationElement == nullptr)
            {
                continue;
            }

            if (stationElement->baseZ() != baseZ)
            {
                continue;
            }

            if (!stationElement->isAiAllocated())
            {
                return stationElement;
            }
            else
            {
                return nullptr;
            }
        }
        return nullptr;
    }

    // 0x00491EDC
    static void setStationCatchmentRegion(TilePos2 minPos, TilePos2 maxPos, const CatchmentFlags flag)
    {
        minPos.x = std::max(minPos.x, static_cast<tile_coord_t>(0));
        minPos.y = std::max(minPos.y, static_cast<tile_coord_t>(0));
        maxPos.x = std::min(maxPos.x, static_cast<tile_coord_t>(World::TileManager::getMapColumns() - 1));
        maxPos.y = std::min(maxPos.y, static_cast<tile_coord_t>(World::TileManager::getMapRows() - 1));

        maxPos.x -= minPos.x;
        maxPos.y -= minPos.y;
        maxPos.x++;
        maxPos.y++;

        _cargoMap.ensureSize();
        _cargoMap.setTileRegion(minPos.x, minPos.y, maxPos.x, maxPos.y, flag);
    }

    // 0x00491BF5
    void sub_491BF5(const Pos2& pos, const CatchmentFlags flag)
    {
        auto minPos = World::toTileSpace(pos);
        auto maxPos = minPos;
        maxPos.x += kCatchmentSize;
        maxPos.y += kCatchmentSize;
        minPos.x -= kCatchmentSize;
        minPos.y -= kCatchmentSize;

        setStationCatchmentRegion(minPos, maxPos, flag);
    }

    // 0x0048F716
    void recalculateStationCenter(const StationId stationId)
    {
        auto* station = StationManager::get(stationId);
        int32_t totalX = 0;
        int32_t totalY = 0;
        int16_t maxZ = 0;
        uint16_t count = 0;
        for (auto i = 0U; i < station->stationTileSize; ++i)
        {
            auto& tile = station->stationTiles[i];
            auto* stationElement = getStationElement(tile);
            if (stationElement == nullptr)
            {
                continue;
            }
            totalX += tile.x;
            totalY += tile.y;
            maxZ = std::max(World::heightFloor(tile.z), maxZ);
            count++;
        }
        if (count != 0)
        {
            station->z = maxZ;
            station->x = (totalX / count) + 16;
            station->y = (totalY / count) + 16;
            station->updateLabel();
        }
    }

    // 0x0048F529
    void recalculateStationModes(const StationId stationId)
    {
        auto* station = StationManager::get(stationId);
        uint32_t acceptedCargoTypes = 0;
        station->flags &= ~StationFlags::allModes;

        // This loop is similar to the start of doCalcAcceptedCargo except for the
        // following difference:
        // 1. It doesn't accept ghost station tiles
        // 2. It also works out the StationFlags transport mode
        // 3. RoadStations with both RoadStationFlags::passenger and freight unset
        //    are handled differently. (Perhaps vanilla bug)
        for (auto i = 0U; i < station->stationTileSize; ++i)
        {
            auto& pos = station->stationTiles[i];
            TileElementEntry* stationEntry = nullptr;
            StationElement* elStation = nullptr;
            {
                auto tile = TileManager::get(pos.x, pos.y);
                const auto baseZ = pos.z / 4;
                for (auto& element : tile)
                {
                    auto* candidate = element.as<StationElement>();
                    if (candidate == nullptr || candidate->baseZ() != baseZ)
                    {
                        continue;
                    }
                    if (!candidate->isAiAllocated())
                    {
                        stationEntry = &element;
                        elStation = candidate;
                    }
                    break;
                }
            }
            if (elStation == nullptr || elStation->isGhost())
            {
                continue;
            }
            switch (elStation->stationType())
            {
                case StationType::trainStation:
                {
                    auto* elTrack = stationEntry->prev()->as<TrackElement>();
                    if (elTrack == nullptr)
                    {
                        break;
                    }
                    auto* trackObj = ObjectManager::get<TrackObject>(elTrack->trackObjectId());
                    station->flags |= trackObj->hasFlags(TrackObjectFlags::isRoad)
                        ? StationFlags::transportModeRoad
                        : StationFlags::transportModeRail;
                    acceptedCargoTypes = ~0U;
                    break;
                }
                case StationType::roadStation:
                {
                    // Loop from start as road element can be variable number of elements below station
                    auto tile = TileManager::get(pos);
                    for (auto& el2 : tile)
                    {
                        if (&el2 == stationEntry)
                        {
                            break;
                        }
                        auto* elRoad = el2.as<RoadElement>();
                        if (elRoad == nullptr)
                        {
                            continue;
                        }
                        if (elRoad->baseZ() != elStation->baseZ())
                        {
                            continue;
                        }
                        if (elRoad->isAiAllocated() || elRoad->isGhost())
                        {
                            continue;
                        }
                        auto* roadObj = ObjectManager::get<RoadObject>(elRoad->roadObjectId());
                        station->flags |= roadObj->hasFlags(RoadObjectFlags::isRail)
                            ? StationFlags::transportModeRail
                            : StationFlags::transportModeRoad;
                    }
                    auto* roadStationObj = ObjectManager::get<RoadStationObject>(elStation->objectId());
                    if (roadStationObj->hasFlags(RoadStationFlags::passenger))
                    {
                        acceptedCargoTypes |= 1U << roadStationObj->cargoType;
                    }
                    else if (roadStationObj->hasFlags(RoadStationFlags::freight))
                    {
                        // Exclude passengers from this station type
                        acceptedCargoTypes |= ~(1U << roadStationObj->cargoType);
                    }
                    else
                    {
                        acceptedCargoTypes = ~0U;
                    }
                    break;
                }
                case StationType::airport:
                    station->flags |= StationFlags::transportModeAir;
                    acceptedCargoTypes = ~0U;
                    break;
                case StationType::docks:
                    station->flags |= StationFlags::transportModeWater;
                    acceptedCargoTypes = ~0U;
                    break;
            }
        }

        for (auto cargoType = 0U; cargoType < ObjectManager::getMaxObjects(ObjectType::cargo); ++cargoType)
        {
            auto* cargoObj = ObjectManager::get<CargoObject>(cargoType);
            if (cargoObj == nullptr)
            {
                continue;
            }
            station->cargoStats[cargoType].flags &= ~StationCargoStatsFlags::acceptedFromProducer;
            if (acceptedCargoTypes & (1U << cargoType))
            {
                station->cargoStats[cargoType].flags |= StationCargoStatsFlags::acceptedFromProducer;
            }
        }
    }

    // 0x0048F321
    void addTileToStation(const StationId stationId, const World::Pos3& pos, uint8_t rotation)
    {
        auto* station = StationManager::get(stationId);
        station->stationTiles[station->stationTileSize] = pos;
        station->stationTiles[station->stationTileSize].z &= ~0x3;
        station->stationTiles[station->stationTileSize].z |= (rotation & 0x3);
        station->stationTileSize++;

        CargoSearchState cargoSearchState;
        const auto acceptedCargos = station->calcAcceptedCargo(cargoSearchState);

        if (cargoSearchState.cargoFilterHasBeenRecalculated() && (station->flags & StationFlags::flag_5) != StationFlags::none)
        {
            station->flags &= ~StationFlags::flag_5;
            auto* town = TownManager::get(station->town);
            town->numStations++;
            Ui::WindowManager::invalidate(WindowType::town, enumValue(station->town));

            for (auto& station2 : StationManager::stations())
            {
                if (station2.owner == station->owner)
                {
                    continue;
                }
                // THIS LOOKS WRONG WHY ISN'T IT station2.flags (vanilla mistake?)
                if ((station->flags & StationFlags::flag_5) != StationFlags::none)
                {
                    continue;
                }
                const auto distance = Math::Vector::manhattanDistance2D(World::Pos2{ station->x, station->y }, World::Pos2{ station2.x, station2.y });
                if (distance <= 256)
                {
                    companyEmotionEvent(station2.owner, Emotion::surprised);
                }
            }
        }
        for (auto cargoId = 0U; cargoId < ObjectManager::getMaxObjects(ObjectType::cargo); ++cargoId)
        {
            auto& stats = station->cargoStats[cargoId];
            stats.industryId = cargoSearchState.getIndustry(cargoId);
            bool isAccepted = (acceptedCargos & (1 << cargoId)) != 0;
            stats.isAccepted(isAccepted);
        }
    }

    // 0x0048F43A
    void removeTileFromStation(const StationId stationId, const World::Pos3& pos, uint8_t rotation)
    {
        auto* station = StationManager::get(stationId);
        auto findPos = pos;
        findPos.z |= rotation;

        // Find tile to remove
        auto foundTilePos = std::find(std::begin(station->stationTiles), std::end(station->stationTiles), findPos);
        if (foundTilePos == std::end(station->stationTiles))
        {
            // Bug mitigation: ensure stationTileSize does not exceed the actual array length
            station->stationTileSize = std::clamp<int16_t>(station->stationTileSize - 1, 0, static_cast<uint16_t>(std::size(station->stationTiles)));
            return;
        }

        // Remove tile by moving the remaining tiles over the one to remove
        std::rotate(foundTilePos, foundTilePos + 1, std::end(station->stationTiles));
        station->stationTileSize--;
        station->stationTiles[std::size(station->stationTiles) - 1] = World::Pos3{};
    }

    // 0x0048F482
    void removeTileFromStationAndRecalcCargo(const StationId stationId, const World::Pos3& pos, uint8_t rotation)
    {
        removeTileFromStation(stationId, pos, rotation);

        auto* station = StationManager::get(stationId);

        // Recalculate accepted cargo
        CargoSearchState cargoSearchState;
        const auto acceptedCargos = station->calcAcceptedCargo(cargoSearchState);

        // Reset cargo acceptance stats for this station
        for (auto cargoId = 0U; cargoId < ObjectManager::getMaxObjects(ObjectType::cargo); ++cargoId)
        {
            auto& stats = station->cargoStats[cargoId];
            stats.industryId = cargoSearchState.getIndustry(cargoId);

            bool isAccepted = (acceptedCargos & (1 << cargoId)) != 0;
            stats.isAccepted(isAccepted);
        }
    }

    // 0x00491C6F
    void sub_491C6F(const uint8_t type, const Pos2& pos, const uint8_t rotation, const CatchmentFlags flag)
    {
        auto airportObject = ObjectManager::get<AirportObject>(type);

        auto [minPos, maxPos] = airportObject->getAirportExtents(World::toTileSpace(pos), rotation);

        minPos.x -= kCatchmentSize;
        minPos.y -= kCatchmentSize;
        maxPos.x += kCatchmentSize;
        maxPos.y += kCatchmentSize;

        setStationCatchmentRegion(minPos, maxPos, flag);
    }

    // 0x00491D20
    void sub_491D20(const Pos2& pos, const CatchmentFlags flag)
    {
        auto minPos = World::toTileSpace(pos);
        auto maxPos = minPos + TilePos2{ 1, 1 };
        maxPos.x += kCatchmentSize;
        maxPos.y += kCatchmentSize;
        minPos.x -= kCatchmentSize;
        minPos.y -= kCatchmentSize;

        setStationCatchmentRegion(minPos, maxPos, flag);
    }

    StringId getTransportIconsFromStationFlags(const StationFlags flags)
    {
        constexpr StringId label_icons[] = {
            StringIds::label_icons_none,
            StringIds::label_icons_rail,
            StringIds::label_icons_road,
            StringIds::label_icons_rail_road,
            StringIds::label_icons_air,
            StringIds::label_icons_rail_air,
            StringIds::label_icons_road_air,
            StringIds::label_icons_rail_road_air,
            StringIds::label_icons_water,
            StringIds::label_icons_rail_water,
            StringIds::label_icons_road_water,
            StringIds::label_icons_rail_road_water,
            StringIds::label_icons_air_water,
            StringIds::label_icons_rail_air_water,
            StringIds::label_icons_road_air_water,
            StringIds::label_icons_rail_road_air_water,
        };

        const auto label = enumValue(flags & StationFlags::allModes);
        return label_icons[label];
    }

    // 0x00426D52
    // used to return NodeMovementFlags on ebx
    std::optional<World::Pos3> getAirportMovementNodeLoc(const StationId stationId, uint8_t node)
    {
        auto* station = StationManager::get(stationId);
        auto tile = World::TileManager::get(station->airportStartPos);
        World::StationElement* elStation = nullptr;
        for (auto& el : tile)
        {
            elStation = el.as<World::StationElement>();
            if (elStation == nullptr)
            {
                continue;
            }

            if (elStation->baseZ() != station->airportStartPos.z / 4)
            {
                elStation = nullptr;
                continue;
            }
            break;
        }

        if (elStation == nullptr)
        {
            return {};
        }

        auto* airportObj = ObjectManager::get<AirportObject>(elStation->objectId());
        const auto movementNodes = airportObj->getMovementNodes();

        const auto& movementNode = movementNodes[node];
        auto nodeOffset = Math::Vector::rotate(World::Pos2(movementNode.x, movementNode.y) - World::Pos2(16, 16), elStation->rotation()) + World::Pos2(16, 16);
        auto nodeLoc = World::Pos3{ nodeOffset.x, nodeOffset.y, movementNode.z } + station->airportStartPos;
        if (!movementNode.hasFlags(AirportMovementNodeFlags::taxiing))
        {
            nodeLoc.z = station->airportStartPos.z + 255;
            if (!movementNode.hasFlags(AirportMovementNodeFlags::inFlight))
            {
                nodeLoc.z = 30 * 32;
            }
        }
        return { nodeLoc };
    }

    // 0x0048DBC2
    // Iterates over all station elements of a track piece apply function `func` to each station element
    template<typename Func>
    static void forEachStationElement(const World::Pos3 pos, const uint8_t rotation, World::TileElementEntry* firstStationEntry, Func&& func)
    {
        auto* firstElTrack = firstStationEntry->prev()->as<TrackElement>();
        assert(firstElTrack != nullptr);
        if (firstElTrack == nullptr)
        {
            return;
        }

        auto& trackPieces = TrackData::getTrackPiece(firstElTrack->trackId());
        for (auto& piece : trackPieces)
        {
            const auto trackLoc = pos + World::Pos3{ Math::Vector::rotate(World::Pos2{ piece.x, piece.y }, rotation), piece.z };
            auto tile = TileManager::get(trackLoc);
            bool hasPassedSurface = false;
            for (auto& el : tile)
            {
                auto* elSurface = el.as<World::SurfaceElement>();
                if (elSurface != nullptr)
                {
                    hasPassedSurface = true;
                    continue;
                }
                auto* elStation = el.as<StationElement>();
                if (elStation == nullptr)
                {
                    continue;
                }
                if (elStation->baseHeight() != trackLoc.z)
                {
                    continue;
                }
                auto* elTrack = el.prev()->as<TrackElement>();
                if (elTrack == nullptr)
                {
                    continue;
                }
                if (elTrack->sequenceIndex() != piece.index)
                {
                    continue;
                }
                if (elTrack->rotation() != rotation)
                {
                    continue;
                }
                func(el, trackLoc, hasPassedSurface);
            }
        }
    }

    static bool isStationTrackConnected(const World::Pos3 connectTrackPos, const uint8_t connectRotation, const CompanyId owner, const StationId stationId)
    {
        auto tile = TileManager::get(connectTrackPos);
        for (auto& el : tile)
        {
            auto* elTrack = el.as<TrackElement>();
            if (elTrack == nullptr)
            {
                continue;
            }
            if (!elTrack->hasStationElement())
            {
                continue;
            }
            if (elTrack->owner() != owner)
            {
                continue;
            }
            auto* nextElStation = el.next()->as<StationElement>();
            if (nextElStation == nullptr)
            {
                continue;
            }
            if (nextElStation->isAiAllocated() || nextElStation->isGhost())
            {
                continue;
            }
            if (nextElStation->stationId() != stationId)
            {
                continue;
            }

            uint16_t nextTad = (elTrack->trackId() << 3) | elTrack->rotation();

            if (elTrack->sequenceIndex() == 0 && connectRotation == TrackData::getUnkTrack(nextTad).rotationBegin)
            {
                const auto& nextTrackPiece = TrackData::getTrackPiece(elTrack->trackId())[0];
                if (elTrack->baseHeight() - nextTrackPiece.z == connectTrackPos.z)
                {
                    return true;
                }
            }
            if (elTrack->isFlag6())
            {
                nextTad |= (1U << 2);
                if (connectRotation == TrackData::getUnkTrack(nextTad).rotationBegin)
                {
                    const auto& nextTrackPiece = TrackData::getTrackPiece(elTrack->trackId())[elTrack->sequenceIndex()];
                    const auto startBaseHeight = elTrack->baseHeight() - (nextTrackPiece.z + TrackData::getUnkTrack(nextTad).pos.z);
                    if (startBaseHeight == connectTrackPos.z)
                    {
                        return true;
                    }
                }
            }
        }
        return false;
    }

    // 0x0048D794
    void sub_48D794(const Station& station)
    {
        for (auto i = 0U; i < station.stationTileSize; ++i)
        {
            auto pos = station.stationTiles[i];
            const uint8_t rotation = pos.z & 0x3;
            pos.z = Numerics::floor2(pos.z, 4);
            auto* stationEntry = [&pos]() -> World::TileElementEntry* {
                auto tile = TileManager::get(pos);
                for (auto& el : tile)
                {
                    auto* elStation = el.as<StationElement>();
                    if (elStation == nullptr)
                    {
                        continue;
                    }
                    if (elStation->baseHeight() != pos.z)
                    {
                        continue;
                    }
                    if (elStation->stationType() != StationType::trainStation)
                    {
                        break;
                    }
                    auto* elTrack = el.prev()->as<TrackElement>();
                    if (elTrack == nullptr)
                    {
                        continue;
                    }
                    if (elTrack->sequenceIndex() != 0)
                    {
                        continue;
                    }
                    return &el;
                }
                return nullptr;
            }();
            if (stationEntry == nullptr)
            {
                continue;
            }
            auto* elStation = stationEntry->as<StationElement>();
            if (elStation == nullptr)
            {
                continue;
            }

            // 0x0112C7AB
            bool isCovered = false;

            auto* stationObj = ObjectManager::get<TrainStationObject>(elStation->objectId());

            // Also resets the station sequence index to 0
            auto isStationElementCovered = [&isCovered](World::TileElementEntry& stEntry, const World::Pos3 pos, bool hasPassedSurface) {
                auto* elStation = stEntry.as<StationElement>();
                if (elStation == nullptr)
                {
                    return;
                }

                elStation->setSequenceIndex(0);

                isCovered |= [hasPassedSurface, &stEntry, elStation]() {
                    if (!hasPassedSurface)
                    {
                        return true;
                    }
                    else
                    {
                        auto* elTrack = stEntry.prev()->as<TrackElement>();
                        if (elTrack == nullptr)
                        {
                            return false;
                        }
                        if (elTrack->hasBridge())
                        {
                            auto* bridgeObj = ObjectManager::get<BridgeObject>(elTrack->bridge());
                            if ((bridgeObj->flags & BridgeObjectFlags::hasRoof) != BridgeObjectFlags::none)
                            {
                                return true;
                            }
                        }
                        if (stEntry.isLast())
                        {
                            return false;
                        }
                        auto* el = stEntry.next();
                        do
                        {
                            if (el->baseZ() != elStation->baseZ())
                            {
                                if (el->baseZ() - 4 < elStation->clearZ())
                                {
                                    return true;
                                }
                            }
                            el = el->next();
                        } while (!el->isLast());
                        return false;
                    }
                }();
                Ui::ViewportManager::invalidate(pos, elStation->baseHeight(), elStation->clearHeight());
            };

            forEachStationElement(pos, rotation, stationEntry, isStationElementCovered);
            if (isCovered || stationObj->var_0B == 0)
            {
                continue;
            }

            if (stationObj->var_0B != 1)
            {
                auto* elTrack = stationEntry->prev()->as<TrackElement>();
                if (elTrack == nullptr)
                {
                    continue;
                }
                const uint16_t tad = (elTrack->trackId() << 3) | elTrack->rotation();
                const auto& trackSize = World::TrackData::getUnkTrack(tad);
                const auto forwardTrackPos = pos + trackSize.pos;
                const auto forwardRotation = trackSize.rotationEnd;

                const auto forwardConnection = isStationTrackConnected(forwardTrackPos, forwardRotation, elTrack->owner(), elStation->stationId());
                if (!forwardConnection)
                {
                    continue;
                }
                auto backwardTrackPos = pos;
                const auto backwardRotation = kReverseRotation[trackSize.rotationBegin];
                if (backwardRotation < 12)
                {
                    backwardTrackPos += World::Pos3{ World::kRotationOffset[backwardRotation], 0 };
                }
                const auto backwardConnection = isStationTrackConnected(backwardTrackPos, backwardRotation, elTrack->owner(), elStation->stationId());
                if (!backwardConnection)
                {
                    continue;
                }

                auto setStationSequenceIndex = [](World::TileElementEntry& stEntry, const World::Pos3 pos, bool) {
                    auto* elStation = stEntry.as<StationElement>();
                    if (elStation != nullptr)
                    {
                        elStation->setSequenceIndex(1);
                        Ui::ViewportManager::invalidate(pos, elStation->baseHeight(), elStation->clearHeight());
                    }
                };
                forEachStationElement(pos, rotation, stationEntry, setStationSequenceIndex);
            }
        }
    }
}
