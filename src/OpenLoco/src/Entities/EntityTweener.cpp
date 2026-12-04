#include "Entities/EntityTweener.h"
#include "Entities/Entity.h"
#include "OpenLoco.h"
#include "Vehicles/Vehicle.h"
#include <cmath>
#include <iostream>

namespace OpenLoco::EntityTweener
{
    using EntityListType = EntityManager::EntityListType;
    using EntityListIterator = EntityManager::ListIterator<EntityBase, &EntityBase::nextEntityId>;

    static std::vector<EntityBase*> _entities;
    static std::vector<World::Pos3> _prePos;
    static std::vector<World::Pos3> _postPos;
    static std::vector<bool> _tweened;

    template<EntityListType id, typename Pred>
    void populateEntities(std::vector<EntityBase*>& list, std::vector<World::Pos3>& posList, const Pred& pred)
    {
        auto entsView = EntityManager::EntityList<EntityListIterator, id>();
        for (auto* ent : entsView)
        {
            if (!pred(ent))
            {
                continue;
            }

            list.push_back(ent);
            posList.emplace_back(ent->position);
        }
    }

    void preTick()
    {
        restore();
        reset();
        populateEntities<EntityListType::misc>(_entities, _prePos, [](auto*) { return true; });
        populateEntities<EntityListType::vehicle>(_entities, _prePos, [](auto* ent) {
            const auto* vehicle = ent->template asBase<Vehicles::VehicleBase>();
            if (vehicle == nullptr)
            {
                // This can be never null but makes the compiler happy.
                return false;
            }
            return vehicle->isVehicleBody() || vehicle->isVehicleBogie();
        });
        _tweened.assign(_entities.size(), false);
    }

    void postTick()
    {
        for (auto* ent : _entities)
        {
            if (ent == nullptr || ent->id == EntityId::null)
            {
                // Sprite was removed, add a dummy position to keep the index aligned.
                _postPos.emplace_back(0, 0, 0);
            }
            else
            {
                _postPos.emplace_back(ent->position);
            }
        }
    }

    void removeEntity(const EntityBase* entity)
    {
        auto it = std::find(_entities.begin(), _entities.end(), entity);
        if (it != _entities.end())
        {
            *it = nullptr;
        }
    }

    void tween(float alpha)
    {
        const float inv = (1.0f - alpha);

        for (size_t i = 0; i < _entities.size(); ++i)
        {
            _tweened[i] = false;

            auto* ent = _entities[i];
            if (ent == nullptr)
            {
                continue;
            }

            auto& posA = _prePos[i];
            auto& posB = _postPos[i];

            if (posA == posB)
            {
                continue;
            }
            
            if (ent->position != posB)
            {
                continue;
            }
            
            auto newPos = World::Pos3{ static_cast<coord_t>(std::round(posB.x * alpha + posA.x * inv)),
                                       static_cast<coord_t>(std::round(posB.y * alpha + posA.y * inv)),
                                       static_cast<coord_t>(std::round(posB.z * alpha + posA.z * inv)) };

            if (ent->position == newPos)
            {
                continue;
            }

            ent->moveTo(newPos);
            _tweened[i] = true;
        }
    }

    void restore()
    {
        for (size_t i = 0; i < _entities.size(); ++i)
        {
            if (!_tweened[i])
            {
                continue;
            }
            _tweened[i] = false;

            auto* ent = _entities[i];
            if (ent == nullptr)
            {
                continue;
            }

            auto& newPos = _postPos[i];

            if (ent->position == newPos)
            {
                continue;
            }

            ent->moveTo(newPos);
        }
    }

    void reset()
    {
        _entities.clear();
        _prePos.clear();
        _postPos.clear();
        _tweened.clear();
    }

}
