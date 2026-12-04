#pragma once

#include "EntityManager.h"
#include <OpenLoco/Engine/World.hpp>
#include <vector>

namespace OpenLoco::EntityTweener
{
    void preTick();
    void postTick();
    void removeEntity(const EntityBase* entity);
    void tween(float alpha);
    void restore();
    void reset();
}
