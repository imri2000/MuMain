#include "Network/VoicePackets.h"

#include "Core/Text/Utf8.h"

#include <algorithm>

namespace Network::Voice
{
namespace
{
// C1 messages: size [1], code [2], sub code [3]. C2 messages: size [1..2] (big endian), code [3], sub code [4].
constexpr size_t JoinResultSize = 25;
constexpr size_t JoinResultIndex = 4;
constexpr size_t JoinResultNameIndex = 5;
constexpr size_t MembersCountIndex = 5;
constexpr size_t MembersFirstIndex = 6;
constexpr size_t MemberSize = 12;
constexpr size_t MemberNameIndex = 2;
constexpr size_t MemberNameBytes = 10;
constexpr size_t VoiceSpeakerIndex = 5;
constexpr size_t VoiceSequenceIndex = 7;
constexpr size_t VoiceDataIndex = 9;
constexpr uint8_t HighestJoinResult = static_cast<uint8_t>(JoinResult::InvalidName);

uint16_t ReadUInt16LittleEndian(const uint8_t* data)
{
    return static_cast<uint16_t>(data[0] | (data[1] << 8));
}

// A zero-padded UTF-8 field.
std::wstring ReadString(const uint8_t* data, size_t maxBytes)
{
    const auto* end = std::find(data, data + maxBytes, uint8_t{0});
    return Core::Text::FromUtf8(std::string(reinterpret_cast<const char*>(data), static_cast<size_t>(end - data)));
}

// The size a C2 message says it has, cut to what was received.
size_t C2Size(const uint8_t* packet, size_t size)
{
    if (size < 3)
        return 0;
    const size_t declared = (static_cast<size_t>(packet[1]) << 8) | packet[2];
    return std::min(declared, size);
}
} // namespace

std::optional<JoinResultMessage> ReadJoinResult(const uint8_t* packet, size_t size)
{
    if (packet == nullptr || size < JoinResultSize || packet[JoinResultIndex] > HighestJoinResult)
        return std::nullopt;
    return JoinResultMessage{static_cast<JoinResult>(packet[JoinResultIndex]),
                             ReadString(packet + JoinResultNameIndex, ChannelNameBytes)};
}

std::optional<std::vector<Member>> ReadMembers(const uint8_t* packet, size_t size)
{
    if (packet == nullptr)
        return std::nullopt;
    size = C2Size(packet, size);
    if (size < MembersFirstIndex)
        return std::nullopt;
    const size_t count = packet[MembersCountIndex];
    if (size < MembersFirstIndex + count * MemberSize)
        return std::nullopt;

    std::vector<Member> members;
    members.reserve(count);
    for (size_t i = 0; i < count; ++i)
    {
        const uint8_t* entry = packet + MembersFirstIndex + i * MemberSize;
        members.push_back({ReadUInt16LittleEndian(entry), ReadString(entry + MemberNameIndex, MemberNameBytes)});
    }
    return members;
}

std::optional<VoiceDataMessage> ReadVoiceData(const uint8_t* packet, size_t size)
{
    if (packet == nullptr)
        return std::nullopt;
    size = C2Size(packet, size);
    if (size <= VoiceDataIndex)
        return std::nullopt;
    return VoiceDataMessage{ReadUInt16LittleEndian(packet + VoiceSpeakerIndex),
                            ReadUInt16LittleEndian(packet + VoiceSequenceIndex),
                            std::span<const uint8_t>(packet + VoiceDataIndex, size - VoiceDataIndex)};
}

std::optional<Frames> SplitFrames(std::span<const uint8_t> opusData)
{
    Frames result;
    size_t offset = 0;
    while (offset < opusData.size())
    {
        const size_t length = opusData[offset];
        ++offset;
        if (length == 0 || offset + length > opusData.size() || result.count == MaxFramesPerMessage)
            return std::nullopt;
        result.frames[result.count++] = opusData.subspan(offset, length);
        offset += length;
    }
    return result;
}

bool AppendFrame(std::vector<uint8_t>& opusData, std::span<const uint8_t> frame)
{
    if (frame.empty() || frame.size() > MaxFrameBytes)
        return false;
    opusData.push_back(static_cast<uint8_t>(frame.size()));
    opusData.insert(opusData.end(), frame.begin(), frame.end());
    return true;
}
} // namespace Network::Voice
