#include "GameLogic/Voice/VoiceSequence.h"

namespace GameLogic::Voice
{
namespace
{
// Distances above half the number range are messages from before the last one.
constexpr uint16_t HalfRange = 0x8000;
} // namespace

VoiceSequence::Verdict VoiceSequence::Accept(uint16_t sequence)
{
    if (!m_last)
    {
        m_last = sequence;
        return {true, 0};
    }

    const auto distance = static_cast<uint16_t>(sequence - *m_last);
    if (distance == 0 || distance >= HalfRange)
        return {false, 0};

    m_last = sequence;
    const int missing = distance - 1;
    return {true, missing <= MaxConcealedMessages ? missing : 0};
}
} // namespace GameLogic::Voice
