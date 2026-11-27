#include "Core/Platform/Audio/VoiceMixer.h"

#include <algorithm>
#include <limits>

namespace Core::Audio::Voice
{
namespace
{
// The callback mixes in pieces of this size, so that it needs no buffer of the device's size.
constexpr size_t MixChunkSamples = 256;
} // namespace

VoiceMixer::VoiceMixer() = default;

void VoiceMixer::Push(size_t slot, std::span<const int16_t> samples)
{
    if (slot >= SlotCount)
        return;
    auto& ring = m_slots[slot].samples;
    const size_t room = MaxDelaySamples > ring.Available() ? MaxDelaySamples - ring.Available() : 0;
    ring.Write(samples.first(std::min(samples.size(), room)));
}

void VoiceMixer::Mix(std::span<int16_t> output)
{
    const float gain = m_gain.load(std::memory_order_relaxed);
    std::array<int32_t, MixChunkSamples> sum{};
    std::array<int16_t, MixChunkSamples> voice{};
    for (size_t start = 0; start < output.size(); start += MixChunkSamples)
    {
        const size_t count = std::min(MixChunkSamples, output.size() - start);
        std::fill_n(sum.begin(), count, 0);
        for (auto& slot : m_slots)
        {
            const size_t available = slot.samples.Available();
            if (!slot.playing && available < TargetDelaySamples)
                continue;
            slot.playing = true;
            const size_t read = slot.samples.Read(std::span(voice.data(), count));
            for (size_t i = 0; i < read; ++i)
                sum[i] += voice[i];
            if (read < count)
                slot.playing = false;
        }

        for (size_t i = 0; i < count; ++i)
        {
            const float mixed = static_cast<float>(sum[i]) * gain;
            output[start + i] =
                static_cast<int16_t>(std::clamp(mixed, static_cast<float>(std::numeric_limits<int16_t>::min()),
                                                static_cast<float>(std::numeric_limits<int16_t>::max())));
        }
    }
}
} // namespace Core::Audio::Voice
