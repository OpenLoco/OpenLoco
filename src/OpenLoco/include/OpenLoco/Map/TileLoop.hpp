#pragma once

#include "OpenLoco/Engine/World.hpp"
#include <cassert>
#include <cstdint>
#include <iterator>

namespace OpenLoco::World::TileManager
{
    int32_t getMapWidth();
    int32_t getMapHeight();
}

namespace OpenLoco::World
{
#pragma pack(push, 1)
    struct TileLoop
    {
    private:
        Pos2 _pos;

    public:
        TileLoop() = default;
        explicit TileLoop(const Pos2& startPos)
            : _pos(startPos)
        {
        }
        Pos2 current() const { return _pos; }
        Pos2& currentPos() { return _pos; }
        Pos2 next()
        {
            _pos.x += kTileSize;
            if (_pos.x >= TileManager::getMapWidth() - 1)
            {
                _pos.x = 0;
                _pos.y += kTileSize;
                if (_pos.y >= TileManager::getMapHeight() - 1)
                {
                    _pos.y = 0;
                }
            }
            return _pos;
        }
    };
#pragma pack(pop)

    // Loops over a range from bottomLeft to topRight inclusive
    struct TilePosRangeView
    {
    private:
        TilePos2 _bottomLeft;
        TilePos2 _topRight;

        class Iterator
        {
        private:
            const TilePos2 _bottomLeft;
            const TilePos2 _topRight;
            TilePos2 _pos;

        public:
            Iterator(const TilePos2& bottomLeft, const TilePos2& topRight)
                : _bottomLeft(bottomLeft)
                , _topRight(topRight)
                , _pos(bottomLeft)
            {
            }

            Iterator& operator++()
            {
                if (_pos.x >= _topRight.x)
                {
                    _pos.x = _bottomLeft.x;
                    _pos.y++;
                }
                else
                {
                    _pos.x++;
                }
                return *this;
            }

            Iterator operator++(int)
            {
                Iterator retval = *this;
                ++(*this);
                return retval;
            }

            bool operator==(const Iterator& other) const
            {
                return _pos == other._pos;
            }

            const TilePos2& operator*()
            {
                return _pos;
            }
            // iterator traits
            using difference_type = std::ptrdiff_t;
            using value_type = const TilePos2;
            using pointer = TilePos2*;
            using reference = const TilePos2&;
            using iterator_category = std::forward_iterator_tag;
        };

    public:
        TilePosRangeView(const TilePos2& bottomLeft, const TilePos2& topRight)
            : _bottomLeft(bottomLeft)
            , _topRight(topRight)
        {
            assert(bottomLeft.x <= topRight.x);
            assert(bottomLeft.y <= topRight.y);
        }

        Iterator begin() const { return { _bottomLeft, _topRight }; }
        Iterator end() const
        {
            // End iterator must be 1 step past the end so that loop is inclusive
            return { TilePos2(_bottomLeft.x, _topRight.y + 1), _topRight };
        }
    };

    TilePosRangeView getClampedRange(const TilePos2& posA, const TilePos2& posB);
    TilePosRangeView getClampedRange(const Pos2& posA, const Pos2& posB);
    TilePosRangeView getDrawableTileRange();
    TilePosRangeView getWorldRange();
}
