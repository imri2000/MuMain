// Tests of the voice chat's playback: the ring the samples cross the threads in, and the mixer's delay rules.

#include "Core/Platform/Audio/VoiceMixer.h"
#include "Core/Platform/Audio/VoicePcmRing.h"

#include "doctest.h"

#include <array>
#include <cstdint>
#include <vector>

using Core::Audio::Voice::VoiceMixer;
using Core::Audio::Voice::VoicePcmRing;

TEST_CASE("the ring hands samples over in order and writes no more than fit [voice][audio]")
{
    VoicePcmRing ring(5);
    CHECK(ring.Capacity() == 8);
    const std::array<int16_t, 10> samples{1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    CHECK(ring.Write(samples) == 8);
    std::array<int16_t, 3> read{};
    CHECK(ring.Read(read) == 3);
    CHECK(read == std::array<int16_t, 3>{1, 2, 3});
    CHECK(ring.Write(std::span(samples).subspan(8)) == 2);
    CHECK(ring.Skip(4) == 4);
    std::array<int16_t, 8> rest{};
    CHECK(ring.Read(rest) == 3);
    CHECK(rest[0] == 8);
    CHECK(rest[2] == 10);
    CHECK(ring.Available() == 0);
}

TEST_CASE("a voice plays only once it holds the target delay, and waits again when it runs dry [voice][audio]")
{
    VoiceMixer mixer;
    std::vector<int16_t> voice(VoiceMixer::TargetDelaySamples - 1, 100);
    mixer.Push(0, voice);
    std::vector<int16_t> output(10, -1);
    mixer.Mix(output);
    CHECK(output[0] == 0);

    mixer.Push(0, std::vector<int16_t>(1, 100));
    std::vector<int16_t> all(VoiceMixer::TargetDelaySamples + 10, -1);
    mixer.Mix(all);
    CHECK(all.front() == 100);
    CHECK(all[VoiceMixer::TargetDelaySamples - 1] == 100);
    CHECK(all.back() == 0);
}

TEST_CASE("voices add up, follow the gain and are cut at the limits [voice][audio]")
{
    VoiceMixer mixer;
    mixer.Push(0, std::vector<int16_t>(VoiceMixer::TargetDelaySamples, 20000));
    mixer.Push(1, std::vector<int16_t>(VoiceMixer::TargetDelaySamples, 20000));
    std::vector<int16_t> output(4);
    mixer.Mix(output);
    CHECK(output[0] == 32767);

    VoiceMixer quiet;
    quiet.SetGain(0.5f);
    quiet.Push(3, std::vector<int16_t>(VoiceMixer::TargetDelaySamples, 1000));
    quiet.Mix(output);
    CHECK(output[0] == 500);
}

TEST_CASE("a voice never lags behind more than the maximum delay [voice][audio]")
{
    VoiceMixer mixer;
    mixer.Push(0, std::vector<int16_t>(VoiceMixer::MaxDelaySamples, 1));
    mixer.Push(0, std::vector<int16_t>(VoiceMixer::TargetDelaySamples, 2));
    std::vector<int16_t> output(VoiceMixer::MaxDelaySamples + 1);
    mixer.Mix(output);
    CHECK(output[VoiceMixer::MaxDelaySamples - 1] == 1);
    CHECK(output[VoiceMixer::MaxDelaySamples] == 0);
}
