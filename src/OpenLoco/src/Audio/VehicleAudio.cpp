#include "Audio/VehicleAudio.h"
#include "Audio/Audio.h"
#include "Entities/EntityManager.h"
#include "Game.h"
#include "GameStateFlags.h"
#include "Location.hpp"
#include "Logging.h"
#include "Map/SurfaceElement.h"
#include "Map/TileManager.h"
#include "Objects/SoundObject.h"
#include "SceneManager.h"
#include "Ui/WindowManager.h"
#include "Vehicles/Vehicle.h"
#include "Vehicles/Vehicle2.h"
#include "Vehicles/VehicleHead.h"
#include "Vehicles/VehicleManager.h"
#include "Vehicles/VehicleTail.h"
#include <OpenLoco/Audio/AudioEngine.h>
#include <algorithm>
#include <cmath>
#include <limits>

using namespace OpenLoco::Ui;
using namespace OpenLoco::Diagnostics;

namespace OpenLoco::Audio
{
    constexpr int8_t kVolumeModifierZoomIncrement = -35;
    constexpr int8_t kVolumeModifierUnderground = -28;
    constexpr uint8_t kVolumeModifierMax = 255;
    constexpr int32_t kVolumeMin = -100'00;
    constexpr int32_t kVehicleVolumeCalcMin = -81'91;
    constexpr int32_t kPanFalloffStart = 2048;
    constexpr int32_t kPanFalloffEnd = 4096;

    static int8_t getZoomVolumeModifier(ZoomLevel zoom)
    {
        return std::clamp<int8_t>(static_cast<int8_t>(zoom), 0, 3) * kVolumeModifierZoomIncrement;
    }

    static bool isUnderground(const World::Pos3& pos)
    {
        if (pos.x == Location::null || !World::validCoords(pos))
        {
            return false;
        }
        auto* surface = World::TileManager::get(pos).surface();
        return surface->baseHeight() > pos.z;
    }

    static constexpr ReverbParams kTunnelReverb = {
        .density = 1.0f,
        .diffusion = 0.7f,
        .gain = 0.9f,
        .gainHF = 0.6f,
        .decayTime = 4.0f,
        .decayHFRatio = 0.5f,
        .reflectionsGain = 0.4f,
        .reflectionsDelay = 0.01f,
        .lateReverbGain = 2.0f,
        .lateReverbDelay = 0.025f,
    };

    static constexpr uint32_t kTunnelReverbSlot = 0;

    static ReverbId _tunnelReverb = ReverbId::null;

    void initialiseVehicleReverb()
    {
        _tunnelReverb = createReverb(kTunnelReverb);
    }

    static int32_t getFalloffVolume(int32_t pan)
    {
        const auto absPan = std::abs(pan);
        if (absPan <= kPanFalloffStart)
        {
            return 0;
        }
        if (absPan >= kPanFalloffEnd)
        {
            return kVolumeMin;
        }

        const auto remaining = static_cast<float>(kPanFalloffEnd - absPan) / (kPanFalloffEnd - kPanFalloffStart);
        return static_cast<int32_t>(2000.0f * std::log10(remaining * remaining));
    }

    static std::pair<Ui::Window*, Viewport*> findBestViewportForEntity(const World::Pos3& position, EntityId headId)
    {
        auto vpPos = World::gameToScreen(position, WindowManager::getCurrentRotation());

        auto main = WindowManager::getMainWindow();
        if (main != nullptr && main->viewports[0] != nullptr)
        {
            if (main->savedView.isEntityView() && main->savedView.entityId == headId)
            {
                return { main, main->viewports[0] };
            }
            if (main->viewports[0]->contains(vpPos))
            {
                return { main, main->viewports[0] };
            }
        }

        for (size_t i = 0; i < WindowManager::count(); i++)
        {
            auto w = WindowManager::get(i);
            if (w->type == WindowType::main || w->type == WindowType::news)
            {
                continue;
            }
            auto viewport = w->viewports[0];
            if (viewport == nullptr)
            {
                continue;
            }
            if (w->savedView.isEntityView() && w->savedView.entityId == headId)
            {
                return { w, viewport };
            }
            if (viewport->contains(vpPos))
            {
                return { w, viewport };
            }
        }

        if (main != nullptr && main->viewports[0] != nullptr)
        {
            return { main, main->viewports[0] };
        }

        return { nullptr, nullptr };
    }

    static float getPlaybackOffset(EntityId id)
    {
        return static_cast<uint16_t>(enumValue(id) * 40503U) / 65536.0f;
    }

    static AudioAttributes getVehicleAudioAttributes(const Vehicles::VehicleBase& base, const Vehicles::VehicleSound& soundParams, const Ui::Window& owner, const Viewport& viewport, const bool underground)
    {
        auto vpPos = World::gameToScreen(base.position, WindowManager::getCurrentRotation());
        const auto uiPoint = viewport.viewportToWindow(vpPos) + owner.position();

        const auto zoomVolumeModifier = getZoomVolumeModifier(viewport.zoom);

        constexpr int32_t kCoordMin = std::numeric_limits<coord_t>::min();
        constexpr int32_t kCoordMax = std::numeric_limits<coord_t>::max();
        const auto panX = calculatePan(static_cast<coord_t>(std::clamp(uiPoint.x, kCoordMin, kCoordMax)), Ui::width());
        const auto panY = calculatePan(static_cast<coord_t>(std::clamp(uiPoint.y, kCoordMin, kCoordMax)), Ui::height());

        const auto undergroundModifier = underground ? kVolumeModifierUnderground : 0;

        const auto falloffVolume = std::min(getFalloffVolume(panX), getFalloffVolume(panY));

        const auto overallVolumeModifier = std::max(kVolumeModifierMax + undergroundModifier + zoomVolumeModifier, 0);

        const auto volume = std::max(((soundParams.drivingSoundVolume * overallVolumeModifier) / 8) + kVehicleVolumeCalcMin + falloffVolume, kVolumeMin);

        AudioAttributes attribs{};
        attribs.volume = volume;
        attribs.pan = panX;
        attribs.frequency = soundParams.drivingSoundFrequency;
        return attribs;
    }

    static void stopVehicleSound(Vehicles::VehicleSound& sound)
    {
        if (sound.audioHandle != AudioHandle::null)
        {
            destroy(sound.audioHandle);
            sound.audioHandle = AudioHandle::null;
        }
        sound.activeSoundId = SoundObjectId::null;
    }

    static void tickSingleVehicleSound(Vehicles::VehicleBase& base, Vehicles::VehicleSound& sound, EntityId headId)
    {
        if (sound.drivingSoundId == SoundObjectId::null)
        {
            if (sound.audioHandle != AudioHandle::null)
            {
                stopVehicleSound(sound);
            }
            return;
        }

        auto [vpOwner, viewport] = findBestViewportForEntity(base.position, headId);
        if (viewport == nullptr)
        {
            setPitch(sound.audioHandle, sound.drivingSoundFrequency);
            setVolume(sound.audioHandle, kVolumeMin);
            return;
        }

        auto sid = makeObjectSoundId(sound.drivingSoundId);
        const auto underground = isUnderground(base.position);
        auto attribs = getVehicleAudioAttributes(base, sound, *vpOwner, *viewport, underground);

        if (sound.audioHandle == AudioHandle::null)
        {
            attribs.loop = shouldSoundLoop(sid);
            auto buffer = getSoundBuffer(sid);
            if (buffer)
            {
                sound.activeSoundId = sound.drivingSoundId;
                sound.audioHandle = create(*buffer, ChannelId::vehicles, attribs);
                setReverb(sound.audioHandle, kTunnelReverbSlot, underground ? _tunnelReverb : ReverbId::null);
                if (attribs.loop)
                {
                    setPlaybackOffset(sound.audioHandle, getPlaybackOffset(base.id));
                }
                Audio::play(sound.audioHandle);
            }
            return;
        }

        if (sound.drivingSoundId != sound.activeSoundId)
        {
            stopVehicleSound(sound);
            return;
        }

        setPan(sound.audioHandle, attribs.pan);
        setPitch(sound.audioHandle, attribs.frequency);
        setReverb(sound.audioHandle, kTunnelReverbSlot, underground ? _tunnelReverb : ReverbId::null);
        setVolume(sound.audioHandle, attribs.volume);
    }

    void tickVehicleNoise()
    {
        if (!Game::hasFlags(GameStateFlags::tileManagerLoaded))
        {
            return;
        }
        if (!isAudioEnabled())
        {
            return;
        }
        if (SceneManager::isPaused())
        {
            return;
        }

        for (auto* v : VehicleManager::VehicleList())
        {
            Vehicles::Vehicle train(*v);
            auto headId = v->id;
            tickSingleVehicleSound(*train.veh2, train.veh2->sound, headId);
            tickSingleVehicleSound(*train.tail, train.tail->sound, headId);
        }
    }

    void stopVehicleNoise()
    {
        for (auto* v : VehicleManager::VehicleList())
        {
            Vehicles::Vehicle train(*v);
            stopVehicleSound(train.veh2->sound);
            stopVehicleSound(train.tail->sound);
        }
        stopChannel(ChannelId::vehicles);
    }

    void stopVehicleNoise(EntityId head)
    {
        Vehicles::Vehicle train(head);
        stopVehicleSound(train.veh2->sound);
        stopVehicleSound(train.tail->sound);
    }

    void pauseVehicleNoise()
    {
        for (auto* v : VehicleManager::VehicleList())
        {
            Vehicles::Vehicle train(*v);
            pause(train.veh2->sound.audioHandle);
            pause(train.tail->sound.audioHandle);
        }
    }

    void unpauseVehicleNoise()
    {
        for (auto* v : VehicleManager::VehicleList())
        {
            Vehicles::Vehicle train(*v);
            unpause(train.veh2->sound.audioHandle);
            unpause(train.tail->sound.audioHandle);
        }
    }
}
