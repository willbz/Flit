//
// Created by William Zweifel on 8/8/26.
//
#pragma once

#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

#include "flit/core/audio/AudioTypes.h"

namespace Flit {

    struct AudioClip {
        uint32_t sampleRate = 48000;
        uint16_t channels = 1;
        std::vector<float> samples;

        [[nodiscard]] std::size_t FrameCount() const {
            return channels ? samples.size() / channels : 0;
        }
    };

    using AudioClipRef = std::shared_ptr<const AudioClip>;

    class AudioMixer {
    public:
        void Configure(const AudioDeviceConfig& config);

        // Game Thread --------------------------------------------------
        VoiceHandle Play(AudioClipRef clip, const AudioPlayDesc& desc);
        void Stop(VoiceHandle voice, float fadeOutSeconds);
        void StopAll();
        void SetVoiceParams(VoiceHandle voice, const AudioVoiceParams& params);
        void SetBusGain(AudioBus bus, float gain);
        [[nodiscard]] float GetBusGain(AudioBus bus) const;
        [[nodiscard]] bool IsVoiceActive(VoiceHandle voice) const;

        // Audio Thread -------------------------------------------------
        void RenderBlock(float* out, uint32_t frameCount);

    private:
        static constexpr uint32_t kInvalidSlot = 0xFFFFFFFFu;

        enum class CommandType : uint8_t { Play, Stop, SetParams, StopAll };

        struct Command {
            CommandType type = CommandType::Play;
            uint32_t slot = kInvalidSlot;
            uint32_t generation = 0;
            AudioClipRef clip;
            AudioPlayDesc desc{};
            AudioVoiceParams params{};
            float fadeSeconds = 0.0f;
        };

        struct Voice {
            AudioClipRef clip;
            AudioVoiceParams target{};
            AudioBus bus = AudioBus::Sfx;
            double position = 0.0; // in frames
            float gain = 0.0f;
            float panL = 0.707f;
            float panR = 0.707f;
            float lpCoeff = 1.0f;
            float lpState[2] = {0.0f, 0.0f};
            float fade = 1.0f;
            float fadeStep = 0.0f;
            bool loop = false;
            bool playing = false;
        };

        struct Slot {
            std::atomic<bool> active{false};
            std::atomic<uint32_t> generation{0};
        };

        void DrainCommands();
        void MixVoice(Voice& voice, uint32_t slot, float* out, uint32_t frames);
        void EndVoice(Voice& voice, uint32_t slot);
        uint32_t AcquireSlot();

        AudioDeviceConfig config_{};

        std::vector<Slot> slots_;
        std::vector<Voice> voices_;
        std::vector<Command> pending_;
        std::vector<Command> draining_;
        mutable std::mutex queueMutex_;
        std::mutex playMutex_;

        std::atomic<float> busGains_[static_cast<std::size_t>(AudioBus::Count)];
    };
}
