#pragma once

#include <optional>
#include <string_view>

namespace GameLogic::Voice
{
// The key of config.ini's PushToTalkKey as a virtual-key code (what Core::Input::IsKeyDown takes): a letter or a
// digit, or F1 to F12, no matter the case. Nothing for anything else.
std::optional<int> ParsePushToTalkKey(std::wstring_view key);
} // namespace GameLogic::Voice
