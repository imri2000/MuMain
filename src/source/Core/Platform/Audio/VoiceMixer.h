#pragma once

#include "Core/Platform/Audio/VoicePcmRing.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>

namespace Core::Audio::Voice
{
// Mixes the voices of the speakers for the playback device. Each speaker has a slot: the main loop writes the
// decoded samples of the speaker into it, the device's callback mixes all slots.
//
// A slot waits until it holds TargetDelaySamples before it plays, so that messages which arrive a little late don't
// cut the voice; when it runs dry it waits again. It never holds more than MaxDelaySamples: what's above is dropped,
// so a speaker whose messages came in a burst doesn't lag behind for the rest of the conversation.
class VoiceMixer
{
public:
    static constexpr int SampleRate = 16000;
    static constexpr size_t SlotCount = 16;
    static constexpr size_t TargetDelaySamples = SampleRate * 80 / 1000;
    static constexpr size_t MaxDelaySamples = SampleRate * 400 / 1000;

    VoiceMixer();

    // Main loop: queues decoded samples of the slot's speaker; what's above MaxDelaySamples is dropped.
    void Push(size_t slot, std::span<const int16_t> samples);
    // Main loop: the gain of all voices, 0 to 1 and above for louder.
    void SetGain(float gain)
    {
        m_gain.store(gain, std::memory_order_relaxed);
    }

    // Device callback: fills the output with the mix of the slots which play.
    void Mix(std::span<int16_t> output);

private:
    struct Slot
    {
        Slot() : samples(MaxDelaySamples * 2) {}
        VoicePcmRing samples;
        // Read and written by the callback only.
        bool playing = false;
    };

    std::array<Slot, SlotCount> m_slots;
    std::atomic<float> m_gain{1.0f};
};
} // namespace Core::Audio::Voice
