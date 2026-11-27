#pragma once

#include <cstdint>
#include <optional>

namespace GameLogic::Voice
{
// Follows the numbers of the messages of one speaker, which count up by one and wrap at 65536. The server relays
// them in order over TCP; a gap means that the server dropped messages (the speaker sent too much), or that the
// speaker started talking again after a pause.
class VoiceSequence
{
public:
    // Messages missing in front of this one, at most which are worth making up: a longer gap is a new utterance.
    static constexpr int MaxConcealedMessages = 2;

    struct Verdict
    {
        // False for a message older than the last one, or the same again.
        bool play = false;
        // How many lost messages to make up before playing this one; 0 after a long gap.
        int concealed = 0;
    };

    Verdict Accept(uint16_t sequence);
    void Reset()
    {
        m_last.reset();
    }

private:
    std::optional<uint16_t> m_last;
};
} // namespace GameLogic::Voice
