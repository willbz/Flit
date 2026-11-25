//
// Created by William Zweifel on 8/8/26.
//

#pragma once

#include <filesystem>
#include <optional>

#include "AudioTypes.h"

namespace Flit {

    class IAudio {
    public:
        virtual ~IAudio() = default;

        // Resources ----------------------------------------------------
        virtual AudioClipHandle LoadClip(const std::filesystem::path& path) = 0;
        virtual AudioClipHandle CreateClip(const AudioClipData& data) = 0;
        virtual void ReleaseClip(AudioClipHandle clip) = 0;
        [[nodiscard]] virtual std::optional<AudioClipInfo> GetClipInfo(AudioClipHandle clip) const = 0;

        // Playback -----------------------------------------------------
        virtual VoiceHandle Play(const AudioPlayDesc& desc) = 0;
        virtual void Stop(VoiceHandle voice, float fadeOutSeconds = 0.0f) = 0;
        virtual void StopAll() = 0;

        virtual void SetVoiceParams(VoiceHandle voice, const AudioVoiceParams& params) = 0;
        [[nodiscard]] virtual bool IsVoiceActive(VoiceHandle voice) const = 0;

        // Mixing -------------------------------------------------------
        virtual void SetBusGain(AudioBus bus, float gain) = 0;
        [[nodiscard]] virtual float GetBusGain(AudioBus bus) const = 0;
    };

}
