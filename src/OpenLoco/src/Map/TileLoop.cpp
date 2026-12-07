#include "Map/TileLoop.hpp"
#include "Map/TileManager.h"
#include "OpenLoco/Engine/World.hpp"

namespace OpenLoco::World
{
    TilePosRangeView getClampedRange(const TilePos2& posA, const TilePos2& posB)
    {
        auto clampedA = TileManager::clampTileCoords(posA);
        auto clampedB = TileManager::clampTileCoords(posB);
        return TilePosRangeView(clampedA, clampedB);
    }

    TilePosRangeView getClampedRange(const Pos2& posA, const Pos2& posB)
    {
        auto clampedA = TileManager::clampCoords(posA);
        auto clampedB = TileManager::clampCoords(posB);
        return TilePosRangeView(toTileSpace(clampedA), toTileSpace(clampedB));
    }

    TilePosRangeView getDrawableTileRange()
    {
        return TilePosRangeView({ 1, 1 }, { TileManager::getMapColumns() - 2, TileManager::getMapRows() - 2 });
    }

    TilePosRangeView getWorldRange()
    {
        return TilePosRangeView({ 0, 0 }, { TileManager::getMapColumns() - 1, TileManager::getMapRows() - 1 });
    }
}
