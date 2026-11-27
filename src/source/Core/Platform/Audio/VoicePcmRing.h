#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

namespace Core::Audio::Voice
{
// Samples handed from one thread to another without a lock: one thread writes, one thread reads, e.g. the audio
// device's callback and the game's main loop. What doesn't fit is not written.
class VoicePcmRing
{
public:
    // The capacity is rounded up to a power of two.
    explicit VoicePcmRing(size_t capacity);

    // Writer: the number of samples written.
    size_t Write(std::span<const int16_t> samples);
    // Reader: the number of samples read.
    size_t Read(std::span<int16_t> samples);
    // Reader: drops up to count samples; the number dropped.
    size_t Skip(size_t count);
    // Either side: the samples written and not read yet.
    size_t Available() const;
    size_t Capacity() const
    {
        return m_mask + 1;
    }

private:
    std::unique_ptr<int16_t[]> m_samples;
    size_t m_mask;
    std::atomic<size_t> m_written{0};
    std::atomic<size_t> m_read{0};
};
} // namespace Core::Audio::Voice
