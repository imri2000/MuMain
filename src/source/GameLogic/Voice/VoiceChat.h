#pragma once

#include "Core/Platform/Audio/VoiceMixer.h"
#include "GameLogic/Voice/VoiceSequence.h"
#include "Network/VoicePackets.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Core::Audio::Voice
{
class VoiceDevices;
}

namespace DotNetBridge
{
class VoiceEncoder;
class VoiceDecoder;
} // namespace DotNetBridge

namespace GameLogic::Voice
{
// The voice chat of OpenMU: the player is in at most one named voice channel of the game server, hears its other
// members, and speaks to them while he holds the push-to-talk key. The server relays the audio; this records,
// encodes and sends the player's voice, and decodes and plays the others'.
class VoiceChat
{
public:
    using Clock = std::chrono::steady_clock;

    // 20 ms frames at 16 kHz, two in a message: 25 messages a second while speaking.
    static constexpr size_t FrameSamples = 320;
    static constexpr size_t FramesPerMessage = 2;
    // Opus frames of 60 ms are the longest a speaker may send.
    static constexpr size_t MaxDecodedSamples = FrameSamples * 3;
    // How long a member counts as speaking after his last message.
    static constexpr auto SpeakingHold = std::chrono::milliseconds(300);

    struct MemberState
    {
        std::wstring name;
        bool speaking = false;
    };

    struct State
    {
        bool inChannel = false;
        std::wstring channelName;
        std::vector<MemberState> members;
        bool transmitting = false;
        // The microphone or the codec isn't available: the player hears the others but can't speak.
        bool cannotSpeak = false;
    };

    VoiceChat();
    ~VoiceChat();
    VoiceChat(const VoiceChat&) = delete;
    VoiceChat& operator=(const VoiceChat&) = delete;

    // The messages of the game server.
    void OnJoinResult(const Network::Voice::JoinResultMessage& message);
    void OnMembers(std::vector<Network::Voice::Member> members);
    void OnVoiceData(const Network::Voice::VoiceDataMessage& message, Clock::time_point now);

    void RequestJoin(const std::wstring& channelName) const;
    void RequestLeave() const;

    // Once a frame. Outside the game world, e.g. back in the character selection, the server took the player out of
    // his channel, so the state is dropped.
    void Update(bool inWorld, bool pushToTalkHeld, int volume);
    State Read(Clock::time_point now, const std::wstring& ownName) const;

private:
    struct Speaker;

    void Reset();
    bool EnsureDevices();
    void Transmit(bool pushToTalkHeld);
    void StopTransmitting();
    void EncodeFrame();
    void SendMessage();
    Speaker* FindOrAddSpeaker(uint16_t id);
    void PlayFrames(Speaker& speaker, const Network::Voice::Frames& frames, int concealedMessages);
    void RemoveSpeakersWhoLeft();

    bool m_inChannel = false;
    std::wstring m_channelName;
    std::vector<Network::Voice::Member> m_members;
    std::vector<std::unique_ptr<Speaker>> m_speakers;
    std::array<bool, Core::Audio::Voice::VoiceMixer::SlotCount> m_slotUsed{};

    std::unique_ptr<Core::Audio::Voice::VoiceDevices> m_devices;
    std::unique_ptr<DotNetBridge::VoiceEncoder> m_encoder;
    bool m_devicesTried = false;
    bool m_canSpeak = false;

    std::array<int16_t, FrameSamples> m_frame{};
    size_t m_frameFill = 0;
    std::vector<uint8_t> m_message;
    size_t m_framesInMessage = 0;
    uint16_t m_sequence = 0;
    bool m_transmitting = false;
};

// The client's voice chat. It lives until the process ends: closing its devices and codecs while the process exits
// would call into the network library after it shut down.
VoiceChat& Chat();
} // namespace GameLogic::Voice
