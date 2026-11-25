//
// Created by William Zweifel on 8/8/26.
//
#include "../../../include/flit/systems/audio/AudioMixer.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Flit {
    namespace {
        constexpr float kPi = std::numbers::pi_v<float>;

        void ComputePan(const float pan, float& outL, float& outR) {
            const float clamped = std::clamp(pan, -1.0f, 1.0f);
            const float angle = (clamped + 1.0f) * 0.25f * kPi; // 0..pi/2
            outL = std::cos(angle);
            outR = std::sin(angle);
        }

        float LowPassCoeff(const float cutoffHz, const uint32_t sampleRate) {
            const auto nyquist = static_cast<float>(sampleRate);
            if (cutoffHz >= nyquist * 0.98f) return 1.0f;
            const float clamped = std::clamp(cutoffHz, 20.f, nyquist);
            return 1.0f - std::exp(-2.0f * kPi * clamped / static_cast<float>(sampleRate));
        }
    }

    void AudioMixer::Configure(const AudioDeviceConfig& config) {
        config_ = config;

        slots_ = std::vector<Slot>(config.maxVoices);
        voices_.assign(config.maxVoices, Voice{});

        pending_.reserve(config.maxVoices * 4);
        draining_.reserve(config.maxVoices * 4);

        for (auto& gain : busGains_) {
            gain.store(1.0f, std::memory_order_relaxed);
        }
    }

    uint32_t AudioMixer::AcquireSlot() {
        for (uint32_t i = 0; i < slots_.size(); ++i) {
            if (slots_[i].active.load(std::memory_order_acquire)) continue;

            slots_[i].generation.fetch_add(1, std::memory_order_relaxed);
            slots_[i].active.store(true, std::memory_order_release);
            return i;
        }
        return kInvalidSlot;
    }

    VoiceHandle AudioMixer::Play(AudioClipRef clip, const AudioPlayDesc& desc) {
        if (!clip || clip->FrameCount() == 0) return {};

        uint32_t slot;
        uint32_t generation;
        {
            std::lock_guard lock(playMutex_);
            slot = AcquireSlot();
            if (slot == kInvalidSlot) return {};
            generation = slots_[slot].generation.load(std::memory_order_relaxed);
        }

        Command cmd;
        cmd.type = CommandType::Play;
        cmd.slot = slot;
        cmd.generation = generation;
        cmd.clip = std::move(clip);
        cmd.desc = desc;

        {
            std::lock_guard lock(queueMutex_);
            pending_.push_back(std::move(cmd));
        }

        return VoiceHandle{slot + 1, generation};
    }

    void AudioMixer::Stop(VoiceHandle voice, float fadeOutSeconds) {
        if (!voice.IsValid()) return;

        Command cmd;
        cmd.type = CommandType::Stop;
        cmd.slot = voice.id - 1;
        cmd.generation = voice.generation;
        cmd.fadeSeconds = std::max(0.0f, fadeOutSeconds);

        std::lock_guard lock(queueMutex_);
        pending_.push_back(std::move(cmd));
    }

    void AudioMixer::StopAll() {
        Command cmd;
        cmd.type = CommandType::StopAll;

        std::lock_guard lock(queueMutex_);
        pending_.push_back(std::move(cmd));
    }

    void AudioMixer::SetVoiceParams(VoiceHandle voice, const AudioVoiceParams& params) {
        if (!voice.IsValid()) return;

        Command cmd;
        cmd.type = CommandType::SetParams;
        cmd.slot = voice.id - 1;
        cmd.generation = voice.generation;
        cmd.params = params;

        std::lock_guard lock(queueMutex_);
        pending_.push_back(std::move(cmd));
    }

    void AudioMixer::SetBusGain(AudioBus bus, float gain) {
        busGains_[static_cast<std::size_t>(bus)].store(std::max(0.0f, gain), std::memory_order_relaxed);
    }

    float AudioMixer::GetBusGain(AudioBus bus) const {
        return busGains_[static_cast<std::size_t>(bus)].load(std::memory_order_relaxed);
    }

    bool AudioMixer::IsVoiceActive(VoiceHandle voice) const {
        if (!voice.IsValid() || voice.id - 1 >= slots_.size()) return false;

        const Slot& slot = slots_[voice.id - 1];
        return slot.active.load(std::memory_order_acquire) &&
            slot.generation.load(std::memory_order_relaxed) == voice.generation;
    }

    void AudioMixer::DrainCommands() {
        {
            std::lock_guard lock(queueMutex_);
            if (pending_.empty()) return;
            draining_.swap(pending_);
            pending_.clear();
        }

        for (auto& cmd : draining_) {
            if (cmd.type == CommandType::StopAll) {
                for (uint32_t i = 0; i < voices_.size(); ++i) {
                    if (voices_[i].playing) EndVoice(voices_[i], i);
                }
                continue;
            }

            if (cmd.slot >= voices_.size()) continue;
            if (slots_[cmd.slot].generation.load(std::memory_order_relaxed) != cmd.generation) continue;

            Voice& voice = voices_[cmd.slot];

            switch (cmd.type) {
                case CommandType::Play: {
                    voice = Voice{};
                    voice.clip = std::move(cmd.clip);
                    voice.target = cmd.desc.params;
                    voice.bus = cmd.desc.bus;
                    voice.loop = cmd.desc.params.loop;
                    voice.playing = true;

                    const AudioClip& clip = *voice.clip;
                    voice.position = std::clamp(
                        static_cast<double>(cmd.desc.startOffsetSeconds) * clip.sampleRate,
                        0.0,
                        static_cast<double>(clip.FrameCount() - 1)
                    );

                    ComputePan(voice.target.pan, voice.panL, voice.panR);
                    voice.lpCoeff = LowPassCoeff(voice.target.lowPassHz, config_.sampleRate);

                    voice.gain = voice.target.gain *
                                    busGains_[static_cast<std::size_t>(voice.bus)].load(std::memory_order_relaxed) *
                                    busGains_[static_cast<std::size_t>(AudioBus::Master)].load(std::memory_order_relaxed);

                    if (cmd.desc.fadeInSeconds > 0.0f) {
                        voice.fade = 0.0f;
                        voice.fadeStep = 1.0f / (cmd.desc.fadeInSeconds * static_cast<float>(config_.sampleRate));
                    }
                    break;
                }

                case CommandType::SetParams: {
                    voice.target = cmd.params;
                    voice.loop = cmd.params.loop;
                    break;
                }

                case CommandType::Stop: {
                    if (!voice.playing) break;
                    if (cmd.fadeSeconds <= 0.0f) {
                        EndVoice(voice, cmd.slot);
                    } else {
                        voice.fadeStep = -voice.fade / (cmd.fadeSeconds * static_cast<float>(config_.sampleRate));
                    }
                    break;
                }

                default:
                    break;
            }
        }

        draining_.clear();
    }

    void AudioMixer::EndVoice(Voice& voice, uint32_t slot) {
        voice.playing = false;
        voice.clip.reset();
        slots_[slot].active.store(false, std::memory_order_release);
    }

    void AudioMixer::RenderBlock(float* out, uint32_t frameCount) {
        const uint32_t channels = config_.channels;
        std::fill_n(out, static_cast<std::size_t>(frameCount) * channels, 0.0f);

        DrainCommands();

        for (uint32_t i = 0; i < voices_.size(); ++i) {
            if (voices_[i].playing) {
                MixVoice(voices_[i], i, out, frameCount);
            }
        }

        const std::size_t total = static_cast<std::size_t>(frameCount) * channels;
        for (std::size_t i = 0; i < total; ++i) {
            out[i] = std::clamp(out[i], -1.0f, 1.0f);
        }
    }

    void AudioMixer::MixVoice(Voice &voice, uint32_t slot, float *out, uint32_t frames) {
        const AudioClip& clip = *voice.clip;
        const std::size_t frameCount = clip.FrameCount();
        if (frameCount == 0) {
            EndVoice(voice, slot);
            return;
        }

        const float busGain =
                busGains_[static_cast<std::size_t>(voice.bus)].load(std::memory_order_relaxed) *
                busGains_[static_cast<std::size_t>(AudioBus::Master)].load(std::memory_order_relaxed);

        const float invFrames = 1.0f / static_cast<float>(frames);
        const float gainStep = (voice.target.gain * busGain - voice.gain) * invFrames;
        float targetL, targetR;
        ComputePan(voice.target.pan, targetL, targetR);
        const float panLStep = (targetL - voice.panL) * invFrames;
        const float panRStep = (targetR - voice.panR) * invFrames;

        const float lpStep = (LowPassCoeff(voice.target.lowPassHz, config_.sampleRate) - voice.lpCoeff) * invFrames;

        const double rate = static_cast<double>(std::max(0.01f, voice.target.pitch)) *
                            static_cast<double>(clip.sampleRate) /
                            static_cast<double>(config_.sampleRate);

        const std::size_t channels = clip.channels;

        for (uint32_t i = 0; i < frames; ++i) {
            voice.gain += gainStep;
            voice.panL += panLStep;
            voice.panR += panRStep;
            voice.lpCoeff += lpStep;

            if (voice.fadeStep != 0.0f) {
                voice.fade += voice.fadeStep;
                if (voice.fade <= 0.0f) {
                    EndVoice(voice, slot);
                    return;
                }
                if (voice.fade >= 1.0f) {
                    voice.fade = 1.0f;
                    voice.fadeStep = 0.0f;
                }
            }

            const auto i0 = static_cast<std::size_t>(voice.position);
            const auto t = static_cast<float>(voice.position - static_cast<double>(i0));
            std::size_t i1 = i0 + 1;
            if (i1 >= frameCount) i1 = voice.loop ? 0 : i0;

            float left, right;
            if (channels == 1) {
                const float sample = std::lerp(clip.samples[i0], clip.samples[i1], t);
                left = sample;
                right = sample;
            } else {
                left = std::lerp(clip.samples[i0 * channels + 0], clip.samples[i1 * channels + 0], t);
                right = std::lerp(clip.samples[i0 * channels + 1], clip.samples[i1 * channels + 1], t);
            }

            if (voice.lpCoeff < 1.0f) {
                voice.lpState[0] += voice.lpCoeff * (left - voice.lpState[0]);
                voice.lpState[1] += voice.lpCoeff * (right - voice.lpState[1]);
                left = voice.lpState[0];
                right = voice.lpState[1];
            }

            const float envelope = voice.gain * voice.fade;
            out[i * 2 + 0] += left * envelope * voice.panL;
            out[i * 2 + 1] += right * envelope * voice.panR;

            voice.position += rate;
            if (voice.position >= static_cast<double>(frameCount)) {
                if (voice.loop) {
                    voice.position = std::fmod(voice.position, static_cast<double>(frameCount));
                } else {
                    EndVoice(voice, slot);
                    return;
                }
            }
        }
    }
}
