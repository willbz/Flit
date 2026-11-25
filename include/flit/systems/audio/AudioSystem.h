//
// Created by William Zweifel on 8/8/26.
//
#pragma once

#include <miniaudio.h>

#include "flit/systems/audio/AudioMixer.h"
#include "flit/core/audio/IAudio.h"
#include "flit/core/services/ServiceRegistry.h"
#include "flit/core/system/System.h"

namespace Flit {

    class AudioSystem : public System, public IAudio {
    public:
        explicit AudioSystem(const AudioDeviceConfig& config = {});
        ~AudioSystem() override;

        [[nodiscard]] std::string_view Name() const override { return "AudioSystem"; }

        void Init(ServiceRegistry& services) override;
        void Shutdown(ServiceRegistry &services) override;

        // IAudio --------------------------------------------------
        AudioClipHandle LoadClip(const std::filesystem::path& path) override;
        AudioClipHandle CreateClip(const AudioClipData& data) override;
        void ReleaseClip(AudioClipHandle clip) override;
        [[nodiscard]] std::optional<AudioClipInfo> GetClipInfo(AudioClipHandle handle) const override;

        VoiceHandle Play(const AudioPlayDesc &desc) override;
        void Stop(VoiceHandle voice, float fadeOutSeconds) override;
        void StopAll() override;
        void SetVoiceParams(VoiceHandle voice, const AudioVoiceParams &params) override;
        [[nodiscard]] bool IsVoiceActive(VoiceHandle voice) const override;

        void SetBusGain(AudioBus bus, float gain) override;
        [[nodiscard]] float GetBusGain(AudioBus bus) const override;

    private:
        struct DeviceImpl;

        static void DeviceDataCallback(
            const ma_device* device,
            void* output,
            const void* /*input*/,
            ma_uint32 frames
        );

        void FeedDevice(float* out, uint32_t frames);

        [[nodiscard]] AudioClipRef FindClip(AudioClipHandle handle) const;
        AudioClipHandle RegisterClip(AudioClipRef clip);

        AudioDeviceConfig config_{};
        AudioMixer mixer_;
        std::unique_ptr<DeviceImpl> device_;

        std::vector<float> scratch_;

        mutable std::mutex clipMutex_;
        std::unordered_map<uint32_t, AudioClipRef> clips_;
        std::unordered_map<std::string, AudioClipHandle> clipsByPath_;
        uint32_t nextClipId_ = 1;
    };

    std::unique_ptr<System> CreateAudioSystem(const AudioDeviceConfig& config = {});
}
