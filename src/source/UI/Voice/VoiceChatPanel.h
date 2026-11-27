#pragma once

#include "GameLogic/Voice/VoiceChat.h"
#include "Network/VoicePackets.h"

#include <string>

namespace UI::Voice::VoiceChatPanel
{
void Initialize();
// Shows the channel, its members and who is speaking while the player is in a voice channel.
void Update(const GameLogic::Voice::VoiceChat::State& state, const std::wstring& pushToTalkKey);
void Release();

// Tells the player in the system messages what came of joining or leaving a channel.
void ShowJoinResult(const Network::Voice::JoinResultMessage& message, const std::wstring& pushToTalkKey);
// Asks for the name of the channel to join.
void PromptForChannel();
// Explains $voice.
void ShowUsage();
} // namespace UI::Voice::VoiceChatPanel
