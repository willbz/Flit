//
// Created by William Zweifel on 8/8/26.
//

#pragma once

#include <cstddef>
#include <vector>

namespace Flit {

    // Handles ------------------------------------------------------

    struct AudioClipHandle {
        uint32_t id = 0;
        [[nodiscard]] bool IsValid() const { return id != 0; }
    };

    struct VoiceHandle {
        uint32_t id = 0;
        uint32_t generation = 0;
        [[nodiscard]] bool IsValid() const { return id != 0; }
    };

    // Buses --------------------------------------------------------

    enum class AudioBus: uint8_t {
        Master = 0,
        Sfx,
        Music,
        UI,
        Count
    };

    struct AudioVoiceParams {
        float gain = 1.0f;  // linear, 0..N
        float pitch = 1.0f; // playback rate multiplier
        float pan = 0.0f;  // -1 = left, 0 = center, +1 = right
        float lowPassHz = 20000.0f; // occlusion / air absorption
        bool loop = false;
    };

    struct AudioPlayDesc {
        AudioClipHandle clip{};
        AudioBus bus = AudioBus::Sfx;
        AudioVoiceParams params{};
        float startOffsetSeconds = 0.0f;
        float fadeInSeconds = 0.0f;
    };

    struct AudioClipInfo {
        uint32_t sampleRate = 0;
        uint16_t channels = 0;
        std::size_t frameCount = 0;
        float durationSeconds = 0.0f;
    };

    struct AudioDeviceConfig {
        uint32_t sampleRate = 48000;
        uint16_t channels = 2;
        uint32_t blockFrames = 512;
        uint32_t maxVoices = 64;
    };

    struct AudioClipData {
        uint32_t sampleRate = 480000;
        uint16_t channels = 1;
        std::vector<float> samples;
    };
}
