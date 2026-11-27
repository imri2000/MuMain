#include "stdafx.h"
#include "UI/Voice/VoiceChatPanel.h"

#include "Core/Text/Utf8.h"
#include "I18N/All.h"
#include "UI/Core/WindowSystem.h"
#include "UI/Dialogs/GenericConfirmDialog.h"
#include "UI/Placement/WindowPlacement.h"
#include "UI/RmlBridge/RmlDocumentVisibility.h"
#include "UI/RmlBridge/RmlThemedView.h"
#include "UI/RmlBridge/RmlWorkspaceParticipant.h"

#include <memory>
#include <vector>

namespace UI::Voice::VoiceChatPanel
{
namespace
{
// The name of a channel in the messages: 20 bytes of UTF-8, which the server checks.
constexpr int ChannelNameMaxLength = 20;
// Room for a localized line with a channel name and a key in it.
constexpr size_t MessageChars = 256;

struct MemberRow
{
    Rml::String name;
    bool speaking = false;

    bool operator==(const MemberRow&) const = default;
};

struct VoiceModel
{
    Rml::String title;
    std::vector<MemberRow> members;
    Rml::String hint;
    bool cannotSpeak = false;

    bool operator==(const VoiceModel&) const = default;
};

using View = UI::RmlBridge::ThemedView<VoiceModel>;
std::unique_ptr<View> g_view;
bool g_shown = false;
// The content changed last frame: the panel has its new size now, and its corner is on the right.
bool g_resized = false;

void RegisterModel(Rml::DataModelConstructor& constructor, VoiceModel& model)
{
    auto member = constructor.RegisterStruct<MemberRow>();
    member.RegisterMember("name", &MemberRow::name);
    member.RegisterMember("speaking", &MemberRow::speaking);
    constructor.RegisterArray<std::vector<MemberRow>>();
    constructor.Bind("title", &model.title);
    constructor.Bind("members", &model.members);
    constructor.Bind("hint", &model.hint);
    constructor.Bind("cannot_speak", &model.cannotSpeak);
}

bool EnsureView()
{
    if (!g_view)
    {
        UI::RmlBridge::ThemedViewOptions options;
        options.afterBuild = [] { UI::Placement::Invalidate(); };
        g_view = std::make_unique<View>(
            "voice", RegisterModel, std::vector<UI::RmlBridge::ThemedDocumentSpec>{{"Data/Interface/RmlUi/voice.rml"}},
            std::move(options));
    }
    return g_view->Ensure();
}

std::wstring Format(const wchar_t* format, const std::wstring& first, const std::wstring& second = {})
{
    wchar_t text[MessageChars] = {};
    mu_swprintf_s(text, MessageChars, format, first.c_str(), second.c_str());
    return text;
}

VoiceModel BuildModel(const GameLogic::Voice::VoiceChat::State& state, const std::wstring& pushToTalkKey)
{
    VoiceModel model;
    model.title = Core::Text::ToUtf8(Format(I18N::Game::VoicePanelTitle, state.channelName).c_str());
    for (const auto& member : state.members)
        model.members.push_back({Core::Text::ToUtf8(member.name.c_str()), member.speaking});
    model.cannotSpeak = state.cannotSpeak;
    model.hint = Core::Text::ToUtf8(state.cannotSpeak ? I18N::Game::VoiceCannotSpeak
                                                      : Format(I18N::Game::VoicePanelHint, pushToTalkKey).c_str());
    return model;
}

void AddSystemMessage(const std::wstring& text, mu::ui::window::MESSAGE_TYPE type)
{
    if (g_pSystemLogBox)
        g_pSystemLogBox->AddText(text.c_str(), type);
}

void MarkModelDirty()
{
    g_view->MarkDirty("title");
    g_view->MarkDirty("members");
    g_view->MarkDirty("hint");
    g_view->MarkDirty("cannot_speak");
}
} // namespace

void Initialize()
{
    UI::RmlBridge::RegisterWorkspaceDocument("voice", [] { return g_view ? g_view->Document() : nullptr; }, "panel");
}

void Update(const GameLogic::Voice::VoiceChat::State& state, const std::wstring& pushToTalkKey)
{
    if (!state.inChannel && !g_shown)
        return;
    if (!EnsureView())
        return;

    const bool changed = state.inChannel != g_shown || g_resized;
    g_resized = false;
    if (state.inChannel)
    {
        VoiceModel next = BuildModel(state, pushToTalkKey);
        if (!(next == g_view->GetModel()))
        {
            g_view->GetModel() = std::move(next);
            MarkModelDirty();
            g_resized = true;
        }
    }

    g_shown = state.inChannel;
    UI::RmlBridge::SyncDocumentVisibilityInFront(g_view->Document(), g_shown);
    if (changed)
        UI::Placement::Invalidate();
    if (g_shown || changed)
        UI::Placement::Update();
}

void Release()
{
    UI::Placement::UnregisterParticipant("voice");
    g_view.reset();
    g_shown = false;
    g_resized = false;
}

void ShowJoinResult(const Network::Voice::JoinResultMessage& message, const std::wstring& pushToTalkKey)
{
    using mu::ui::window::TYPE_ERROR_MESSAGE;
    using mu::ui::window::TYPE_SYSTEM_MESSAGE;
    using Network::Voice::JoinResult;
    switch (message.result)
    {
    case JoinResult::Joined:
        AddSystemMessage(Format(I18N::Game::VoiceJoined, message.channelName, pushToTalkKey), TYPE_SYSTEM_MESSAGE);
        break;
    case JoinResult::Left:
        AddSystemMessage(Format(I18N::Game::VoiceLeft, message.channelName), TYPE_SYSTEM_MESSAGE);
        break;
    case JoinResult::ChannelFull:
        AddSystemMessage(Format(I18N::Game::VoiceChannelFull, message.channelName), TYPE_ERROR_MESSAGE);
        break;
    case JoinResult::InvalidName:
        AddSystemMessage(I18N::Game::VoiceInvalidChannelName, TYPE_ERROR_MESSAGE);
        break;
    case JoinResult::NotAvailable:
        AddSystemMessage(I18N::Game::VoiceNotAvailable, TYPE_ERROR_MESSAGE);
        break;
    }
}

void PromptForChannel()
{
    if (!mu::ui::window::g_pGenericConfirmDialog)
        return;
    mu::ui::window::GenericDialogConfig config;
    config.title = I18N::Game::VoiceChatTitle;
    config.primaryLabel = I18N::Game::VoiceJoin;
    config.showCancel = true;
    config.lines = {{I18N::Game::VoiceJoinPrompt, false}};
    config.input = mu::ui::window::GenericDialogConfig::InputField{};
    config.input->maxLength = ChannelNameMaxLength;
    config.onPrimary = []
    {
        const std::wstring name = mu::ui::window::g_pGenericConfirmDialog->GetInputText();
        if (!name.empty())
            GameLogic::Voice::Chat().RequestJoin(name);
    };
    mu::ui::window::g_pGenericConfirmDialog->Show(std::move(config));
}

void ShowUsage()
{
    AddSystemMessage(I18N::Game::VoiceUsage, mu::ui::window::TYPE_SYSTEM_MESSAGE);
}
} // namespace UI::Voice::VoiceChatPanel
