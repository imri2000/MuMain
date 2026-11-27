// Tests of the voice chat's messages: the layout OpenMU sends (its VoiceChatViewPlugInTest checks the same bytes),
// and that short or inconsistent messages are dropped.

#include "Network/VoicePackets.h"

#include "doctest.h"

#include <cstdint>
#include <vector>

using namespace Network::Voice;

namespace
{
std::vector<uint8_t> JoinResultPacket(uint8_t result, const char* name)
{
    std::vector<uint8_t> packet{0xC1, 25, 0xF5, 0x0F, result};
    packet.resize(25, 0);
    for (size_t i = 0; name[i] != 0; ++i)
        packet[5 + i] = static_cast<uint8_t>(name[i]);
    return packet;
}
} // namespace

TEST_CASE("a join result carries the result and the channel name [network][voice]")
{
    const auto packet = JoinResultPacket(3, "Lobby");
    const auto message = ReadJoinResult(packet.data(), packet.size());
    REQUIRE(message.has_value());
    CHECK(message->result == JoinResult::ChannelFull);
    CHECK(message->channelName == L"Lobby");
}

TEST_CASE("a join result which is short or has an unknown result is dropped [network][voice]")
{
    const auto packet = JoinResultPacket(0, "Lobby");
    CHECK_FALSE(ReadJoinResult(packet.data(), packet.size() - 1).has_value());
    const auto unknown = JoinResultPacket(9, "Lobby");
    CHECK_FALSE(ReadJoinResult(unknown.data(), unknown.size()).has_value());
}

TEST_CASE("the member list has an id and a name per member [network][voice]")
{
    const std::vector<uint8_t> packet{0xC2, 0, 30, 0xF5, 0x11, 2,   0x02, 0x01, 'A', 'l', 'p', 'h', 'a', 0, 0,
                                      0,    0, 0,  7,    0,    'B', 'e',  't',  'a', 0,   0,   0,   0,   0, 0};
    const auto members = ReadMembers(packet.data(), packet.size());
    REQUIRE(members.has_value());
    REQUIRE(members->size() == 2);
    CHECK((*members)[0].id == 0x0102);
    CHECK((*members)[0].name == L"Alpha");
    CHECK((*members)[1].id == 7);
    CHECK((*members)[1].name == L"Beta");
}

TEST_CASE("a member list with more members than bytes is dropped [network][voice]")
{
    const std::vector<uint8_t> packet{0xC2, 0, 18, 0xF5, 0x11, 2, 1, 0, 'A', 0, 0, 0, 0, 0, 0, 0, 0, 0};
    CHECK_FALSE(ReadMembers(packet.data(), packet.size()).has_value());
}

TEST_CASE("relayed audio has the speaker, the sequence and the data [network][voice]")
{
    const std::vector<uint8_t> packet{0xC2, 0, 12, 0xF5, 0x13, 0x02, 0x01, 0x04, 0x03, 2, 0xAA, 0xBB};
    const auto message = ReadVoiceData(packet.data(), packet.size());
    REQUIRE(message.has_value());
    CHECK(message->speakerId == 0x0102);
    CHECK(message->sequence == 0x0304);
    REQUIRE(message->opusData.size() == 3);
    CHECK(message->opusData[1] == 0xAA);
}

TEST_CASE("relayed audio reads no further than the message says it is long [network][voice]")
{
    // Two bytes more were received than the message has: they belong to the next one.
    const std::vector<uint8_t> packet{0xC2, 0, 11, 0xF5, 0x13, 1, 0, 1, 0, 1, 0xAA, 0xFF, 0xFF};
    const auto message = ReadVoiceData(packet.data(), packet.size());
    REQUIRE(message.has_value());
    CHECK(message->opusData.size() == 2);
    const std::vector<uint8_t> empty{0xC2, 0, 9, 0xF5, 0x13, 1, 0, 1, 0};
    CHECK_FALSE(ReadVoiceData(empty.data(), empty.size()).has_value());
}

TEST_CASE("frames are split by their length bytes, and appended with them [network][voice]")
{
    std::vector<uint8_t> data;
    const std::vector<uint8_t> first{1, 2, 3};
    const std::vector<uint8_t> second{4};
    REQUIRE(AppendFrame(data, first));
    REQUIRE(AppendFrame(data, second));
    CHECK(data == std::vector<uint8_t>{3, 1, 2, 3, 1, 4});

    const auto frames = SplitFrames(data);
    REQUIRE(frames.has_value());
    REQUIRE(frames->count == 2);
    CHECK(frames->frames[0].size() == 3);
    CHECK(frames->frames[1][0] == 4);
}

TEST_CASE("audio whose frame runs past its end or which has too many frames is dropped [network][voice]")
{
    const std::vector<uint8_t> overrun{3, 1, 2};
    CHECK_FALSE(SplitFrames(overrun).has_value());
    const std::vector<uint8_t> emptyFrame{0};
    CHECK_FALSE(SplitFrames(emptyFrame).has_value());
    const std::vector<uint8_t> tooMany{1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
    CHECK_FALSE(SplitFrames(tooMany).has_value());
    std::vector<uint8_t> data;
    CHECK_FALSE(AppendFrame(data, std::vector<uint8_t>(MaxFrameBytes + 1, 0)));
}
