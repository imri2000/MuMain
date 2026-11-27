#include "stdafx.h"

#include "Dotnet/VoiceCodec.h"

#include "Dotnet/Connection.h"

#include <coreclr_delegates.h>

namespace DotNetBridge
{
namespace
{
typedef int32_t(CORECLR_DELEGATE_CALLTYPE* CreateFn)();
typedef void(CORECLR_DELEGATE_CALLTYPE* DestroyFn)(int32_t);
typedef int32_t(CORECLR_DELEGATE_CALLTYPE* EncodeFn)(int32_t, const int16_t*, int32_t, uint8_t*, int32_t);
typedef int32_t(CORECLR_DELEGATE_CALLTYPE* DecodeFn)(int32_t, const uint8_t*, int32_t, int16_t*, int32_t);

// The exports are optional: a library from before the voice chat has none, and every call then does nothing.
struct EncoderExports
{
    CreateFn create = LoadManagedSymbol<CreateFn>("VoiceEncoder_Create");
    EncodeFn encode = LoadManagedSymbol<EncodeFn>("VoiceEncoder_Encode");
    DestroyFn destroy = LoadManagedSymbol<DestroyFn>("VoiceEncoder_Destroy");
};

struct DecoderExports
{
    CreateFn create = LoadManagedSymbol<CreateFn>("VoiceDecoder_Create");
    DecodeFn decode = LoadManagedSymbol<DecodeFn>("VoiceDecoder_Decode");
    DestroyFn destroy = LoadManagedSymbol<DestroyFn>("VoiceDecoder_Destroy");
};

const EncoderExports& Encoders()
{
    static const EncoderExports exports;
    return exports;
}

const DecoderExports& Decoders()
{
    static const DecoderExports exports;
    return exports;
}
} // namespace

VoiceEncoder::VoiceEncoder()
{
    const auto& exports = Encoders();
    if (exports.create && exports.encode && exports.destroy)
        m_handle = exports.create();
}

VoiceEncoder::~VoiceEncoder()
{
    if (m_handle != 0)
        Encoders().destroy(m_handle);
}

int32_t VoiceEncoder::Encode(const int16_t* pcm, int32_t sampleCount, uint8_t* output, int32_t capacity)
{
    return m_handle != 0 ? Encoders().encode(m_handle, pcm, sampleCount, output, capacity) : -1;
}

VoiceDecoder::VoiceDecoder()
{
    const auto& exports = Decoders();
    if (exports.create && exports.decode && exports.destroy)
        m_handle = exports.create();
}

VoiceDecoder::~VoiceDecoder()
{
    if (m_handle != 0)
        Decoders().destroy(m_handle);
}

int32_t VoiceDecoder::Decode(const uint8_t* data, int32_t length, int16_t* pcm, int32_t sampleCapacity)
{
    return m_handle != 0 ? Decoders().decode(m_handle, data, length, pcm, sampleCapacity) : -1;
}

int32_t VoiceDecoder::Conceal(int16_t* pcm, int32_t frameSamples)
{
    return m_handle != 0 ? Decoders().decode(m_handle, nullptr, 0, pcm, frameSamples) : -1;
}
} // namespace DotNetBridge
