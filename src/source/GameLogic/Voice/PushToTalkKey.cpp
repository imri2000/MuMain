#include "GameLogic/Voice/PushToTalkKey.h"

#include <cwctype>

namespace GameLogic::Voice
{
namespace
{
// Win32's VK_F1; the function keys follow it in order. A letter's or a digit's code is its upper-case ASCII value.
constexpr int VirtualKeyF1 = 0x70;
constexpr int FunctionKeyCount = 12;
} // namespace

std::optional<int> ParsePushToTalkKey(std::wstring_view key)
{
    if (key.size() == 1)
    {
        const wchar_t c = static_cast<wchar_t>(std::towupper(key[0]));
        if ((c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9'))
            return static_cast<int>(c);
        return std::nullopt;
    }

    if (key.size() < 2 || key.size() > 3 || std::towupper(key[0]) != L'F')
        return std::nullopt;
    int number = 0;
    for (const wchar_t c : key.substr(1))
    {
        if (c < L'0' || c > L'9')
            return std::nullopt;
        number = number * 10 + (c - L'0');
    }
    if (number < 1 || number > FunctionKeyCount)
        return std::nullopt;
    return VirtualKeyF1 + number - 1;
}
} // namespace GameLogic::Voice
