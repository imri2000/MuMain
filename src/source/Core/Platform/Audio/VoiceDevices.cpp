#include "Core/Platform/Audio/VoiceDevices.h"

#include "Core/Platform/Audio/VoicePcmRing.h"
#include "Core/Text/Utf8.h"
#include "Core/Utilities/Log/MuLogger.h"

#include "miniaudio.h"

#include <algorithm>
#include <cctype>
#include <optional>

namespace Core::Audio::Voice
{
namespace
{
// Half a second of recording, more than the main loop ever leaves unread between two frames.
constexpr size_t CaptureRingSamples = VoiceDevices::SampleRate / 2;

std::string Lowercase(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

// The id of the first device whose name contains the wanted one.
std::optional<ma_device_id> FindDevice(ma_context& context, ma_device_type type, const std::wstring& wanted)
{
    if (wanted.empty())
        return std::nullopt;
    ma_device_info* playback = nullptr;
    ma_uint32 playbackCount = 0;
    ma_device_info* capture = nullptr;
    ma_uint32 captureCount = 0;
    if (ma_context_get_devices(&context, &playback, &playbackCount, &capture, &captureCount) != MA_SUCCESS)
        return std::nullopt;

    const bool isCapture = type == ma_device_type_capture;
    const ma_device_info* devices = isCapture ? capture : playback;
    const ma_uint32 count = isCapture ? captureCount : playbackCount;
    const std::string needle = Lowercase(Core::Text::ToUtf8(wanted.c_str()));
    for (ma_uint32 i = 0; i < count; ++i)
    {
        if (Lowercase(devices[i].name).find(needle) != std::string::npos)
            return devices[i].id;
    }
    mu::log::Get("audio")->warn("VOICE: no {} device matches the configured name; using the default",
                                isCapture ? "capture" : "playback");
    return std::nullopt;
}
} // namespace

struct VoiceDevices::Impl
{
    explicit Impl(VoiceMixer& mixer) : mixer(mixer) {}

    VoiceMixer& mixer;
    VoicePcmRing captured{CaptureRingSamples};
    bool contextReady = false;
    ma_context context{};
    bool captureOpen = false;
    ma_device captureDevice{};
    bool playbackOpen = false;
    ma_device playbackDevice{};

    static void OnCapture(ma_device* device, void*, const void* input, ma_uint32 frameCount)
    {
        auto* self = static_cast<Impl*>(device->pUserData);
        if (input != nullptr)
            self->captured.Write(std::span(static_cast<const int16_t*>(input), frameCount));
    }

    static void OnPlayback(ma_device* device, void* output, const void*, ma_uint32 frameCount)
    {
        auto* self = static_cast<Impl*>(device->pUserData);
        self->mixer.Mix(std::span(static_cast<int16_t*>(output), frameCount));
    }

    bool EnsureContext()
    {
        if (!contextReady)
            contextReady = ma_context_init(nullptr, 0, nullptr, &context) == MA_SUCCESS;
        return contextReady;
    }

    bool Open(ma_device_type type, const std::wstring& deviceName, ma_device& device)
    {
        if (!EnsureContext())
            return false;
        const std::optional<ma_device_id> id = FindDevice(context, type, deviceName);
        ma_device_config config = ma_device_config_init(type);
        const ma_device_id* deviceId = id ? &*id : nullptr;
        if (type == ma_device_type_capture)
        {
            config.capture.format = ma_format_s16;
            config.capture.channels = 1;
            config.capture.pDeviceID = deviceId;
            config.dataCallback = &OnCapture;
        }
        else
        {
            config.playback.format = ma_format_s16;
            config.playback.channels = 1;
            config.playback.pDeviceID = deviceId;
            config.dataCallback = &OnPlayback;
        }
        config.sampleRate = SampleRate;
        config.pUserData = this;
        if (ma_device_init(&context, &config, &device) != MA_SUCCESS)
            return false;
        if (ma_device_start(&device) != MA_SUCCESS)
        {
            ma_device_uninit(&device);
            return false;
        }
        return true;
    }
};

VoiceDevices::VoiceDevices() : m_impl(std::make_unique<Impl>(m_mixer)) {}

VoiceDevices::~VoiceDevices()
{
    Stop();
    if (m_impl->contextReady)
        ma_context_uninit(&m_impl->context);
}

bool VoiceDevices::StartCapture(const std::wstring& deviceName)
{
    if (m_impl->captureOpen)
        return true;
    m_impl->captureOpen = m_impl->Open(ma_device_type_capture, deviceName, m_impl->captureDevice);
    if (!m_impl->captureOpen)
        mu::log::Get("audio")->warn("VOICE: the microphone could not be opened");
    return m_impl->captureOpen;
}

bool VoiceDevices::StartPlayback(const std::wstring& deviceName)
{
    if (m_impl->playbackOpen)
        return true;
    m_impl->playbackOpen = m_impl->Open(ma_device_type_playback, deviceName, m_impl->playbackDevice);
    if (!m_impl->playbackOpen)
        mu::log::Get("audio")->warn("VOICE: the playback device could not be opened");
    return m_impl->playbackOpen;
}

void VoiceDevices::Stop()
{
    if (m_impl->captureOpen)
    {
        ma_device_uninit(&m_impl->captureDevice);
        m_impl->captureOpen = false;
    }
    if (m_impl->playbackOpen)
    {
        ma_device_uninit(&m_impl->playbackDevice);
        m_impl->playbackOpen = false;
    }
    DiscardCaptured();
}

bool VoiceDevices::IsCapturing() const
{
    return m_impl->captureOpen;
}

size_t VoiceDevices::ReadCaptured(std::span<int16_t> samples)
{
    return m_impl->captured.Read(samples);
}

void VoiceDevices::DiscardCaptured()
{
    m_impl->captured.Skip(m_impl->captured.Available());
}
} // namespace Core::Audio::Voice
