#include "GameCommands/Docks/CreatePort.h"
#include "Economy/Currency.h"
#include "Economy/Economy.h"
#include "Economy/Expenditures.h"
#include "GameCommands/GameCommands.h"
#include "Localisation/StringIds.h"
#include "Map/AnimationManager.h"
#include "Map/IndustryElement.h"
#include "Map/QuarterTile.h"
#include "Map/StationElement.h"
#include "Map/SurfaceElement.h"
#include "Map/TileClearance.h"
#include "Map/TileElement.h"
#include "Map/TileElementEntry.h"
#include "Map/TileLoop.hpp"
#include "Map/TileManager.h"
#include "Objects/DockObject.h"
#include "Objects/IndustryObject.h"
#include "Objects/LandObject.h"
#include "Objects/ObjectManager.h"
#include "OpenLoco/Engine/World.hpp"
#include "Scenario/ScenarioOptions.h"
#include "Types.hpp"
#include "World/Company.h"
#include "World/CompanyManager.h"
#include "World/Industry.h"
#include "World/Station.h"
#include "World/StationManager.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <utility>

namespace OpenLoco::GameCommands
{
    // 0x0049060C
    static StationManager::NearbyStation findNearbyStationDocks(World::Pos3 pos)
    {
        const auto tilePosA = World::toTileSpace(pos) - World::TilePos2(1, 1);
        const auto tilePosB = World::toTileSpace(pos) + World::TilePos2(2, 2);

        for (const auto tilePos : World::getClampedRange(tilePosA, tilePosB))
        {
            const auto tile = World::TileManager::get(tilePos);
            for (auto& el : tile)
            {
                auto* elStation = el.as<World::StationElement>();
                if (elStation == nullptr)
                {
                    continue;
                }
                if (elStation->stationType() != StationType::docks)
                {
                    continue;
                }
                if (elStation->isGhost() || elStation->isAiAllocated())
                {
                    continue;
                }
                if (elStation->owner() != getUpdatingCompanyId())
                {
                    continue;
                }
                return StationManager::NearbyStation{ elStation->stationId(), true };
            }
        }

        return StationManager::findNearbyStation(pos, getUpdatingCompanyId());
    }

    // 0x004906AC
    static StationManager::NearbyStation findNearbyStationDocksAi(World::Pos3 pos)
    {
        const auto tilePosA = World::toTileSpace(pos) - World::TilePos2(1, 1);
        const auto tilePosB = World::toTileSpace(pos) + World::TilePos2(2, 2);

        for (const auto tilePos : World::getClampedRange(tilePosA, tilePosB))
        {
            const auto tile = World::TileManager::get(tilePos);
            for (auto& el : tile)
            {
                auto* elStation = el.as<World::StationElement>();
                if (elStation == nullptr)
                {
                    continue;
                }
                if (elStation->stationType() != StationType::docks)
                {
                    continue;
                }
                if (elStation->isGhost())
                {
                    continue;
                }
                // This is the part that is different compared to findNearbyStationDocks
                if (!elStation->isAiAllocated())
                {
                    continue;
                }
                if (elStation->owner() != getUpdatingCompanyId())
                {
                    continue;
                }
                return StationManager::NearbyStation{ elStation->stationId(), true };
            }
        }

        return StationManager::findNearbyStation(pos, getUpdatingCompanyId());
    }

    enum class NearbyStationValidation
    {
        okay,
        requiresNewStation,
        failure,
    };

    // 0x0048BDCE & 0x0048BD40
    static std::pair<NearbyStationValidation, StationId> validateNearbyStation(const World::Pos3 pos, const Flags flags)
    {
        auto func = hasFlags(flags, Flags::aiAllocated) ? &findNearbyStationDocksAi : &findNearbyStationDocks;
        auto nearbyStation = func(pos);
        if (nearbyStation.id == StationId::null)
        {
            return std::make_pair(NearbyStationValidation::requiresNewStation, StationId::null);
        }

        // _lastPlacedTrackStationId = nearbyStation.id; set in callers
        auto* station = StationManager::get(nearbyStation.id);
        if (station->stationTileSize >= std::size(station->stationTiles))
        {
            if (nearbyStation.isPhysicallyAttached)
            {
                setErrorText(StringIds::station_too_large);
                return std::make_pair(NearbyStationValidation::failure, StationId::null);
            }
            return std::make_pair(NearbyStationValidation::requiresNewStation, StationId::null);
        }
        else
        {
            if (!hasFlags(flags, Flags::aiAllocated))
            {
                if (StationManager::exceedsStationSize(*station, pos))
                {
                    if (nearbyStation.isPhysicallyAttached)
                    {
                        setErrorText(StringIds::station_too_spread_out);
                        return std::make_pair(NearbyStationValidation::failure, StationId::null);
                    }
                    return std::make_pair(NearbyStationValidation::requiresNewStation, StationId::null);
                }
            }
        }
        return std::make_pair(NearbyStationValidation::okay, nearbyStation.id);
    }

    static bool isValidWaterIndustryPort(World::Pos2 pos)
    {
        for (auto& offset : kPortBorderOffsets)
        {
            const auto testPos = pos + World::toWorldSpace(offset);
            if (!World::TileManager::validCoords(testPos))
            {
                continue;
            }

            auto tile = World::TileManager::get(testPos);
            for (auto& el : tile)
            {
                auto* elIndustry = el.as<World::IndustryElement>();
                if (elIndustry == nullptr)
                {
                    continue;
                }
                if (elIndustry->isGhost())
                {
                    continue;
                }
                auto* industry = elIndustry->industry();
                auto* industryObj = ObjectManager::get<IndustryObject>(industry->objectId);
                if (industryObj->hasFlags(IndustryObjectFlags::builtOnWater))
                {
                    return true;
                }
            }
        }
        return false;
    }

    // 0x00493F0E
    static uint32_t createBuilding(const StationId stationId, const PortPlacementArgs& args, const Flags flags, World::TileClearance::RemovedBuildings& removedBuildings, const uint8_t buildingType)
    {
        // 0x00112C80B
        bool isWaterIndustryPort = false;
        if (World::TileManager::validCoords(args.pos))
        {
            auto* elSurface = World::TileManager::get(args.pos).surface();
            if (elSurface->water())
            {
                isWaterIndustryPort = isValidWaterIndustryPort(args.pos);
                if (!isWaterIndustryPort)
                {
                    setErrorText(StringIds::can_only_be_built_on_water_next_to_water_based_industry);
                    return kFailure;
                }
            }
        }

        auto* dockObj = ObjectManager::get<DockObject>(args.type);
        // This is identical to createIndustry but with a DockObject
        // TODO: look into making some sort of common version
        auto clearHeight = 0;
        const auto partHeights = dockObj->getBuildingPartHeights();
        for (auto part : dockObj->getBuildingParts(buildingType))
        {
            clearHeight += partHeights[part];
        }
        // ceil to 4
        clearHeight += 3;
        clearHeight &= ~3;

        currency32_t totalCost = 0;
        const auto buildingFootprint = getBuildingTileOffsets(true);
        for (auto& offset : buildingFootprint)
        {
            const auto tilePos = World::toTileSpace(World::Pos2(args.pos) + offset.pos);
            if (!World::TileManager::validCoords(tilePos))
            {
                setErrorText(StringIds::off_edge_of_map);
                return kFailure;
            }

            if (hasFlags(flags, Flags::apply) && !hasFlags(flags, Flags::ghost) && !hasFlags(flags, Flags::aiAllocated))
            {
                World::TileManager::removeAllWallsOnTileBelow(tilePos, (args.pos.z + clearHeight) / World::kSmallZStep);
            }

            // 0x0049434F same as TileClearance::tileClearFunction but collides on surfaces as well
            auto clearFunc = [pos = World::toWorldSpace(tilePos), &removedBuildings, flags, &totalCost](World::TileElementEntry& entry) {
                switch (entry.type())
                {
                    case World::ElementType::tree:
                        return World::TileClearance::clearTreeCollision(entry, pos, flags, totalCost);
                    case World::ElementType::building:
                        return World::TileClearance::clearBuildingCollision(entry, pos, removedBuildings, flags, totalCost);
                    default:
                        return World::TileClearance::ClearFuncResult::collision;
                }
            };

            // This is similar but not the same as createIndustry/createBuilding
            if (isWaterIndustryPort)
            {
                auto tile = World::TileManager::get(tilePos);
                auto* surface = tile.surface();
                if (surface->waterHeight() != args.pos.z)
                {
                    // TODO: Give a better message
                    setErrorText(StringIds::empty);
                    return kFailure;
                }
                if (surface->hasType6Flag())
                {
                    setErrorText(StringIds::water_channel_currently_needed_by_ships);
                    return kFailure;
                }
                const auto baseZ = args.pos.z / World::kSmallZStep;
                const auto clearZ = (args.pos.z + clearHeight) / World::kSmallZStep;

                World::QuarterTile qt(0xF, 0xF);
                if (!World::TileClearance::applyClearAtStandardHeight(World::toWorldSpace(tilePos), baseZ, clearZ, qt, clearFunc))
                {
                    return kFailure;
                }
            }
            else
            {
                auto tile = World::TileManager::get(tilePos);
                auto* surface = tile.surface();
                const auto argBaseZ = args.pos.z / World::kSmallZStep;
                const auto argClearZ = (args.pos.z + clearHeight) / World::kSmallZStep;
                const auto minBaseZ = std::min<World::SmallZ>(surface->baseZ(), argBaseZ);
                const auto maxBaseZ = std::max<World::SmallZ>(surface->baseZ(), argBaseZ);
                const auto baseZ = std::min<World::SmallZ>(minBaseZ, argClearZ);
                const auto clearZ = std::max<World::SmallZ>(maxBaseZ, argClearZ);

                World::QuarterTile qt(0xF, 0xF);
                if (!World::TileClearance::applyClearAtStandardHeight(World::toWorldSpace(tilePos), baseZ, clearZ, qt, clearFunc))
                {
                    return kFailure;
                }
            }

            if (!isWaterIndustryPort)
            {
                auto tile = World::TileManager::get(tilePos);
                auto* surface = tile.surface();
                auto baseZDiff = std::abs((args.pos.z / World::kSmallZStep) - surface->baseZ());
                if (surface->slope())
                {
                    baseZDiff++;
                }

                auto* landObj = ObjectManager::get<LandObject>(surface->terrain());
                totalCost += Economy::getInflationAdjustedCost(landObj->costFactor, landObj->costIndex, 10) * baseZDiff;
                // Flatten surfaces
                if (!hasFlags(flags, Flags::ghost) && hasFlags(flags, Flags::apply))
                {
                    if (surface->slope() || args.pos.z != surface->baseHeight())
                    {
                        if (hasFlags(flags, Flags::aiAllocated))
                        {
                            surface->setAiAllocated(true);
                        }
                        else
                        {
                            surface->setBaseZ(args.pos.z / World::kSmallZStep);
                            surface->setClearZ(args.pos.z / World::kSmallZStep);
                            surface->setSlope(0);
                            surface->setSnowCoverage(0);
                            surface->setGrowthStage(0);
                        }

                        if (shouldInvalidateTile(flags))
                        {
                            World::TileManager::mapInvalidateTileFull(World::toWorldSpace(tilePos));
                        }
                    }
                }
            }

            // Create new tile
            if (hasFlags(flags, Flags::apply))
            {
                if (!hasFlags(flags, Flags::ghost) && !hasFlags(flags, Flags::aiAllocated))
                {
                    World::TileManager::removeSurfaceIndustry(World::toWorldSpace(tilePos));
                    World::TileManager::setTerrainStyleAsCleared(World::toWorldSpace(tilePos));
                }
                auto* stationEntry = World::TileManager::insertElement<World::StationElement>(World::toWorldSpace(tilePos), args.pos.z / World::kSmallZStep, 0xF);
                if (stationEntry == nullptr)
                {
                    return kFailure;
                }
                auto& elStation = stationEntry->get<World::StationElement>();
                elStation.setClearZ((clearHeight / World::kSmallZStep) + elStation.baseZ());
                elStation.setRotation(args.rotation);
                elStation.setObjectId(args.type);
                elStation.setStationType(StationType::docks);
                elStation.setOwner(getUpdatingCompanyId());
                elStation.setUnk4SLR4(0);
                elStation.setBuildingType(buildingType);
                if (!hasFlags(flags, Flags::ghost))
                {
                    elStation.setStationId(stationId);
                }
                else
                {
                    elStation.setStationId(static_cast<StationId>(0));
                }
                elStation.setGhost(hasFlags(flags, Flags::ghost));
                elStation.setSequenceIndex(offset.index);
                World::AnimationManager::createAnimation(8, World::toWorldSpace(tilePos), elStation.baseZ());

                elStation.setAiAllocated(hasFlags(flags, Flags::aiAllocated));
                if (shouldInvalidateTile(flags))
                {
                    World::TileManager::mapInvalidateTileFull(World::toWorldSpace(tilePos));
                }

                Scenario::getOptions().madeAnyChanges = 1;
            }
        }
        return totalCost;
    }

    // 0x004FEB80 & 0x004FEB90
    static constexpr std::array<std::array<World::Pos2, 2>, 4> kRotationToBuildingFront = {
        std::array<World::Pos2, 2>{
            World::Pos2{ 64, 0 },
            World::Pos2{ 64, 32 },
        },
        std::array<World::Pos2, 2>{
            World::Pos2{ 0, -32 },
            World::Pos2{ 32, -32 },
        },
        std::array<World::Pos2, 2>{
            World::Pos2{ -32, 32 },
            World::Pos2{ -32, 0 },
        },
        std::array<World::Pos2, 2>{
            World::Pos2{ 32, 64 },
            World::Pos2{ 0, 64 },
        },
    };

    static bool tileHasWater(World::Pos2 pos)
    {
        if (!World::TileManager::validCoords(pos))
        {
            return false;
        }
        auto* elSurface = World::TileManager::get(pos).surface();
        if (elSurface->water() == 0)
        {
            return false;
        }
        return true;
    }

    static currency32_t createPort(const PortPlacementArgs& args, const Flags flags)
    {
        setExpenditureType(ExpenditureType::Construction);
        setPosition(args.pos + World::Pos3(16, 16, 0));

        auto& returnState = getLegacyReturnState();
        returnState.lastPlacedDock = StationId::null;
        returnState.lastConstructedAdjoiningStationPos = World::Pos2(-1, -1);
        returnState.lastConstructedAdjoiningStation = StationId::null;

        if (hasFlags(flags, Flags::apply) && !hasFlags(flags, Flags::aiAllocated))
        {
            companySetObservation(getUpdatingCompanyId(), ObservationStatus::buildingDock, World::Pos2(args.pos) + World::Pos2{ 16, 16 }, EntityId::null, args.type);
        }

        if (!World::TileManager::checkFreeElementsAndReorganise())
        {
            return kFailure;
        }

        for (auto& frontTile : kRotationToBuildingFront[args.rotation])
        {
            const auto frontPos = frontTile + args.pos;
            if (!tileHasWater(frontPos))
            {
                setErrorText(StringIds::requires_water_in_front_of_dock);
                return kFailure;
            }
        }

        if (hasFlags(flags, Flags::ghost) && hasFlags(flags, Flags::apply))
        {
            returnState.lastConstructedAdjoiningStationPos = args.pos;
            auto nearbyStation = hasFlags(flags, Flags::aiAllocated) ? findNearbyStationDocksAi(args.pos) : findNearbyStationDocks(args.pos);
            returnState.lastConstructedAdjoiningStation = nearbyStation.id;
        }

        if (!hasFlags(flags, Flags::ghost))
        {
            if (hasFlags(flags, Flags::apply))
            {
                auto [result, nearbyStationId] = validateNearbyStation(args.pos, flags);
                switch (result)
                {
                    case NearbyStationValidation::failure:
                        // Odd???
                        break;
                    case NearbyStationValidation::requiresNewStation:
                    {
                        const auto newStationId = StationManager::allocateNewStation(args.pos, getUpdatingCompanyId(), 3);
                        if (newStationId != StationId::null)
                        {
                            returnState.lastPlacedDock = newStationId;
                            auto* station = StationManager::get(newStationId);
                            station->updateLabel();
                        }
                    }
                    break;
                    case NearbyStationValidation::okay:
                        returnState.lastPlacedDock = nearbyStationId;
                        break;
                }
            }
            else
            {
                // Same as the other branch but deallocate after allocating and return failure on failure
                auto [result, nearbyStationId] = validateNearbyStation(args.pos, flags);
                switch (result)
                {
                    case NearbyStationValidation::failure:
                        return kFailure;
                    case NearbyStationValidation::requiresNewStation:
                    {
                        const auto newStationId = StationManager::allocateNewStation(args.pos, getUpdatingCompanyId(), 3);
                        if (newStationId == StationId::null)
                        {
                            return kFailure;
                        }
                        StationManager::deallocateStation(newStationId);
                        // _lastPlacedDockStationId not set but that's fine since this is the no apply side
                    }
                    break;
                    case NearbyStationValidation::okay:
                        returnState.lastPlacedDock = nearbyStationId;
                        break;
                }
            }
        }

        auto* dockObj = ObjectManager::get<DockObject>(args.type);
        currency32_t totalCost = Economy::getInflationAdjustedCost(dockObj->buildCostFactor, dockObj->costIndex, 7);

        World::TileClearance::RemovedBuildings removedBuildings{};
        const auto buildingCost = createBuilding(returnState.lastPlacedDock, args, flags, removedBuildings, 0);
        if (buildingCost == kFailure)
        {
            return kFailure;
        }
        totalCost += buildingCost;

        if (!hasFlags(flags, Flags::ghost) && hasFlags(flags, Flags::apply))
        {
            addTileToStation(returnState.lastPlacedDock, args.pos, args.rotation);

            auto* station = StationManager::get(returnState.lastPlacedDock);
            station->invalidate();
            recalculateStationModes(returnState.lastPlacedDock);
            recalculateStationCenter(returnState.lastPlacedDock);
            station->updateLabel();
            station->invalidate();
            sub_48D794(*station);
        }
        if (!hasFlags(flags, Flags::ghost | Flags::aiAllocated) && hasFlags(flags, Flags::apply))
        {
            playConstructionPlacementSound(args.pos);
        }

        // Vanilla did this check wrong
        if (hasFlags(flags, Flags::apply) && CompanyManager::isPlayerCompany(getUpdatingCompanyId()))
        {
            companyEmotionEvent(getUpdatingCompanyId(), Emotion::thinking);
        }
        return totalCost;
    }

    // 0x00493AA7
    void createPort(registers& regs, const Flags flags)
    {
        regs.ebx = createPort(PortPlacementArgs(regs), flags);
    }
}
