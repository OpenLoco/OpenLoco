#include "Audio/Audio.h"
#include "Audio/AmbientAudio.h"
#include "Audio/VehicleAudio.h"
#include "Config.h"
#include "Environment.h"
#include "Localisation/StringIds.h"
#include "Logging.h"
#include "Map/SurfaceElement.h"
#include "Map/TileManager.h"
#include "Objects/ObjectManager.h"
#include "Objects/SoundObject.h"
#include "SceneManager.h"
#include "Ui/WindowManager.h"
#include <OpenLoco/Audio/AudioEngine.h>
#include <OpenLoco/Core/Exception.hpp>
#include <OpenLoco/Core/FileStream.h>
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>
#include <unordered_map>

#ifdef _WIN32
#define __HAS_DEFAULT_DEVICE__
#endif

using namespace OpenLoco::Environment;
using namespace OpenLoco::Ui;
using namespace OpenLoco::Utility;
using namespace OpenLoco::Diagnostics;

namespace OpenLoco::Audio
{
    static constexpr int32_t kPlayAtCentre = 0x8000;
    static constexpr int32_t kPlayAtLocation = 0x8001;
    static constexpr int32_t kVolumeDbMin = -10000;

    static constexpr ReverbParams kDistantReverb = {
        .density = 1.0f,
        .diffusion = 0.3f,
        .gain = 0.6f,
        .gainHF = 0.15f,
        .decayTime = 3.0f,
        .decayHFRatio = 0.5f,
        .reflectionsGain = 0.0f,
        .reflectionsDelay = 0.03f,
        .lateReverbGain = 1.26f,
        .lateReverbDelay = 0.1f,
    };
    static constexpr uint32_t kDistantReverbSlot = 1;

    struct DistanceEffect
    {
        float directGain;
        float directGainHF;
        float reverbGain;
    };

    static constexpr std::array<DistanceEffect, 4> kDistanceEffects = { {
        { 1.0f, 1.0f, 0.0f },
        { 1.0f, 0.6f, 0.03f },
        { 1.0f, 0.3f, 0.08f },
        { 1.0f, 0.12f, 0.15f },
    } };

    static ReverbId _distantReverb = ReverbId::null;
    static float _distantReverbGain = 0.0f;

    struct LocatedSound
    {
        AudioHandle handle;
        SoundId id;
        World::Pos3 loc;
        AudioAttributes attribs;
    };

    static std::vector<LocatedSound> _locatedSounds;

    static constexpr float kListenerElevation = std::numbers::pi_v<float> / 6.0f;
    static constexpr float kListenerHalfFov = std::numbers::pi_v<float> / 6.0f;
    static constexpr float kListenerHeightScale = 0.8164966f;
    static constexpr int32_t kListenerMinViewWidth = 64;

    struct Listener
    {
        const Viewport* viewport = nullptr;
        int32_t viewX{};
        int32_t viewY{};
        int32_t viewWidth{};
        int32_t viewHeight{};
        int32_t rotation{};
        float screenX{};
        float ground{};
        float height{};
        float distance{};
        float scale{};
    };

    static Listener _listener;

    static bool _audioIsEnabled = true;
    static std::vector<std::string> _devices;

    static std::vector<BufferId> _samples;
    static std::unordered_map<uint16_t, BufferId> _objectSamples;
    static std::unordered_map<PathId, BufferId> _musicSamples;

    static void playSound(SoundId id, ChannelId channel, const World::Pos3& loc, int32_t volume, int32_t pan, int32_t frequency);

    static BufferId loadSoundFromWaveMemory(const WAVEFORMATEX& format, const void* pcm, size_t pcmLen)
    {
        AudioFormat fmt{};
        fmt.sampleRate = format.nSamplesPerSec;
        fmt.channels = format.nChannels;
        fmt.bitsPerSample = format.wBitsPerSample;
        return loadBuffer(std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(pcm), pcmLen), fmt);
    }

    static std::vector<BufferId> loadSoundsFromCSS(const fs::path& path)
    {
        Logging::verbose("loadSoundsFromCSS({})", path.string());

        try
        {
            std::vector<BufferId> results;

            FileStream fs(path, StreamMode::read);
            auto numSounds = fs.readValue<uint32_t>();

            std::vector<uint32_t> soundOffsets(numSounds, 0);
            fs.read(soundOffsets.data(), numSounds * sizeof(uint32_t));

            std::vector<std::byte> pcm;
            for (uint32_t i = 0; i < numSounds; i++)
            {
                fs.setPosition(soundOffsets[i]);

                auto pcmLen = fs.readValue<uint32_t>();
                auto format = fs.readValue<WAVEFORMATEX>();

                pcm.resize(pcmLen);
                fs.read(pcm.data(), pcmLen);

                results.push_back(loadSoundFromWaveMemory(format, pcm.data(), pcmLen));
            }

            return results;
        }
        catch (const std::exception& ex)
        {
            Logging::error("loadSoundsFromCSS({}) failed: {}", path.string(), ex.what());
            return {};
        }
    }

    std::optional<BufferId> loadMusicSample(PathId asset)
    {
        auto res = _musicSamples.find(asset);
        if (res != std::end(_musicSamples))
        {
            return res->second;
        }

        const auto path = Environment::getPath(asset);
        try
        {
            FileStream fs(path, StreamMode::read);

            const auto sig = fs.readValue<uint32_t>();
            if (sig != 0x46464952)
            {
                throw Exception::RuntimeError("Invalid signature.");
            }

            fs.readValue<uint32_t>();

            const auto riffType = fs.readValue<uint32_t>();
            if (riffType != 0x45564157)
            {
                throw Exception::RuntimeError("Invalid format.");
            }

            const auto fmtMarker = fs.readValue<uint32_t>();
            if (fmtMarker != 0x20746d66 && fmtMarker != 0x00746d66)
            {
                throw Exception::RuntimeError("Invalid format marker.");
            }

            fs.readValue<uint32_t>();

            const auto typeFormat = fs.readValue<uint16_t>();
            if (typeFormat != 1)
            {
                throw Exception::RuntimeError("Invalid format type, expected PCM.");
            }

            const auto channels = fs.readValue<uint16_t>();
            const auto sampleRate = fs.readValue<uint32_t>();

            fs.readValue<uint32_t>();
            fs.readValue<uint16_t>();

            const auto bits = fs.readValue<uint16_t>();

            const auto dataMarker = fs.readValue<uint32_t>();
            if (dataMarker != 0x61746164)
            {
                throw Exception::RuntimeError("Invalid data marker.");
            }

            const auto pcmLen = fs.readValue<uint32_t>();

            std::vector<std::uint8_t> pcm(pcmLen);
            fs.read(pcm.data(), pcmLen);

            AudioFormat fmt{};
            fmt.sampleRate = sampleRate;
            fmt.channels = channels;
            fmt.bitsPerSample = bits;
            auto id = loadBuffer(std::span<const uint8_t>(pcm.data(), pcmLen), fmt);
            _musicSamples[asset] = id;

            return id;
        }
        catch (const std::exception& ex)
        {
            Logging::error("Unable to load music sample '{}': {}", path, ex.what());
            return std::nullopt;
        }
    }

    static void disposeSamples()
    {
        for (auto& buf : _samples)
        {
            unloadBuffer(buf);
        }
        _samples.clear();
        for (auto& [_, buf] : _objectSamples)
        {
            unloadBuffer(buf);
        }
        _objectSamples.clear();
        for (auto& [_, buf] : _musicSamples)
        {
            unloadBuffer(buf);
        }
        _musicSamples.clear();
    }

    static void reinitialise()
    {
        disposeDSound();
        initialiseDSound();
    }

    static size_t getDeviceIndex(const std::string_view& deviceName)
    {
        if (deviceName.empty())
        {
            return 0;
        }

        if (_devices.empty())
        {
            getDevices();
        }

        auto fr = std::find(_devices.begin(), _devices.end(), deviceName);
        if (fr != _devices.end())
        {
            return fr - _devices.begin();
        }
        return std::numeric_limits<size_t>().max();
    }

    void initialiseDSound()
    {
        const auto& cfg = Config::get();
        openDevice(cfg.audio.device);
        initialize();
        initialiseVehicleReverb();
        _distantReverb = createReverb(kDistantReverb);

        setChannelVolume(ChannelId::master, percentToDb(cfg.audio.masterVolume));
        setChannelVolume(ChannelId::music, percentToDb(cfg.audio.musicVolume));
        setChannelVolume(ChannelId::effects, percentToDb(cfg.audio.effectsVolume));
        setChannelVolume(ChannelId::vehicles, percentToDb(cfg.audio.vehiclesVolume));
        setChannelVolume(ChannelId::ui, percentToDb(cfg.audio.uiVolume));
        setChannelVolume(ChannelId::ambient, percentToDb(cfg.audio.ambientVolume));

        auto css1path = Environment::getPath(Environment::PathId::css1);
        _samples = loadSoundsFromCSS(css1path);
    }

    void disposeDSound()
    {
        stopVehicleNoise();
        stopAmbientNoise();
        stopMusic();
        disposeSamples();
        shutdown();
    }

    void close()
    {
        stopAll();
    }

#ifdef __HAS_DEFAULT_DEVICE__
    static const char* getDefaultDeviceName()
    {
        return StringManager::getString(StringIds::default_audio_device_name);
    }
#endif

    const std::vector<std::string>& getDevices()
    {
        _devices.clear();
#ifdef __HAS_DEFAULT_DEVICE__
        auto* ddChar = getDefaultDeviceName();
        std::string defaultDevice = ddChar == nullptr ? "" : std::string(ddChar);
        if (!defaultDevice.empty())
        {
            _devices.emplace_back(getDefaultDeviceName());
        }
#endif
        auto newDevices = getAvailableDevices();
        for (auto& device : newDevices)
        {
#ifdef __HAS_DEFAULT_DEVICE__
            if (defaultDevice.empty() || device != defaultDevice)
#endif
            {
                _devices.push_back(device);
            }
        }
        return _devices;
    }

    const char* getCurrentDeviceName()
    {
        auto index = getCurrentDevice();
        if (index == 0)
        {
#ifdef __HAS_DEFAULT_DEVICE__
            return getDefaultDeviceName();
#else
            if (!_devices.empty())
            {
                return _devices[0].c_str();
            }
#endif
        }

        const auto& cfg = Config::get();
        return cfg.audio.device.c_str();
    }

    size_t getCurrentDevice()
    {
        const auto& cfg = Config::get();
        return getDeviceIndex(cfg.audio.device);
    }

    void setDevice(size_t index)
    {
        if (index < _devices.size())
        {
            auto& cfg = Config::get();
#ifdef __HAS_DEFAULT_DEVICE__
            if (index == 0)
            {
                cfg.audio.device = {};
            }
            else
#endif
            {
                cfg.audio.device = _devices[index];
            }
            Config::write();
            reinitialise();
        }
    }

    void toggleSound()
    {
        _audioIsEnabled = !_audioIsEnabled;
        if (_audioIsEnabled)
        {
            return;
        }

        stopVehicleNoise();
        stopAmbientNoise();
        stopMusic();
        Config::write();
    }

    void pauseSound()
    {
        pauseVehicleNoise();
        stopAmbientNoise();
        if (!SceneManager::isTitleMode())
        {
            pauseMusic();
        }
    }

    void unpauseSound()
    {
        unpauseVehicleNoise();
        unpauseMusic();
    }

    static const SoundObject* getSoundObject(SoundId id)
    {
        auto idx = (int32_t)id & ~0x8000;
        return ObjectManager::get<SoundObject>(idx);
    }

    static std::pair<Window*, Viewport*> findBestViewportForSound(viewport_pos vpos)
    {
        auto w = WindowManager::find(WindowType::main, 0);
        if (w != nullptr)
        {
            auto viewport = w->viewports[0];
            if (viewport != nullptr && viewport->contains(vpos))
            {
                return { w, viewport };
            }
        }

        for (auto i = (int32_t)WindowManager::count() - 1; i >= 0; i--)
        {
            w = WindowManager::get(i);
            if (w != nullptr && w->type != WindowType::main && w->type != WindowType::news)
            {
                auto viewport = w->viewports[0];
                if (viewport != nullptr && viewport->contains(vpos))
                {
                    return { w, viewport };
                }
            }
        }

        return { nullptr, nullptr };
    }

    static constexpr std::array<int32_t, 32> kSoundVolumeTable = { {
        // clang-format off
           0,    0,    0,    0,    0, -400,    0,    0,
           0,    0,    0, -500,    0,    0,    0,    0,
           0,    0,    0,    0,    0,    0, -1900,    0,
           0,    0, -600, -600, -600, -600, -600, -600,
        // clang-format on
    } };

    static int32_t getVolumeForSoundId(SoundId id)
    {
        if (isObjectSoundId(id))
        {
            auto obj = getSoundObject(id);
            if (obj != nullptr)
            {
                return obj->volume;
            }
            return 0;
        }
        else
        {
            return kSoundVolumeTable[static_cast<int32_t>(id)];
        }
    }

    static int32_t calculateVolumeFromViewport([[maybe_unused]] SoundId id, const World::Pos3& mpos, const Viewport& viewport)
    {
        auto volume = 0;
        auto zVol = 0;
        auto tile = World::TileManager::get(mpos);
        if (!tile.isNull())
        {
            auto surface = tile.surface();
            if (surface != nullptr)
            {
                if ((surface->baseHeight()) - 5 > mpos.z)
                {
                    zVol = 8;
                }
            }
            if (zVol != 0 || !Config::get().audio.enable3DAudio)
            {
                const auto zoomAttenuation = std::max<int8_t>(static_cast<int8_t>(viewport.zoom), ZoomLevel::full);
                volume = ((-1024 * zoomAttenuation - 1) << zVol) + 1;
            }
        }
        return volume;
    }

    void playSound(SoundId id, ChannelId channel, const World::Pos3& loc)
    {
        playSound(id, channel, loc, kPlayAtLocation);
    }

    void playSound(SoundId id, ChannelId channel, int32_t pan)
    {
        playSound(id, channel, {}, pan);
    }

    bool shouldSoundLoop(SoundId id)
    {
        if (!isObjectSoundId(id))
        {
            return false;
        }

        auto obj = getSoundObject(id);
        return obj->shouldLoop != 0;
    }

    void playSound(SoundId id, ChannelId channel, const World::Pos3& loc, int32_t volume, int32_t frequency)
    {
        playSound(id, channel, loc, volume, kPlayAtLocation, frequency);
    }

    void playSound(SoundId id, ChannelId channel, const World::Pos3& loc, int32_t pan)
    {
        playSound(id, channel, loc, 0, pan, 22050);
    }

    constexpr int32_t kVpSizeMin = 64;

    int32_t calculatePan(const coord_t coord, const int32_t screenSize)
    {
        const auto relativePosition = (coord << 16) / std::max(screenSize, kVpSizeMin);
        return (relativePosition - (1 << 15)) / 16;
    }

    static const Listener& getListener(const Viewport& viewport)
    {
        const auto rotation = WindowManager::getCurrentRotation();
        if (_listener.viewport == &viewport
            && _listener.viewX == viewport.viewX
            && _listener.viewY == viewport.viewY
            && _listener.viewWidth == viewport.viewWidth
            && _listener.viewHeight == viewport.viewHeight
            && _listener.rotation == rotation)
        {
            return _listener;
        }

        const auto height = World::TileManager::getHeight(viewport.getCentreMapPosition()).landHeight;
        const auto unitsPerPixel = 1.0f / (2.0f * std::numbers::sqrt2_v<float> * std::tan(kListenerHalfFov));

        _listener.viewport = &viewport;
        _listener.viewX = viewport.viewX;
        _listener.viewY = viewport.viewY;
        _listener.viewWidth = viewport.viewWidth;
        _listener.viewHeight = viewport.viewHeight;
        _listener.rotation = rotation;
        _listener.screenX = viewport.viewX + viewport.viewWidth / 2.0f;
        _listener.ground = viewport.viewY + viewport.viewHeight / 2.0f + height;
        _listener.height = height;
        _listener.distance = viewport.viewWidth * unitsPerPixel;
        _listener.scale = 1.0f / (std::max(viewport.width, kListenerMinViewWidth) * unitsPerPixel);
        return _listener;
    }

    static FVector3 toListenerSpace(float right, float ground, float height)
    {
        static const float kSinElevation = std::sin(kListenerElevation);
        static const float kCosElevation = std::cos(kListenerElevation);

        FVector3 result{};
        result.x = right;
        result.y = height * kCosElevation - ground * kSinElevation;
        result.z = ground * kCosElevation + height * kSinElevation;
        return result;
    }

    FVector3 getListenerRelativePosition(const Viewport& viewport, const World::Pos3& pos)
    {
        const auto& listener = getListener(viewport);
        const auto vpos = World::gameToScreen(pos, listener.rotation);

        const auto right = (vpos.x - listener.screenX) / std::numbers::sqrt2_v<float>;
        const auto ground = (vpos.y + pos.z - listener.ground) * std::numbers::sqrt2_v<float>;
        const auto height = (pos.z - listener.height) * kListenerHeightScale;

        auto result = toListenerSpace(right, ground, height);
        result.x *= listener.scale;
        result.y *= listener.scale;
        result.z = std::min(result.z - listener.distance, listener.distance * -0.25f) * listener.scale;
        return result;
    }

    FVector3 getListenerRelativeVelocity(const FVector3& velocity)
    {
        Math::Vector::TVector2<float> horizontal{};
        horizontal.x = velocity.x;
        horizontal.y = velocity.y;
        const auto rotated = Math::Vector::rotate(horizontal, WindowManager::getCurrentRotation());

        const auto right = (rotated.y - rotated.x) / std::numbers::sqrt2_v<float>;
        const auto ground = (rotated.y + rotated.x) / std::numbers::sqrt2_v<float>;
        return toListenerSpace(right, ground, velocity.z);
    }

    static const DistanceEffect& getDistanceEffect(ZoomLevel zoom)
    {
        if (!Config::get().audio.enable3DAudio)
        {
            return kDistanceEffects[0];
        }
        const auto level = std::clamp<int32_t>(static_cast<int8_t>(zoom), 0, static_cast<int32_t>(kDistanceEffects.size()) - 1);
        return kDistanceEffects[level];
    }

    void setDistanceEffect(AudioHandle handle, ZoomLevel zoom)
    {
        const auto& effect = getDistanceEffect(zoom);
        setDirectFilter(handle, effect.directGain, effect.directGainHF);
        setReverb(handle, kDistantReverbSlot, effect.reverbGain > 0.0f && _distantReverbGain > 0.0f ? _distantReverb : ReverbId::null);
    }

    static void tickDistantReverb()
    {
        const auto* viewport = WindowManager::getMainViewport();
        if (viewport != nullptr)
        {
            _distantReverbGain = Config::get().audio.enableReverb ? getDistanceEffect(viewport->zoom).reverbGain : 0.0f;
            setReverbGain(_distantReverb, _distantReverbGain);
        }
    }

    static void tickLocatedSounds()
    {
        const auto enable3DAudio = Config::get().audio.enable3DAudio;
        for (size_t i = 0; i < _locatedSounds.size();)
        {
            if (!isPlaying(_locatedSounds[i].handle))
            {
                _locatedSounds[i] = _locatedSounds.back();
                _locatedSounds.pop_back();
                continue;
            }

            auto& sound = _locatedSounds[i];
            i++;

            if (!enable3DAudio && !sound.attribs.position.has_value())
            {
                continue;
            }

            const auto vpos = World::gameToScreen(sound.loc, WindowManager::getCurrentRotation());
            auto [w, viewport] = findBestViewportForSound(vpos);
            if (viewport == nullptr)
            {
                w = WindowManager::getMainWindow();
                viewport = WindowManager::getMainViewport();
                if (w == nullptr || viewport == nullptr)
                {
                    continue;
                }
            }

            if (enable3DAudio)
            {
                sound.attribs.position = getListenerRelativePosition(*viewport, sound.loc);
            }
            else
            {
                const auto x = std::clamp<int32_t>(viewport->viewportToWindow(vpos).x + w->x, std::numeric_limits<coord_t>::min(), std::numeric_limits<coord_t>::max());
                sound.attribs.position.reset();
                sound.attribs.pan = calculatePan(static_cast<coord_t>(x), Ui::width());
            }

            auto attribs = sound.attribs;
            attribs.volume += calculateVolumeFromViewport(sound.id, sound.loc, *viewport);
            setDistanceEffect(sound.handle, viewport->zoom);
            setAttributes(sound.handle, attribs);
        }
    }

    int32_t percentToDb(int32_t percent)
    {
        if (percent <= 0)
        {
            return kVolumeDbMin;
        }
        if (percent >= 100)
        {
            return 0;
        }
        return static_cast<int32_t>(2000.0f * std::log10(static_cast<float>(percent) / 100.0f));
    }

    int32_t dbToPercent(int32_t db)
    {
        if (db <= kVolumeDbMin)
        {
            return 0;
        }
        if (db >= 0)
        {
            return 100;
        }
        return static_cast<int32_t>(100.0f * std::pow(10.0f, static_cast<float>(db) / 2000.0f));
    }

    void playSound(SoundId id, ChannelId channel, const World::Pos3& loc, int32_t volume, int32_t pan, int32_t frequency)
    {
        if (!_audioIsEnabled)
        {
            return;
        }

        std::optional<ZoomLevel> zoom;
        std::optional<FVector3> position;
        volume += getVolumeForSoundId(id);
        const auto baseVolume = volume;
        if (pan == kPlayAtLocation)
        {
            auto vpos = World::gameToScreen(loc, WindowManager::getCurrentRotation());
            auto [w, viewport] = findBestViewportForSound(vpos);
            if (viewport == nullptr)
            {
                return;
            }

            zoom = viewport->zoom;
            volume += calculateVolumeFromViewport(id, loc, *viewport);
            if (Config::get().audio.enable3DAudio)
            {
                position = getListenerRelativePosition(*viewport, loc);
                pan = 0;
            }
            else
            {
                pan = viewport->viewportToWindow(vpos).x + w->x;
            }
            if (volume < -10000)
            {
                return;
            }
        }
        else if (pan == kPlayAtCentre)
        {
            pan = 0;
        }

        if (pan != 0)
        {
            pan = calculatePan(pan, Ui::width());
        }

        auto buffer = getSoundBuffer(id);
        if (buffer)
        {
            AudioAttributes attribs{};
            attribs.volume = volume;
            attribs.pan = pan;
            attribs.frequency = frequency;
            attribs.loop = false;
            attribs.position = position;
            auto handle = create(*buffer, channel, attribs);
            if (zoom.has_value())
            {
                setDistanceEffect(handle, *zoom);
                attribs.volume = baseVolume;
                _locatedSounds.push_back({ handle, id, loc, attribs });
            }
            Audio::play(handle);
        }
    }

    std::optional<BufferId> getSoundBuffer(SoundId id)
    {
        if (isObjectSoundId(id))
        {
            auto sr = _objectSamples.find((uint16_t)id);
            if (sr == _objectSamples.end())
            {
                auto obj = getSoundObject(id);
                if (obj != nullptr)
                {
                    const auto* data = obj->getData();
                    assert(data != nullptr);
                    assert(data->offset == 8);
                    _objectSamples[static_cast<size_t>(id)] = loadSoundFromWaveMemory(data->pcmHeader, data->pcm(), data->length);
                    return _objectSamples[static_cast<size_t>(id)];
                }
            }
            else
            {
                return sr->second;
            }
        }
        else if (static_cast<size_t>(id) < _samples.size())
        {
            return _samples[static_cast<size_t>(id)];
        }
        return std::nullopt;
    }

    AudioHandle play(SoundId id, ChannelId channel, const AudioAttributes& attribs)
    {
        auto buffer = getSoundBuffer(id);
        if (!buffer)
        {
            return AudioHandle::null;
        }
        auto handle = create(*buffer, channel, attribs);
        Audio::play(handle);
        return handle;
    }

    void tick()
    {
        _listener.viewport = nullptr;
        beginUpdate();
        updateInstances();
        tickDistantReverb();
        tickLocatedSounds();
        tickVehicleNoise();
        tickAmbientNoise();
        endUpdate();
    }

    void resetSoundObjects()
    {
        for (auto& [_, buf] : _objectSamples)
        {
            unloadBuffer(buf);
        }
        _objectSamples.clear();
    }

    bool isAudioEnabled()
    {
        return _audioIsEnabled;
    }
}
