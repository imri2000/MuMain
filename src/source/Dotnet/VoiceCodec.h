#pragma once

#include <cstdint>

namespace DotNetBridge
{
// The Opus encoder of the voice chat, in the network library: 16 kHz mono. Invalid when the library has no codec.
class VoiceEncoder
{
public:
    VoiceEncoder();
    ~VoiceEncoder();
    VoiceEncoder(const VoiceEncoder&) = delete;
    VoiceEncoder& operator=(const VoiceEncoder&) = delete;

    bool IsValid() const
    {
        return m_handle != 0;
    }
    // Encodes one frame (e.g. 320 samples for 20 ms); the bytes of the encoded frame, or a negative value.
    int32_t Encode(const int16_t* pcm, int32_t sampleCount, uint8_t* output, int32_t capacity);

private:
    int32_t m_handle = 0;
};

// An Opus decoder of the voice chat, one per speaker: it keeps the state of the speaker's stream.
class VoiceDecoder
{
public:
    VoiceDecoder();
    ~VoiceDecoder();
    VoiceDecoder(const VoiceDecoder&) = delete;
    VoiceDecoder& operator=(const VoiceDecoder&) = delete;

    bool IsValid() const
    {
        return m_handle != 0;
    }
    // Decodes one frame; the number of samples, or a negative value.
    int32_t Decode(const uint8_t* data, int32_t length, int16_t* pcm, int32_t sampleCapacity);
    // Makes up a lost frame of the given length from what came before.
    int32_t Conceal(int16_t* pcm, int32_t frameSamples);

private:
    int32_t m_handle = 0;
};
} // namespace DotNetBridge
