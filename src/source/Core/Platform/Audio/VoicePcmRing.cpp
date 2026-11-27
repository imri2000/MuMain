#include "Core/Platform/Audio/VoicePcmRing.h"

#include <algorithm>
#include <bit>

namespace Core::Audio::Voice
{
VoicePcmRing::VoicePcmRing(size_t capacity)
    : m_samples(std::make_unique<int16_t[]>(std::bit_ceil(std::max<size_t>(capacity, 2)))),
      m_mask(std::bit_ceil(std::max<size_t>(capacity, 2)) - 1)
{
}

size_t VoicePcmRing::Write(std::span<const int16_t> samples)
{
    const size_t written = m_written.load(std::memory_order_relaxed);
    const size_t read = m_read.load(std::memory_order_acquire);
    const size_t count = std::min(samples.size(), Capacity() - (written - read));
    for (size_t i = 0; i < count; ++i)
        m_samples[(written + i) & m_mask] = samples[i];
    m_written.store(written + count, std::memory_order_release);
    return count;
}

size_t VoicePcmRing::Read(std::span<int16_t> samples)
{
    const size_t read = m_read.load(std::memory_order_relaxed);
    const size_t written = m_written.load(std::memory_order_acquire);
    const size_t count = std::min(samples.size(), written - read);
    for (size_t i = 0; i < count; ++i)
        samples[i] = m_samples[(read + i) & m_mask];
    m_read.store(read + count, std::memory_order_release);
    return count;
}

size_t VoicePcmRing::Skip(size_t count)
{
    const size_t read = m_read.load(std::memory_order_relaxed);
    const size_t written = m_written.load(std::memory_order_acquire);
    const size_t skipped = std::min(count, written - read);
    m_read.store(read + skipped, std::memory_order_release);
    return skipped;
}

size_t VoicePcmRing::Available() const
{
    return m_written.load(std::memory_order_acquire) - m_read.load(std::memory_order_acquire);
}
} // namespace Core::Audio::Voice
