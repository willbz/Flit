//
// Created by William Zweifel on 8/8/26.
//

#define MINIAUDIO_IMPLEMENTATION
#include "flit/systems/audio/AudioSystem.h"

#include "flit/core/logging/Logger.h"

namespace Flit {

    struct AudioSystem::DeviceImpl {
        ma_device device{};
        bool initialized = false;
    };

    namespace {
        AudioClipRef DecodeAudioFile(const std::filesystem::path& path, uint32_t targetSampleRate) {
            const ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 0, targetSampleRate);

            ma_decoder decoder;
            if (ma_decoder_init_file(path.string().c_str(), &cfg, &decoder) != MA_SUCCESS) {
                LogError(std::format("Failed to open '{}'", path.string()));
                return nullptr;
            }

            ma_uint64 frameCount = 0;
            if (ma_decoder_get_length_in_pcm_frames(&decoder, &frameCount) != MA_SUCCESS || frameCount == 0) {
                LogError(std::format("Could not determine length of '{}'", path.string()));
                ma_decoder_uninit(&decoder);
                return nullptr;
            }

            const ma_uint32 channels = decoder.outputChannels;

            auto clip = std::make_shared<AudioClip>();
            clip->sampleRate = targetSampleRate;
            clip->channels = static_cast<uint16_t>(channels);
            clip->samples.resize(static_cast<std::size_t>(frameCount) * channels);

            ma_uint64 framesRead = 0;
            ma_decoder_read_pcm_frames(&decoder, clip->samples.data(), frameCount, &framesRead);
            ma_decoder_uninit(&decoder);

            if (framesRead == 0) {
                LogError(std::format("No frames decoded from '{}'", path.string()));
                return nullptr;
            }

            clip->samples.resize(static_cast<std::size_t>(framesRead) * channels);
            return clip;
        }
    }

    AudioSystem::AudioSystem(const AudioDeviceConfig& config)
        : config_(config), device_(std::make_unique<DeviceImpl>()) {
    }

    AudioSystem::~AudioSystem() = default;

    void AudioSystem::Init(ServiceRegistry& services) {
        mixer_.Configure(config_);
        scratch_.assign(static_cast<std::size_t>(config_.blockFrames) * config_.channels, 0.0f);

        ma_device_config deviceConfig = ma_device_config_init(ma_device_type_playback);
        deviceConfig.playback.format = ma_format_f32;
        deviceConfig.playback.channels = config_.channels;
        deviceConfig.sampleRate = config_.sampleRate;
        deviceConfig.periodSizeInFrames = config_.blockFrames;
        deviceConfig.dataCallback = reinterpret_cast<ma_device_data_proc>(&DeviceDataCallback);
        deviceConfig.pUserData = this;

        if (ma_device_init(nullptr, &deviceConfig, &device_->device) != MA_SUCCESS) {
            throw std::runtime_error("AudioSystem: ma_device_init failed");
        }
        device_->initialized = true;

        if (ma_device_start(&device_->device) != MA_SUCCESS) {
            ma_device_uninit(&device_->device);
            device_->initialized = false;
            throw std::runtime_error("AudioSystem: ma_device_start failed");
        }

        services.Register<IAudio>(this);
        LogInfo(std::format("Audio initialized: {} Hz, {} ch, {} voices",
                    config_.sampleRate, config_.channels, config_.maxVoices));
    }

    void AudioSystem::Shutdown(ServiceRegistry& services) {
        services.Unregister<IAudio>();

        if (device_ && device_->initialized) {
            ma_device_uninit(&device_->device);
            device_->initialized = false;
        }

        {
            std::lock_guard lock(clipMutex_);
            clips_.clear();
            clipsByPath_.clear();
        }

        LogInfo("Audio Shutdown");
    }

    // Device Callback ----------------------------------------------

    void AudioSystem::DeviceDataCallback(
        const ma_device* device,
        void* output,
        const void* /*input*/,
        const ma_uint32 frames
    ) {
        auto* self = static_cast<AudioSystem*>(device->pUserData);
        self->FeedDevice(static_cast<float*>(output), frames);
    }

    void AudioSystem::FeedDevice(float* out, const uint32_t frames) {
        uint32_t remaining = frames;
        float* cursor = out;
        while (remaining > 0) {
            const uint32_t block = std::min<uint32_t>(config_.blockFrames, remaining);
            mixer_.RenderBlock(cursor, block);
            remaining -= block;
            cursor += block * config_.channels;
        }
    }

    // Resources ----------------------------------------------------

    AudioClipHandle AudioSystem::RegisterClip(AudioClipRef clip) {
        if (!clip) return {};

        std::lock_guard lock(clipMutex_);
        const uint32_t id = nextClipId_++;
        clips_.emplace(id,  std::move(clip));
        return AudioClipHandle{id};
    }

    AudioClipHandle AudioSystem::LoadClip(const std::filesystem::path& path) {
        const std::string key = path.string();

        {
            std::lock_guard lock(clipMutex_);
            if (const auto it = clipsByPath_.find(key); it != clipsByPath_.end()) {
                return it->second;
            }
        }

        AudioClipRef clip = DecodeAudioFile(path, config_.sampleRate);
        if (!clip) return {};

        const AudioClipHandle handle = RegisterClip(std::move(clip));

        std::lock_guard lock(clipMutex_);
        clipsByPath_.emplace(key, handle);
        return handle;
    }

    AudioClipHandle AudioSystem::CreateClip(const AudioClipData& data) {
        if (data.samples.empty() || data.channels == 0) return {};

        auto clip = std::make_shared<AudioClip>();
        clip->sampleRate = data.sampleRate;
        clip->channels = data.channels;
        clip->samples = data.samples;
        return RegisterClip(std::move(clip));
    }

    void AudioSystem::ReleaseClip(AudioClipHandle clip) {
        if (!clip.IsValid()) return;

        std::lock_guard lock(clipMutex_);
        clips_.erase(clip.id);
        std::erase_if(clipsByPath_, [&](const auto& entry) { return entry.second.id == clip.id; });
    }

    std::optional<AudioClipInfo> AudioSystem::GetClipInfo(AudioClipHandle handle) const {
        const AudioClipRef clip = FindClip(handle);
        if (!clip) return std::nullopt;

        AudioClipInfo info{};
        info.sampleRate = clip->sampleRate;
        info.channels = clip->channels;
        info.frameCount = clip->FrameCount();
        info.durationSeconds = clip->sampleRate
            ? static_cast<float>(info.frameCount) / static_cast<float>(clip->sampleRate)
            : 0.0f;

        return info;
    }

    AudioClipRef AudioSystem::FindClip(AudioClipHandle handle) const {
        if (!handle.IsValid()) return nullptr;

        std::lock_guard lock(clipMutex_);
        const auto it = clips_.find(handle.id);
        return it != clips_.end() ? it->second : nullptr;
    }

    // Playback -----------------------------------------------------

    VoiceHandle AudioSystem::Play(const AudioPlayDesc& desc) {
        AudioClipRef clip = FindClip(desc.clip);
        if (!clip) return {};
        return mixer_.Play(std::move(clip), desc);
    }

    void AudioSystem::Stop(VoiceHandle voice, float fadeOutSeconds) {
        mixer_.Stop(voice, fadeOutSeconds);
    }

    void AudioSystem::StopAll() {
        mixer_.StopAll();
    }

    void AudioSystem::SetVoiceParams(VoiceHandle voice, const AudioVoiceParams& params) {
        mixer_.SetVoiceParams(voice, params);
    }

    bool AudioSystem::IsVoiceActive(VoiceHandle voice) const {
        return mixer_.IsVoiceActive(voice);
    }

    void AudioSystem::SetBusGain(AudioBus bus, float gain) {
        mixer_.SetBusGain(bus, gain);
    }

    float AudioSystem::GetBusGain(AudioBus bus) const {
        return mixer_.GetBusGain(bus);
    }

    std::unique_ptr<System> CreateAudioSystem(const AudioDeviceConfig& config) {
        return std::make_unique<AudioSystem>(config);
    }
}
