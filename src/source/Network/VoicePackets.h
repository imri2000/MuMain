#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

// The voice chat messages of OpenMU (group F5): what the game server sends, and the audio the client sends.
namespace Network::Voice
{
// The result of joining or leaving a voice channel (F5 0F), as the server numbers it.
enum class JoinResult : uint8_t
{
    Joined = 0,
    Left = 1,
    NotAvailable = 2,
    ChannelFull = 3,
    InvalidName = 4,
};

struct JoinResultMessage
{
    JoinResult result = JoinResult::NotAvailable;
    std::wstring channelName;
};

struct Member
{
    uint16_t id = 0;
    std::wstring name;
};

// The relayed audio of a speaker (F5 13). The data points into the received message.
struct VoiceDataMessage
{
    uint16_t speakerId = 0;
    uint16_t sequence = 0;
    std::span<const uint8_t> opusData;
};

// The bytes of a channel name in the messages, in UTF-8.
inline constexpr size_t ChannelNameBytes = 20;
// The most Opus frames one message carries; a message of the client carries two of 20 ms.
inline constexpr size_t MaxFramesPerMessage = 4;
// A frame is prefixed by a byte with its length.
inline constexpr size_t MaxFrameBytes = 255;

// The frames of a message, each without its length byte, pointing into the message.
struct Frames
{
    std::array<std::span<const uint8_t>, MaxFramesPerMessage> frames{};
    size_t count = 0;
};

// Each returns nothing when the message is too short or its content doesn't fit its length.
std::optional<JoinResultMessage> ReadJoinResult(const uint8_t* packet, size_t size);
std::optional<std::vector<Member>> ReadMembers(const uint8_t* packet, size_t size);
std::optional<VoiceDataMessage> ReadVoiceData(const uint8_t* packet, size_t size);

// The frames of the audio of a message; nothing when a length runs past its end or there are more frames than
// MaxFramesPerMessage.
std::optional<Frames> SplitFrames(std::span<const uint8_t> opusData);
// Appends a frame with its length byte to the audio of a message; false when it doesn't fit or is too long.
bool AppendFrame(std::vector<uint8_t>& opusData, std::span<const uint8_t> frame);
} // namespace Network::Voice
