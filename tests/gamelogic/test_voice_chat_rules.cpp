// Tests of the voice chat's rules which need no devices: the order of a speaker's messages and the push-to-talk key.

#include "GameLogic/Voice/PushToTalkKey.h"
#include "GameLogic/Voice/VoiceSequence.h"

#include "doctest.h"

using GameLogic::Voice::ParsePushToTalkKey;
using GameLogic::Voice::VoiceSequence;

TEST_CASE("the first message of a speaker plays, the next ones in order too [voice][sequence]")
{
    VoiceSequence sequence;
    CHECK(sequence.Accept(10).play);
    const auto next = sequence.Accept(11);
    CHECK(next.play);
    CHECK(next.concealed == 0);
}

TEST_CASE("a short gap is made up, a long one starts over [voice][sequence]")
{
    VoiceSequence sequence;
    sequence.Accept(10);
    const auto shortGap = sequence.Accept(13);
    CHECK(shortGap.play);
    CHECK(shortGap.concealed == 2);
    const auto longGap = sequence.Accept(40);
    CHECK(longGap.play);
    CHECK(longGap.concealed == 0);
}

TEST_CASE("an old or repeated message is dropped, also across the wrap [voice][sequence]")
{
    VoiceSequence sequence;
    sequence.Accept(65535);
    CHECK(sequence.Accept(0).play);
    CHECK_FALSE(sequence.Accept(0).play);
    CHECK_FALSE(sequence.Accept(65535).play);
    sequence.Reset();
    CHECK(sequence.Accept(65535).play);
}

TEST_CASE("the push-to-talk key is a letter, a digit or F1 to F12 [voice][keys]")
{
    CHECK(ParsePushToTalkKey(L"Y") == 'Y');
    CHECK(ParsePushToTalkKey(L"y") == 'Y');
    CHECK(ParsePushToTalkKey(L"5") == '5');
    CHECK(ParsePushToTalkKey(L"F1") == 0x70);
    CHECK(ParsePushToTalkKey(L"f12") == 0x7B);
    CHECK_FALSE(ParsePushToTalkKey(L"").has_value());
    CHECK_FALSE(ParsePushToTalkKey(L"F0").has_value());
    CHECK_FALSE(ParsePushToTalkKey(L"F13").has_value());
    CHECK_FALSE(ParsePushToTalkKey(L"Space").has_value());
    CHECK_FALSE(ParsePushToTalkKey(L"-").has_value());
}
