#include "stdafx.h"

#include "GameLogic/Voice/VoiceChat.h"

#include "Core/Platform/Audio/VoiceDevices.h"
#include "Data/GameConfig/GameConfig.h"
#include "Data/GameConfig/GameConfigConstants.h"
#include "Dotnet/VoiceCodec.h"
#include "Network/Server/WSclient.h"

#include <algorithm>

namespace GameLogic::Voice
{
namespace
{
// The longest encoded frame: its length has to fit the byte in front of it.
constexpr int32_t MaxEncodedFrameBytes = static_cast<int32_t>(Network::Voice::MaxFrameBytes);
} // namespace

struct VoiceChat::Speaker
{
    uint16_t id = 0;
    size_t slot = 0;
    DotNetBridge::VoiceDecoder decoder;
    VoiceSequence sequence;
    Clock::time_point lastHeard{};
    // The frames per message of this speaker, so a lost message is made up with as many.
    size_t framesPerMessage = FramesPerMessage;
};

VoiceChat::VoiceChat() = default;
VoiceChat::~VoiceChat() = default;

void VoiceChat::OnJoinResult(const Network::Voice::JoinResultMessage& message)
{
    using Network::Voice::JoinResult;
    if (message.result == JoinResult::Joined)
    {
        m_inChannel = true;
        m_channelName = message.channelName;
    }
    else if (message.result == JoinResult::Left)
    {
        Reset();
    }
}

void VoiceChat::OnMembers(std::vector<Network::Voice::Member> members)
{
    m_members = std::move(members);
    RemoveSpeakersWhoLeft();
}

void VoiceChat::OnVoiceData(const Network::Voice::VoiceDataMessage& message, Clock::time_point now)
{
    if (!m_inChannel || !m_devices)
        return;
    const auto isMember = [&](const Network::Voice::Member& member) { return member.id == message.speakerId; };
    if (std::none_of(m_members.begin(), m_members.end(), isMember))
        return;
    Speaker* speaker = FindOrAddSpeaker(message.speakerId);
    if (speaker == nullptr)
        return;
    const auto frames = Network::Voice::SplitFrames(message.opusData);
    if (!frames || frames->count == 0)
        return;
    const VoiceSequence::Verdict verdict = speaker->sequence.Accept(message.sequence);
    if (!verdict.play)
        return;

    PlayFrames(*speaker, *frames, verdict.concealed);
    speaker->framesPerMessage = frames->count;
    speaker->lastHeard = now;
}

void VoiceChat::RequestJoin(const std::wstring& channelName) const
{
    if (SocketClient != nullptr)
        SocketClient->ToGameServer()->SendVoiceChannelJoinRequest(channelName.c_str());
}

void VoiceChat::RequestLeave() const
{
    if (SocketClient != nullptr)
        SocketClient->ToGameServer()->SendVoiceChannelLeaveRequest();
}

void VoiceChat::Update(bool inWorld, bool pushToTalkHeld, int volume)
{
    if (!inWorld)
    {
        if (m_inChannel || m_devices)
            Reset();
        return;
    }
    if (!m_inChannel || !EnsureDevices())
        return;

    m_devices->Mixer().SetGain(static_cast<float>(volume) / CfgDefaults::CfgDefaultVoiceVolume);
    Transmit(pushToTalkHeld && m_canSpeak);
}

VoiceChat::State VoiceChat::Read(Clock::time_point now, const std::wstring& ownName) const
{
    State state;
    state.inChannel = m_inChannel;
    state.channelName = m_channelName;
    state.transmitting = m_transmitting;
    state.cannotSpeak = m_devicesTried && !m_canSpeak;
    for (const auto& member : m_members)
    {
        const auto isSpeaker = [&](const std::unique_ptr<Speaker>& s) { return s->id == member.id; };
        const auto speaker = std::find_if(m_speakers.begin(), m_speakers.end(), isSpeaker);
        const bool heard = speaker != m_speakers.end() && now - (*speaker)->lastHeard < SpeakingHold;
        const bool self = member.name == ownName;
        state.members.push_back({member.name, self ? m_transmitting : heard});
    }
    return state;
}

void VoiceChat::Reset()
{
    StopTransmitting();
    m_speakers.clear();
    m_slotUsed.fill(false);
    m_devices.reset();
    m_encoder.reset();
    m_devicesTried = false;
    m_canSpeak = false;
    m_inChannel = false;
    m_channelName.clear();
    m_members.clear();
}

// Opened when the player is in a channel, so the microphone is only in use then.
bool VoiceChat::EnsureDevices()
{
    if (m_devicesTried)
        return m_devices != nullptr;
    m_devicesTried = true;

    const auto& config = GameConfig::GetInstance();
    m_devices = std::make_unique<Core::Audio::Voice::VoiceDevices>();
    if (!m_devices->StartPlayback(config.GetVoiceOutputDevice()))
    {
        m_devices.reset();
        return false;
    }
    m_encoder = std::make_unique<DotNetBridge::VoiceEncoder>();
    m_canSpeak = m_encoder->IsValid() && m_devices->StartCapture(config.GetVoiceInputDevice());
    return true;
}

void VoiceChat::Transmit(bool pushToTalkHeld)
{
    if (!pushToTalkHeld)
    {
        StopTransmitting();
        return;
    }
    if (!m_transmitting)
    {
        // What was recorded before the key went down isn't meant for the others.
        m_devices->DiscardCaptured();
        m_transmitting = true;
        m_frameFill = 0;
    }

    while (true)
    {
        const size_t read =
            m_devices->ReadCaptured(std::span(m_frame.data() + m_frameFill, FrameSamples - m_frameFill));
        m_frameFill += read;
        if (m_frameFill < FrameSamples)
            return;
        EncodeFrame();
        m_frameFill = 0;
    }
}

void VoiceChat::StopTransmitting()
{
    if (m_transmitting && m_framesInMessage > 0)
        SendMessage();
    m_transmitting = false;
    m_frameFill = 0;
    m_message.clear();
    m_framesInMessage = 0;
    if (m_devices)
        m_devices->DiscardCaptured();
}

void VoiceChat::EncodeFrame()
{
    std::array<uint8_t, Network::Voice::MaxFrameBytes> encoded{};
    const int32_t length =
        m_encoder->Encode(m_frame.data(), static_cast<int32_t>(FrameSamples), encoded.data(), MaxEncodedFrameBytes);
    if (length <= 0 || !Network::Voice::AppendFrame(m_message, std::span(encoded.data(), static_cast<size_t>(length))))
        return;
    if (++m_framesInMessage == FramesPerMessage)
        SendMessage();
}

void VoiceChat::SendMessage()
{
    if (SocketClient != nullptr && !m_message.empty())
    {
        SocketClient->ToGameServer()->SendVoiceData(m_sequence++, m_message.data(),
                                                    static_cast<int32_t>(m_message.size()));
    }
    m_message.clear();
    m_framesInMessage = 0;
}

VoiceChat::Speaker* VoiceChat::FindOrAddSpeaker(uint16_t id)
{
    const auto isSpeaker = [&](const std::unique_ptr<Speaker>& s) { return s->id == id; };
    if (const auto found = std::find_if(m_speakers.begin(), m_speakers.end(), isSpeaker); found != m_speakers.end())
        return found->get();

    // More speakers than the mixer has slots aren't heard.
    const auto freeSlot = std::find(m_slotUsed.begin(), m_slotUsed.end(), false);
    if (freeSlot == m_slotUsed.end())
        return nullptr;
    auto speaker = std::make_unique<Speaker>();
    if (!speaker->decoder.IsValid())
        return nullptr;
    speaker->id = id;
    speaker->slot = static_cast<size_t>(freeSlot - m_slotUsed.begin());
    *freeSlot = true;
    m_speakers.push_back(std::move(speaker));
    return m_speakers.back().get();
}

void VoiceChat::PlayFrames(Speaker& speaker, const Network::Voice::Frames& frames, int concealedMessages)
{
    std::array<int16_t, MaxDecodedSamples> pcm{};
    auto& mixer = m_devices->Mixer();
    const size_t concealedFrames = static_cast<size_t>(concealedMessages) * speaker.framesPerMessage;
    for (size_t i = 0; i < concealedFrames; ++i)
    {
        const int32_t samples = speaker.decoder.Conceal(pcm.data(), static_cast<int32_t>(FrameSamples));
        if (samples > 0)
            mixer.Push(speaker.slot, std::span(pcm.data(), static_cast<size_t>(samples)));
    }
    for (size_t i = 0; i < frames.count; ++i)
    {
        const auto& frame = frames.frames[i];
        const int32_t samples = speaker.decoder.Decode(frame.data(), static_cast<int32_t>(frame.size()), pcm.data(),
                                                       static_cast<int32_t>(pcm.size()));
        if (samples > 0)
            mixer.Push(speaker.slot, std::span(pcm.data(), static_cast<size_t>(samples)));
    }
}

void VoiceChat::RemoveSpeakersWhoLeft()
{
    const auto left = [&](const std::unique_ptr<Speaker>& speaker)
    {
        const auto isSpeaker = [&](const Network::Voice::Member& member) { return member.id == speaker->id; };
        if (std::any_of(m_members.begin(), m_members.end(), isSpeaker))
            return false;
        m_slotUsed[speaker->slot] = false;
        return true;
    };
    std::erase_if(m_speakers, left);
}

VoiceChat& Chat()
{
    static VoiceChat* const chat = new VoiceChat();
    return *chat;
}
} // namespace GameLogic::Voice
