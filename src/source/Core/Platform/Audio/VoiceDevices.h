#pragma once

#include "Core/Platform/Audio/VoiceMixer.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>

namespace Core::Audio::Voice
{
// The microphone and the speakers of the voice chat: 16 kHz mono, 16 bit, which the devices convert from and to
// their own format. Kept apart from the game's sound engine, so the voices neither take its channels nor follow its
// 3D positions.
class VoiceDevices
{
public:
    static constexpr int SampleRate = VoiceMixer::SampleRate;

    VoiceDevices();
    ~VoiceDevices();
    VoiceDevices(const VoiceDevices&) = delete;
    VoiceDevices& operator=(const VoiceDevices&) = delete;

    // The device whose name contains deviceName (no matter the case), or the system's default for an empty name or
    // one that matches none. False when no device opens, e.g. without a microphone.
    bool StartCapture(const std::wstring& deviceName);
    bool StartPlayback(const std::wstring& deviceName);
    // Stops and closes both devices.
    void Stop();

    bool IsCapturing() const;
    // The recorded samples since the last read; the oldest are dropped when they aren't read for a while.
    size_t ReadCaptured(std::span<int16_t> samples);
    void DiscardCaptured();

    VoiceMixer& Mixer()
    {
        return m_mixer;
    }

private:
    struct Impl;
    VoiceMixer m_mixer;
    std::unique_ptr<Impl> m_impl;
};
} // namespace Core::Audio::Voice
