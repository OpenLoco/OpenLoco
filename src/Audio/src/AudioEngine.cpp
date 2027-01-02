#define AL_ALEXT_PROTOTYPES
#include <AL/al.h>
#include <AL/alc.h>
#include <AL/alext.h>
#include <AL/efx.h>
#include <AudioChannel.h>
#include <AudioEffect.h>
#include <AudioFormat.h>
#include <AudioHandle.h>
#include <OpenLoco/Audio/AudioEngine.h>
#include <OpenLoco/Diagnostics/Logging.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace OpenLoco::Audio
{
    using namespace Diagnostics;

    using Clock = std::chrono::steady_clock;

    enum class PlaybackState : uint8_t
    {
        initial,
        playing,
        paused,
        stopped,
    };

    static constexpr uint32_t kMaxReverbSlots = 2;

    struct Reverb
    {
        ALuint effect{};
        ALuint effectSlot{};
        float gain = 1.0f;
    };

    struct ReverbSlot
    {
        ReverbId reverb = ReverbId::null;
        float gain = 1.0f;
    };

    struct DirectFilter
    {
        float gain = 1.0f;
        float gainHF = 1.0f;
    };

    struct AppliedState
    {
        std::optional<int32_t> volume;
        std::optional<int32_t> frequency;
        std::optional<FVector3> position;
        std::optional<FVector3> velocity;
        std::optional<bool> positional;
        std::optional<bool> loop;
    };

    struct AudioInstance
    {
        uint32_t sourceId{};
        BufferId buffer = BufferId::null;
        uint32_t frameCount{};
        uint32_t sampleRate{};
        double position{};
        Clock::time_point lastUpdate{};
        AudioAttributes attribs{};
        int32_t distanceVolume{};
        std::array<ReverbSlot, kMaxReverbSlots> reverbSlots{};
        DirectFilter directFilter{};
        AppliedState applied{};
        uint16_t generation{};
        ChannelId channel{};
        PlaybackState state = PlaybackState::initial;
        bool active = false;
    };

    static constexpr uint32_t kHandleIndexBits = 16;
    static constexpr uint32_t kHandleIndexMask = (1U << kHandleIndexBits) - 1;
    static constexpr int32_t kInaudibleVolume = -80'00;
    static constexpr int32_t kInaudiblePositionalVolume = -60'00;
    static constexpr float kDistanceRolloff = 1.5f;
    static constexpr float kDopplerFactor = 0.3f;

    static ALCdevice* _alcDevice = nullptr;
    static ALCcontext* _alcContext = nullptr;
    static std::vector<uint32_t> _alSources;
    static std::vector<uint32_t> _freeSources;
    static std::vector<uint32_t> _alBuffers;
    static std::size_t _maxSources = 0;

    static bool _isInitialised = false;
    static bool _isPaused = false;

    static std::vector<AudioInstance> _instances;
    static std::vector<uint32_t> _freeInstances;
    static uint16_t _nextGeneration = 0;
    static std::array<int32_t, static_cast<size_t>(ChannelId::count)> _channelVolumes{};

    static std::vector<Reverb> _reverbs;
    static ALuint _lowpassFilter = 0;
    static uint32_t _numReverbSlots = 0;
    static bool _reverbAvailable = false;

    // Conversion helpers

    static float volumeToGain(int32_t volume)
    {
        // volume is in 100th dB: 10 ^ ((volume / 100) / 20)
        return std::pow(10.0f, static_cast<float>(volume) / 2000.0f);
    }

    static float freqToPitch(int32_t freq)
    {
        return std::abs(freq) < 100 ? 1.0f : freq / 22000.0f;
    }

    static float panToPosition(int32_t pan)
    {
        constexpr auto kRange = 4096.0f;
        return pan / kRange;
    }

    static AudioHandle makeHandle(uint32_t index, uint16_t generation)
    {
        return static_cast<AudioHandle>((static_cast<uint32_t>(generation) << kHandleIndexBits) | index);
    }

    static AudioInstance* getInstance(AudioHandle handle)
    {
        if (handle == AudioHandle::null)
        {
            return nullptr;
        }

        const auto raw = static_cast<uint32_t>(handle);
        const auto idx = raw & kHandleIndexMask;
        const auto generation = static_cast<uint16_t>(raw >> kHandleIndexBits);
        if (idx >= _instances.size())
        {
            return nullptr;
        }

        auto& inst = _instances[idx];
        if (!inst.active || inst.generation != generation)
        {
            return nullptr;
        }
        return &inst;
    }

    static int32_t computeEffectiveVolume(const AudioInstance& inst)
    {
        auto masterVol = _channelVolumes[static_cast<size_t>(ChannelId::master)];
        auto channelVol = _channelVolumes[static_cast<size_t>(inst.channel)];
        return inst.attribs.volume + masterVol + channelVol;
    }

    static int32_t computeDistanceVolume(const AudioAttributes& attribs)
    {
        if (!attribs.position.has_value())
        {
            return 0;
        }
        const auto& pos = *attribs.position;
        const auto distance = std::max(std::sqrt(pos.x * pos.x + pos.y * pos.y + pos.z * pos.z), 1.0f);
        return static_cast<int32_t>(-2000.0f * kDistanceRolloff * std::log10(distance));
    }

    static bool isAudible(const AudioInstance& inst)
    {
        const auto threshold = inst.attribs.position.has_value() ? kInaudiblePositionalVolume : kInaudibleVolume;
        return computeEffectiveVolume(inst) + inst.distanceVolume > threshold;
    }

    static void applyVolume(AudioInstance& inst)
    {
        const auto volume = computeEffectiveVolume(inst);
        if (inst.sourceId == 0 || inst.applied.volume == volume)
        {
            return;
        }
        inst.applied.volume = volume;
        alSourcef(inst.sourceId, AL_GAIN, volumeToGain(volume));
    }

    static void applyPitch(AudioInstance& inst)
    {
        if (inst.sourceId == 0 || inst.applied.frequency == inst.attribs.frequency)
        {
            return;
        }
        inst.applied.frequency = inst.attribs.frequency;
        alSourcef(inst.sourceId, AL_PITCH, freqToPitch(inst.attribs.frequency));
    }

    static void applyPosition(AudioInstance& inst)
    {
        if (inst.sourceId == 0)
        {
            return;
        }

        const bool positional = inst.attribs.position.has_value();
        if (inst.applied.positional != positional)
        {
            inst.applied.positional = positional;
            const auto rolloff = positional ? kDistanceRolloff : 0.0f;
            alSourcef(inst.sourceId, AL_ROLLOFF_FACTOR, rolloff);
            if (_reverbAvailable)
            {
                alSourcef(inst.sourceId, AL_ROOM_ROLLOFF_FACTOR, rolloff);
            }
        }

        FVector3 pos{};
        if (positional)
        {
            pos = *inst.attribs.position;
        }
        else
        {
            const auto p = std::clamp(panToPosition(inst.attribs.pan), -1.0f, 1.0f);
            pos.x = p;
            pos.z = -std::sqrt(1.0f - p * p);
        }
        if (inst.applied.position == pos)
        {
            return;
        }
        inst.applied.position = pos;
        alSource3f(inst.sourceId, AL_POSITION, pos.x, pos.y, pos.z);
    }

    static void applyVelocity(AudioInstance& inst)
    {
        const auto& velocity = inst.attribs.velocity;
        if (inst.sourceId == 0 || inst.applied.velocity == velocity)
        {
            return;
        }
        inst.applied.velocity = velocity;
        alSource3f(inst.sourceId, AL_VELOCITY, velocity.x, velocity.y, velocity.z);
    }

    static void applyLoop(AudioInstance& inst)
    {
        if (inst.sourceId == 0 || inst.applied.loop == inst.attribs.loop)
        {
            return;
        }
        inst.applied.loop = inst.attribs.loop;
        alSourcei(inst.sourceId, AL_LOOPING, inst.attribs.loop ? AL_TRUE : AL_FALSE);
    }

    static ALint getLowpassFilter(float gain, float gainHF)
    {
        if (gain >= 1.0f && gainHF >= 1.0f)
        {
            return AL_FILTER_NULL;
        }
        alFilterf(_lowpassFilter, AL_LOWPASS_GAIN, gain);
        alFilterf(_lowpassFilter, AL_LOWPASS_GAINHF, gainHF);
        return static_cast<ALint>(_lowpassFilter);
    }

    static void applyDirectFilter(const AudioInstance& inst)
    {
        if (!_reverbAvailable || inst.sourceId == 0)
        {
            return;
        }
        alSourcei(inst.sourceId, AL_DIRECT_FILTER, getLowpassFilter(inst.directFilter.gain, inst.directFilter.gainHF));
    }

    static void applyReverb(const AudioInstance& inst, uint32_t slot)
    {
        if (inst.sourceId == 0 || slot >= _numReverbSlots)
        {
            return;
        }

        const auto& reverbSlot = inst.reverbSlots[slot];
        const auto index = static_cast<size_t>(reverbSlot.reverb);
        const auto effectSlot = index < _reverbs.size() ? _reverbs[index].effectSlot : AL_EFFECTSLOT_NULL;
        const auto filter = getLowpassFilter(reverbSlot.gain, 1.0f);
        alSource3i(inst.sourceId, AL_AUXILIARY_SEND_FILTER, static_cast<ALint>(effectSlot), static_cast<ALint>(slot), filter);
    }

    static uint32_t acquireSource()
    {
        if (!_freeSources.empty())
        {
            const auto sourceId = _freeSources.back();
            _freeSources.pop_back();
            return sourceId;
        }

        if (_alSources.size() >= _maxSources)
        {
            return 0;
        }

        uint32_t sourceId = 0;
        alGenSources(1, &sourceId);
        if (sourceId != 0)
        {
            _alSources.push_back(sourceId);
            alSourcei(sourceId, AL_SOURCE_RELATIVE, AL_TRUE);
        }
        return sourceId;
    }

    static void releaseSource(AudioInstance& inst)
    {
        if (inst.sourceId == 0)
        {
            return;
        }
        alSourceStop(inst.sourceId);
        alSourcei(inst.sourceId, AL_BUFFER, 0);
        for (uint32_t slot = 0; slot < _numReverbSlots; ++slot)
        {
            if (inst.reverbSlots[slot].reverb != ReverbId::null)
            {
                alSource3i(inst.sourceId, AL_AUXILIARY_SEND_FILTER, AL_EFFECTSLOT_NULL, static_cast<ALint>(slot), AL_FILTER_NULL);
            }
        }
        if (_reverbAvailable)
        {
            alSourcei(inst.sourceId, AL_DIRECT_FILTER, AL_FILTER_NULL);
        }
        _freeSources.push_back(inst.sourceId);
        inst.sourceId = 0;
    }

    static void releaseInstance(AudioInstance& inst)
    {
        releaseSource(inst);
        inst.active = false;
        _freeInstances.push_back(static_cast<uint32_t>(&inst - _instances.data()));
    }

    static void advancePosition(AudioInstance& inst)
    {
        if (inst.sourceId != 0 || inst.state != PlaybackState::playing)
        {
            return;
        }

        const auto now = Clock::now();
        const std::chrono::duration<double> elapsed = now - inst.lastUpdate;
        inst.lastUpdate = now;
        inst.position += elapsed.count() * inst.sampleRate * freqToPitch(inst.attribs.frequency);

        if (inst.position < inst.frameCount)
        {
            return;
        }
        if (inst.attribs.loop && inst.frameCount > 0)
        {
            inst.position = std::fmod(inst.position, static_cast<double>(inst.frameCount));
        }
        else
        {
            inst.state = PlaybackState::stopped;
        }
    }

    static void attachSource(AudioInstance& inst)
    {
        advancePosition(inst);
        if (inst.sourceId != 0 || inst.state != PlaybackState::playing)
        {
            return;
        }

        inst.sourceId = acquireSource();
        if (inst.sourceId == 0)
        {
            return;
        }

        inst.applied = {};
        alSourcei(inst.sourceId, AL_BUFFER, static_cast<ALint>(inst.buffer));
        applyVolume(inst);
        applyPitch(inst);
        applyPosition(inst);
        applyVelocity(inst);
        applyLoop(inst);
        applyDirectFilter(inst);
        for (uint32_t slot = 0; slot < _numReverbSlots; ++slot)
        {
            if (inst.reverbSlots[slot].reverb != ReverbId::null)
            {
                applyReverb(inst, slot);
            }
        }
        alSourcei(inst.sourceId, AL_SAMPLE_OFFSET, static_cast<ALint>(inst.position));
        alSourcePlay(inst.sourceId);
    }

    static void detachSource(AudioInstance& inst)
    {
        if (inst.sourceId == 0)
        {
            return;
        }

        ALint sourceState = 0;
        alGetSourcei(inst.sourceId, AL_SOURCE_STATE, &sourceState);
        if (sourceState == AL_STOPPED)
        {
            inst.state = PlaybackState::stopped;
        }
        else
        {
            ALint offset = 0;
            alGetSourcei(inst.sourceId, AL_SAMPLE_OFFSET, &offset);
            inst.position = offset;
            inst.lastUpdate = Clock::now();
        }
        releaseSource(inst);
    }

    static void updateSource(AudioInstance& inst)
    {
        if (!isAudible(inst))
        {
            detachSource(inst);
        }
        else if (inst.sourceId == 0)
        {
            attachSource(inst);
        }
        else
        {
            applyVolume(inst);
        }
    }

    static void startInstance(AudioInstance& inst)
    {
        inst.state = PlaybackState::playing;
        inst.lastUpdate = Clock::now();
        if (inst.sourceId != 0)
        {
            alSourcePlay(inst.sourceId);
        }
        else if (isAudible(inst))
        {
            attachSource(inst);
        }
    }

    static void pauseInstance(AudioInstance& inst)
    {
        advancePosition(inst);
        if (inst.state != PlaybackState::playing)
        {
            return;
        }
        inst.state = PlaybackState::paused;
        if (inst.sourceId != 0)
        {
            alSourcePause(inst.sourceId);
        }
    }

    bool openDevice(const std::string& name)
    {
        closeDevice();

        _alcDevice = name.empty() ? alcOpenDevice(nullptr) : alcOpenDevice(name.c_str());
        if (_alcDevice == nullptr)
        {
            Logging::error("Failed to open OpenAL device '{}'", name.empty() ? "default" : name);
            return false;
        }

        // clang-format off
        constexpr ALCint attrs[] = {
            ALC_HRTF_SOFT, ALC_FALSE,
            ALC_MONO_SOURCES, 1024,
            ALC_STEREO_SOURCES, 32,
            ALC_MAX_AUXILIARY_SENDS, static_cast<ALCint>(kMaxReverbSlots),
            0
        };
        // clang-format on

        _alcContext = alcCreateContext(_alcDevice, attrs);
        if (_alcContext == nullptr)
        {
            Logging::error("Failed to create OpenAL context");
            alcCloseDevice(_alcDevice);
            _alcDevice = nullptr;
            return false;
        }

        if (!alcMakeContextCurrent(_alcContext))
        {
            Logging::error("Failed to make OpenAL context current");
            alcDestroyContext(_alcContext);
            alcCloseDevice(_alcDevice);
            _alcContext = nullptr;
            _alcDevice = nullptr;
            return false;
        }

        alDistanceModel(AL_EXPONENT_DISTANCE_CLAMPED);
        alDopplerFactor(kDopplerFactor);

        Logging::info("OpenAL {}, Vendor: {}, Renderer: {}, initialized.", alGetString(AL_VERSION), alGetString(AL_VENDOR), alGetString(AL_RENDERER));

        // Need to disable this for debug builds, there is a bug in OpenAL that triggers an iterator check, but no release has been made yet.
        // https://github.com/kcat/openal-soft/issues/1238
        // It is functional for release builds so we just skip it for debug. Once a fixed version of OpenAL is released we can remove this workaround.
#ifdef NDEBUG
        _reverbAvailable = alcIsExtensionPresent(_alcDevice, "ALC_EXT_EFX") == ALC_TRUE;
#else
        _reverbAvailable = false;
#endif
        if (_reverbAvailable)
        {
            ALCint numSlots = 0;
            alcGetIntegerv(_alcDevice, ALC_MAX_AUXILIARY_SENDS, 1, &numSlots);
            _numReverbSlots = std::min(static_cast<uint32_t>(std::max(numSlots, 0)), kMaxReverbSlots);

            alGenFilters(1, &_lowpassFilter);
            alFilteri(_lowpassFilter, AL_FILTER_TYPE, AL_FILTER_LOWPASS);

            Logging::info("OpenAL EFX reverb initialized, {} reverb slots per source.", _numReverbSlots);
        }

        ALCint numMono = 0;
        ALCint numStereo = 0;
        alcGetIntegerv(_alcDevice, ALC_MONO_SOURCES, 1, &numMono);
        alcGetIntegerv(_alcDevice, ALC_STEREO_SOURCES, 1, &numStereo);
        _maxSources = static_cast<std::size_t>(numMono + numStereo);

        Logging::info("OpenAL supports {} mono sources and {} stereo sources, total {} sources.", numMono, numStereo, _maxSources);

        return true;
    }

    void closeDevice()
    {
        for (auto& reverb : _reverbs)
        {
            alDeleteAuxiliaryEffectSlots(1, &reverb.effectSlot);
            alDeleteEffects(1, &reverb.effect);
        }
        _reverbs.clear();
        if (_lowpassFilter != 0)
        {
            alDeleteFilters(1, &_lowpassFilter);
            _lowpassFilter = 0;
        }
        _numReverbSlots = 0;
        _reverbAvailable = false;
        if (_alcContext != nullptr)
        {
            alcMakeContextCurrent(nullptr);
            alcDestroyContext(_alcContext);
            _alcContext = nullptr;
        }
        if (_alcDevice != nullptr)
        {
            alcCloseDevice(_alcDevice);
            _alcDevice = nullptr;
        }
    }

    std::vector<std::string> getAvailableDevices()
    {
        std::vector<std::string> result;
        const ALCchar* devices = alcGetString(nullptr, ALC_ALL_DEVICES_SPECIFIER);
        const char* ptr = devices;
        do
        {
            result.emplace_back(ptr);
            ptr += result.back().size() + 1;
        } while (*ptr != '\0');
        return result;
    }

    void initialize()
    {
        _channelVolumes.fill(0);
        _instances.clear();
        _freeInstances.clear();
        _isPaused = false;
        _isInitialised = true;
    }

    void shutdown()
    {
        for (auto& sourceId : _alSources)
        {
            alSourceStop(sourceId);
            alSourcei(sourceId, AL_BUFFER, 0);
        }
        _instances.clear();
        _freeInstances.clear();

        alDeleteSources(static_cast<ALsizei>(_alSources.size()), _alSources.data());
        _alSources.clear();
        _freeSources.clear();
        alDeleteBuffers(static_cast<ALsizei>(_alBuffers.size()), _alBuffers.data());
        _alBuffers.clear();
        closeDevice();
        _isInitialised = false;
    }

    // Buffer management

    BufferId loadBuffer(std::span<const uint8_t> pcmData, const AudioFormat& format)
    {
        uint32_t id = 0;
        alGenBuffers(1, &id);
        _alBuffers.push_back(id);

        ALenum alFormat;
        if (format.channels > 1)
        {
            alFormat = (format.bitsPerSample == 8) ? AL_FORMAT_STEREO8 : AL_FORMAT_STEREO16;
        }
        else
        {
            alFormat = (format.bitsPerSample == 8) ? AL_FORMAT_MONO8 : AL_FORMAT_MONO16;
        }
        alBufferData(id, alFormat, pcmData.data(), static_cast<ALsizei>(pcmData.size()), format.sampleRate);
        return static_cast<BufferId>(id);
    }

    void unloadBuffer(BufferId buffer)
    {
        for (auto& inst : _instances)
        {
            if (inst.active && inst.buffer == buffer)
            {
                releaseInstance(inst);
            }
        }

        auto id = static_cast<uint32_t>(buffer);
        alDeleteBuffers(1, &id);
        _alBuffers.erase(std::remove(_alBuffers.begin(), _alBuffers.end(), id), _alBuffers.end());
    }

    // Handle management

    void updateInstances()
    {
        for (auto& inst : _instances)
        {
            if (!inst.active)
            {
                continue;
            }

            if (inst.sourceId == 0)
            {
                if (isAudible(inst))
                {
                    attachSource(inst);
                }
                else if (!inst.attribs.loop)
                {
                    advancePosition(inst);
                }

                if (inst.state == PlaybackState::initial || inst.state == PlaybackState::stopped)
                {
                    releaseInstance(inst);
                }
                continue;
            }

            ALint sourceState = 0;
            alGetSourcei(inst.sourceId, AL_SOURCE_STATE, &sourceState);
            if (sourceState == AL_STOPPED || sourceState == AL_INITIAL)
            {
                releaseInstance(inst);
            }
        }
    }

    void beginUpdate()
    {
        if (_alcContext != nullptr)
        {
            alcSuspendContext(_alcContext);
        }
    }

    void endUpdate()
    {
        if (_alcContext != nullptr)
        {
            alcProcessContext(_alcContext);
        }
    }

    AudioHandle create(BufferId buffer, ChannelId channel, const AudioAttributes& attribs)
    {
        uint32_t idx = 0;
        if (!_freeInstances.empty())
        {
            idx = _freeInstances.back();
            _freeInstances.pop_back();
        }
        else
        {
            if (_instances.size() >= kHandleIndexMask)
            {
                Logging::verbose("Maximum number of audio instances reached, cannot create new audio instance.");
                return AudioHandle::null;
            }
            idx = static_cast<uint32_t>(_instances.size());
            _instances.emplace_back();
        }

        const auto bufferId = static_cast<uint32_t>(buffer);
        ALint size = 0;
        ALint bits = 0;
        ALint channels = 0;
        ALint sampleRate = 0;
        alGetBufferi(bufferId, AL_SIZE, &size);
        alGetBufferi(bufferId, AL_BITS, &bits);
        alGetBufferi(bufferId, AL_CHANNELS, &channels);
        alGetBufferi(bufferId, AL_FREQUENCY, &sampleRate);
        const auto frameSize = channels * bits / 8;

        AudioInstance inst{};
        inst.buffer = buffer;
        inst.frameCount = frameSize > 0 ? static_cast<uint32_t>(size / frameSize) : 0;
        inst.sampleRate = static_cast<uint32_t>(sampleRate);
        inst.attribs = attribs;
        inst.distanceVolume = computeDistanceVolume(attribs);
        inst.generation = _nextGeneration++;
        inst.channel = channel;
        inst.active = true;
        _instances[idx] = inst;

        return makeHandle(idx, inst.generation);
    }

    void destroy(AudioHandle handle)
    {
        auto* inst = getInstance(handle);
        if (inst != nullptr)
        {
            releaseInstance(*inst);
        }
    }

    // Playback control

    void play(AudioHandle handle)
    {
        auto* inst = getInstance(handle);
        if (inst == nullptr)
        {
            return;
        }
        if (inst->state == PlaybackState::playing || inst->state == PlaybackState::stopped)
        {
            inst->position = 0.0;
        }
        startInstance(*inst);
    }

    void stop(AudioHandle handle)
    {
        auto* inst = getInstance(handle);
        if (inst == nullptr)
        {
            return;
        }
        inst->state = PlaybackState::stopped;
        if (inst->sourceId != 0)
        {
            alSourceStop(inst->sourceId);
        }
    }

    void pause(AudioHandle handle)
    {
        auto* inst = getInstance(handle);
        if (inst != nullptr)
        {
            pauseInstance(*inst);
        }
    }

    void unpause(AudioHandle handle)
    {
        auto* inst = getInstance(handle);
        if (inst != nullptr && inst->state == PlaybackState::paused)
        {
            startInstance(*inst);
        }
    }

    bool isPlaying(AudioHandle handle)
    {
        auto* inst = getInstance(handle);
        if (inst == nullptr)
        {
            return false;
        }
        if (inst->sourceId == 0)
        {
            advancePosition(*inst);
            return inst->state == PlaybackState::playing;
        }
        ALint sourceState = 0;
        alGetSourcei(inst->sourceId, AL_SOURCE_STATE, &sourceState);
        return sourceState == AL_PLAYING;
    }

    bool isPaused(AudioHandle handle)
    {
        auto* inst = getInstance(handle);
        if (inst == nullptr)
        {
            return false;
        }
        if (inst->sourceId == 0)
        {
            return inst->state == PlaybackState::paused;
        }
        ALint sourceState = 0;
        alGetSourcei(inst->sourceId, AL_SOURCE_STATE, &sourceState);
        return sourceState == AL_PAUSED;
    }

    // Attribute control

    void setVolume(AudioHandle handle, int32_t volume)
    {
        auto* inst = getInstance(handle);
        if (inst == nullptr)
        {
            return;
        }
        inst->attribs.volume = volume;
        updateSource(*inst);
    }

    void setPan(AudioHandle handle, int32_t pan)
    {
        auto* inst = getInstance(handle);
        if (inst == nullptr)
        {
            return;
        }
        inst->attribs.pan = pan;
        inst->attribs.position.reset();
        inst->distanceVolume = 0;
        updateSource(*inst);
        applyPosition(*inst);
    }

    void setPitch(AudioHandle handle, int32_t frequency)
    {
        auto* inst = getInstance(handle);
        if (inst == nullptr)
        {
            return;
        }
        if (inst->attribs.frequency != frequency)
        {
            advancePosition(*inst);
        }
        inst->attribs.frequency = frequency;
        applyPitch(*inst);
    }

    void setPlaybackOffset(AudioHandle handle, float fraction)
    {
        auto* inst = getInstance(handle);
        if (inst == nullptr)
        {
            return;
        }
        inst->position = static_cast<double>(inst->frameCount) * fraction;
        inst->lastUpdate = Clock::now();
        if (inst->sourceId != 0)
        {
            alSourcei(inst->sourceId, AL_SAMPLE_OFFSET, static_cast<ALint>(inst->position));
        }
    }

    void setAttributes(AudioHandle handle, const AudioAttributes& attribs)
    {
        auto* inst = getInstance(handle);
        if (inst == nullptr)
        {
            return;
        }
        if (inst->attribs.frequency != attribs.frequency || inst->attribs.loop != attribs.loop)
        {
            advancePosition(*inst);
        }
        inst->attribs = attribs;
        inst->distanceVolume = computeDistanceVolume(attribs);
        updateSource(*inst);
        applyPosition(*inst);
        applyVelocity(*inst);
        applyPitch(*inst);
        applyLoop(*inst);
    }

    // Channel volume control

    void setChannelVolume(ChannelId channel, int32_t volume)
    {
        _channelVolumes[static_cast<size_t>(channel)] = volume;

        for (auto& inst : _instances)
        {
            if (inst.active && (channel == ChannelId::master || inst.channel == channel))
            {
                updateSource(inst);
            }
        }
    }

    int32_t getChannelVolume(ChannelId channel)
    {
        return _channelVolumes[static_cast<size_t>(channel)];
    }

    void stopChannel(ChannelId channel)
    {
        for (auto& inst : _instances)
        {
            if (inst.active && inst.channel == channel)
            {
                releaseInstance(inst);
            }
        }
    }

    // Effects

    ReverbId createReverb(const ReverbParams& params)
    {
        if (!_reverbAvailable)
        {
            return ReverbId::null;
        }

        Reverb reverb{};
        alGenEffects(1, &reverb.effect);
        alGenAuxiliaryEffectSlots(1, &reverb.effectSlot);
        if (reverb.effect == 0 || reverb.effectSlot == 0)
        {
            Logging::error("Failed to create OpenAL reverb");
            alDeleteAuxiliaryEffectSlots(1, &reverb.effectSlot);
            alDeleteEffects(1, &reverb.effect);
            return ReverbId::null;
        }

        alEffecti(reverb.effect, AL_EFFECT_TYPE, AL_EFFECT_REVERB);
        alEffectf(reverb.effect, AL_REVERB_DENSITY, params.density);
        alEffectf(reverb.effect, AL_REVERB_DIFFUSION, params.diffusion);
        alEffectf(reverb.effect, AL_REVERB_GAIN, params.gain);
        alEffectf(reverb.effect, AL_REVERB_GAINHF, params.gainHF);
        alEffectf(reverb.effect, AL_REVERB_DECAY_TIME, params.decayTime);
        alEffectf(reverb.effect, AL_REVERB_DECAY_HFRATIO, params.decayHFRatio);
        alEffectf(reverb.effect, AL_REVERB_REFLECTIONS_GAIN, params.reflectionsGain);
        alEffectf(reverb.effect, AL_REVERB_REFLECTIONS_DELAY, params.reflectionsDelay);
        alEffectf(reverb.effect, AL_REVERB_LATE_REVERB_GAIN, params.lateReverbGain);
        alEffectf(reverb.effect, AL_REVERB_LATE_REVERB_DELAY, params.lateReverbDelay);
        alAuxiliaryEffectSloti(reverb.effectSlot, AL_EFFECTSLOT_EFFECT, static_cast<ALint>(reverb.effect));

        _reverbs.push_back(reverb);
        return static_cast<ReverbId>(_reverbs.size() - 1);
    }

    void setReverbGain(ReverbId reverb, float gain)
    {
        const auto index = static_cast<size_t>(reverb);
        if (index >= _reverbs.size() || _reverbs[index].gain == gain)
        {
            return;
        }
        _reverbs[index].gain = gain;
        alAuxiliaryEffectSlotf(_reverbs[index].effectSlot, AL_EFFECTSLOT_GAIN, gain);
    }

    void setReverb(AudioHandle handle, uint32_t slot, ReverbId reverb, float gain)
    {
        auto* inst = getInstance(handle);
        if (inst == nullptr || slot >= kMaxReverbSlots)
        {
            return;
        }

        auto& reverbSlot = inst->reverbSlots[slot];
        if (reverbSlot.reverb == reverb && reverbSlot.gain == gain)
        {
            return;
        }
        reverbSlot.reverb = reverb;
        reverbSlot.gain = gain;
        applyReverb(*inst, slot);
    }

    void setDirectFilter(AudioHandle handle, float gain, float gainHF)
    {
        auto* inst = getInstance(handle);
        if (inst == nullptr || (inst->directFilter.gain == gain && inst->directFilter.gainHF == gainHF))
        {
            return;
        }
        inst->directFilter.gain = gain;
        inst->directFilter.gainHF = gainHF;
        applyDirectFilter(*inst);
    }

    // Global control

    void stopAll()
    {
        for (auto& inst : _instances)
        {
            if (inst.active)
            {
                releaseInstance(inst);
            }
        }
    }

    void pauseAll()
    {
        _isPaused = true;
        for (auto& inst : _instances)
        {
            if (inst.active)
            {
                pauseInstance(inst);
            }
        }
    }

    void unpauseAll()
    {
        _isPaused = false;
        for (auto& inst : _instances)
        {
            if (inst.active && inst.state == PlaybackState::paused)
            {
                startInstance(inst);
            }
        }
    }

    bool isEnabled()
    {
        return _isInitialised && !_isPaused;
    }
}
