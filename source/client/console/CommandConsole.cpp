module;
#include "imgui.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

export module Client.CommandConsole;

import Chat.Model;
import Chat.Transcript;
import Shared.Core.Animations.EmoteTypes;

namespace Soldank
{
namespace
{
constexpr std::uint32_t INPUT_COLOR = 0xFFA8CFFF;
constexpr std::uint32_t OUTPUT_COLOR = 0xFFE0E4EB;
constexpr std::uint32_t ERROR_COLOR = 0xFFFF9999;

std::string_view TrimCommand(std::string_view text)
{
    constexpr std::string_view WHITESPACE = " \t\r\n";
    const auto first = text.find_first_not_of(WHITESPACE);
    if (first == std::string_view::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(WHITESPACE) - first + 1);
}
} // namespace

export class CommandConsole
{
public:
    bool open{};
    bool focus_input{};
    std::function<std::string()> request_kill;
    std::function<std::string(Emote)> request_emote;

    void Render(ChatModel& chat)
    {
        for (const auto& error : chat.console_errors) {
            Append(error, ERROR_COLOR);
        }
        chat.console_errors.clear();
        if (!open) {
            return;
        }

        const auto display = ImGui::GetIO().DisplaySize;
        if (focus_input) {
            ImGui::SetNextWindowFocus();
        }
        ImGui::SetNextWindowPos({ 24, 24 }, ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(
          { std::min(720.0F, display.x * 0.9F), std::min(380.0F, display.y * 0.8F) },
          ImGuiCond_FirstUseEver);
        ImGui::PushFont(ChatFonts::Get({}));
        if (ImGui::Begin("Console", &open, ImGuiWindowFlags_NoCollapse)) {
            const float footer =
              ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
            if (ImGui::BeginChild("##ConsoleOutput", { 0, -footer }, ImGuiChildFlags_Borders)) {
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsWindowHovered()) {
                    transcript_.ReleaseKeyboard();
                }
                transcript_.Render(output_);
            }
            ImGui::EndChild();
            RenderInput(chat);
        }
        ImGui::End();
        ImGui::PopFont();
    }

private:
    struct Output
    {
        std::vector<TranscriptLine> entries;
        std::size_t revision{};
        std::size_t evictions{};
    };

    void Append(std::string_view text, std::uint32_t color)
    {
        output_.entries.push_back({ .text = std::string(text), .color = color });
        if (output_.entries.size() > 500) {
            output_.entries.erase(output_.entries.begin());
            ++output_.evictions;
        }
        ++output_.revision;
    }

    std::string Execute(std::string_view line, ChatModel& chat)
    {
        const auto split = line.find_first_of(" \t");
        auto command = line.substr(0, split);
        const auto argument =
          split == std::string_view::npos ? std::string_view{} : TrimCommand(line.substr(split));
        if (command.starts_with('/')) {
            command.remove_prefix(1);
        }

        if (command == "say" || command == "teamsay") {
            if (argument.empty()) {
                return "Usage: " + std::string(command) + " <message>";
            }
            return chat.SendMessage(
              command == "say" ? ChatChannel::All : ChatChannel::Team, std::string(argument), true);
        }
        const auto emote = ParseEmoteCommand("/" + std::string(command));
        if (command != "help" && command != "kill" && !emote) {
            return "Unknown command. Type help to list commands.";
        }
        if (!argument.empty()) {
            return "Usage: " + std::string(command);
        }

        if (command == "help") {
            std::string list = "Emotes:";
            for (const auto& entry : EMOTE_COMMANDS) {
                list += " ";
                list += entry.first;
            }
            Append(list, OUTPUT_COLOR);
            Append("kill  |  say <message>  |  teamsay <message>  |  help", OUTPUT_COLOR);
        } else if (command == "kill") {
            return request_kill ? request_kill() : "Kill is unavailable.";
        } else {
            if (!chat.connected || !request_emote) {
                return "Emotes are unavailable.";
            }
            return request_emote(*emote);
        }
        return {};
    }

    void RenderInput(ChatModel& chat)
    {
        const bool just_opened = focus_input;
        if (just_opened) {
            ImGui::GetIO().ClearInputCharacters();
        }
        if (just_opened ||
            (!ImGui::IsAnyItemActive() && !ImGui::IsMouseDown(ImGuiMouseButton_Left) &&
             !transcript_.HasKeyboardFocus() &&
             ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows))) {
            ImGui::SetKeyboardFocusHere();
            transcript_.ReleaseKeyboard();
            focus_input = false;
        }
        ImGui::SetNextItemWidth(-1.0F);
        const bool submit = ImGui::InputText("##ConsoleCommand",
                                             input_.data(),
                                             input_.size(),
                                             ImGuiInputTextFlags_EnterReturnsTrue |
                                               ImGuiInputTextFlags_CallbackHistory,
                                             HistoryCallback,
                                             this);
        if (ImGui::IsItemActive()) {
            transcript_.ReleaseKeyboard();
        }
        if (!submit || just_opened) {
            return;
        }

        const std::string line(TrimCommand(input_.data()));
        input_.fill('\0');
        history_cursor_.reset();
        saved_draft_.clear();
        if (line.empty()) {
            return;
        }
        if (history_.empty() || history_.back() != line) {
            history_.push_back(line);
            if (history_.size() > 100) {
                history_.pop_front();
            }
        }
        Append("> " + line, INPUT_COLOR);
        const auto error = Execute(line, chat);
        if (!error.empty()) {
            Append(error, ERROR_COLOR);
        }
    }

    static int HistoryCallback(ImGuiInputTextCallbackData* data)
    {
        auto& console = *static_cast<CommandConsole*>(data->UserData);
        auto& cursor = console.history_cursor_;
        if (console.history_.empty()) {
            return 0;
        }
        if (data->EventKey == ImGuiKey_UpArrow) {
            if (!cursor) {
                console.saved_draft_.assign(data->Buf, static_cast<std::size_t>(data->BufTextLen));
                cursor = console.history_.size() - 1;
            } else if (*cursor > 0) {
                --*cursor;
            }
        } else if (cursor) {
            if (*cursor + 1 < console.history_.size()) {
                ++*cursor;
            } else {
                cursor.reset();
            }
        } else {
            return 0;
        }
        const auto& text = cursor ? console.history_.at(*cursor) : console.saved_draft_;
        data->DeleteChars(0, data->BufTextLen);
        data->InsertChars(0, text.c_str());
        return 0;
    }

    Output output_;
    SelectableChatTranscript transcript_;
    std::array<char, 4096> input_{};
    std::deque<std::string> history_;
    std::optional<std::size_t> history_cursor_;
    std::string saved_draft_;
};
} // namespace Soldank
