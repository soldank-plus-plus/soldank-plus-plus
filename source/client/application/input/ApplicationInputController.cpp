module;

#include <GLFW/glfw3.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

export module Application.Input.ApplicationInputController;

import Extern.Glm;

import Application.ClientModes;
import Application.Input.InputRouter;
import Application.Input.InputSnapshot;
import Application.Input.PlatformInput;
import Application.Window;
import ClientState;
import Chat.Model;
import Client.CommandConsole;
import DebugUI;
import Gameplay.WeaponMenu;
import Gameplay.GameSession;
import Runtime.ClientRuntime;

import Shared.Core.IWorld;
import Shared.Core.Types.TeamType;
import Shared.Core.Types.WeaponType;
import Shared.Core.GameModes.GameModeRuntime;

export namespace Soldank
{
class ApplicationInputController
{
public:
    ApplicationInputController(Window& window,
                               IWorld& world,
                               ClientState& client_state,
                               ClientRuntime& client_runtime,
                               const GameSession& game_session)
        : window_(window)
        , world_(world)
        , client_state_(client_state)
        , client_runtime_(client_runtime)
        , game_session_(game_session)
    {
    }

    void ConfigureHandlers()
    {
        input_router_.SetMouseButtonHandler([this](int button, int action) {
            if (client_state_.weapon_menu.IsVisible() && button == GLFW_MOUSE_BUTTON_LEFT &&
                action == GLFW_PRESS) {
                if (const auto segment = client_state_.weapon_menu.GetHighlightedSegment()) {
                    SelectWeapon(*segment);
                }
                return;
            }
            if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS) {
                client_state_.event_left_mouse_button_clicked.Notify();
            }
            if (button == GLFW_MOUSE_BUTTON_RIGHT && action == GLFW_PRESS) {
                client_state_.event_right_mouse_button_clicked.Notify();
            }
            if (button == GLFW_MOUSE_BUTTON_MIDDLE && action == GLFW_PRESS) {
                client_state_.event_middle_mouse_button_clicked.Notify();
            }
            if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_RELEASE) {
                client_state_.event_left_mouse_button_released.Notify();
            }
            if (button == GLFW_MOUSE_BUTTON_RIGHT && action == GLFW_RELEASE) {
                client_state_.event_right_mouse_button_released.Notify();
            }
            if (button == GLFW_MOUSE_BUTTON_MIDDLE && action == GLFW_RELEASE) {
                client_state_.event_middle_mouse_button_released.Notify();
            }
        });

        input_router_.SetKeyHandler(
          [this](int key, int action, int modifiers) { HandleKey(key, action, modifiers); });
        input_router_.SetGlobalKeyPredicate([this](int key) {
            return client_state_.map_editor_state.is_play_mode_shortcut_capture_active ||
                   client_state_.map_editor_state.tool_shortcut_capture_index >= 0 ||
                   client_state_.map_editor_state.shortcut_capture_binding_index >= 0 ||
                   key == GLFW_KEY_ESCAPE;
        });

        input_router_.SetMouseScreenMoveHandler(
          [this](glm::vec2 last_mouse_position, glm::vec2 new_mouse_position) {
              if (std::abs(last_mouse_position.x - new_mouse_position.x) > 0.001F ||
                  std::abs(last_mouse_position.y - new_mouse_position.y) > 0.001F) {
                  client_state_.event_mouse_screen_position_changed.Notify(last_mouse_position,
                                                                           new_mouse_position);
              }
          });
        input_router_.SetMouseMapMoveHandler(
          [this](glm::vec2 last_mouse_position, glm::vec2 new_mouse_position) {
              if (std::abs(last_mouse_position.x - new_mouse_position.x) > 0.0000001F ||
                  std::abs(last_mouse_position.y - new_mouse_position.y) > 0.0000001F) {
                  client_state_.event_mouse_map_position_changed.Notify(last_mouse_position,
                                                                        new_mouse_position);
                  client_state_.input.mouse_map_position = GetMouseMapPosition();
              }
          });
        input_router_.SetMouseScrollHandler([this](float wheel_delta) {
            if (client_state_.weapon_menu.IsVisible()) {
                client_state_.weapon_menu.Scroll(wheel_delta);
                return;
            }
            if (wheel_delta < 0.0F) {
                client_state_.event_mouse_wheel_scrolled_down.Notify();
            } else if (wheel_delta > 0.0F) {
                client_state_.event_mouse_wheel_scrolled_up.Notify();
            }

            glm::vec2 mouse_map_position = GetMouseMapPosition();
            client_state_.event_mouse_map_position_changed.Notify(
              client_state_.input.mouse_map_position, mouse_map_position);
            client_state_.input.mouse_map_position = mouse_map_position;
        });
    }

    void ResetMousePositions()
    {
        input_router_.ResetMousePositions(GetMouseScreenPosition(), GetMouseMapPosition());
    }

    static std::optional<ChatChannel> GetChatShortcut(int key, int action, int modifiers)
    {
        if (action != GLFW_PRESS || (key != GLFW_KEY_ENTER && key != GLFW_KEY_KP_ENTER)) {
            return std::nullopt;
        }
        return (static_cast<unsigned int>(modifiers) & static_cast<unsigned int>(GLFW_MOD_SHIFT)) !=
                   0
                 ? ChatChannel::Team
                 : ChatChannel::All;
    }

    void Route()
    {
        const InputSnapshot input_snapshot = window_.GetPlatformInput().CreateSnapshot(
          GetMouseScreenPosition(), GetMouseMapPosition());
        const auto& editor_state = client_state_.map_editor_state;
        const bool modal_open =
          editor_state.is_play_test_escape_menu_open || editor_state.is_modal_or_popup_open;
        for (const auto& change : input_snapshot.key_changes) {
            if (change.key == GLFW_KEY_GRAVE_ACCENT && change.action == GLFW_PRESS &&
                change.modifiers == 0 &&
                (client_state_.console.open ||
                 (!client_state_.chat.open && IsGameplayActive() && !modal_open))) {
                auto& console = client_state_.console;
                console.open = !console.open;
                console.focus_input = console.open;
                UpdateContext();
                return;
            }
        }
        for (const auto& change : input_snapshot.key_changes) {
            const auto channel = GetChatShortcut(change.key, change.action, change.modifiers);
            if (!IsTextOverlayOpen() && IsGameplayActive() && !DebugUI::GetWantTextInput() &&
                !modal_open && channel) {
                client_state_.chat.Open(*channel);
                UpdateContext();
                break;
            }
        }
        PointWeaponMenu();
        input_router_.Route(input_snapshot);
        SyncWeaponMenuCursor();
    }

    void UpdateContext()
    {
        if (client_state_.client_soldier_id) {
            const auto& soldier = world_.GetSoldier(*client_state_.client_soldier_id);
            client_state_.weapon_menu.ObserveSoldier(IsGameplayActive() && soldier.active &&
                                                       !soldier.IsSpectator(),
                                                     soldier.dead_meat,
                                                     soldier.life_sequence);
            const auto* mode = world_.GetStateManager()->GetGameMode();
            client_state_.chat.local_team = soldier.team;
            client_state_.chat.team_available =
              soldier.IsSpectator() ||
              (mode != nullptr && mode->Settings().team_count > 0 && IsChatTeam(soldier.team));
        } else {
            client_state_.weapon_menu.ObserveSoldier(false, false, 0);
            client_state_.chat.team_available = false;
        }
        const bool overlay_open = IsTextOverlayOpen();
        if (overlay_was_open_ != overlay_open) {
            if (overlay_open) {
                const auto& input = window_.GetPlatformInput();
                saved_overlay_cursor_ = { input.GetX(), input.GetY() };
            } else {
                window_.SetCursorScreenPosition(saved_overlay_cursor_);
            }
            window_.GetPlatformInput().SuppressHeldActions();
            client_state_.kill_button_just_pressed = false;
            overlay_was_open_ = overlay_open;
            ResetMousePositions();
        }
        const auto& editor_state = client_state_.map_editor_state;
        const bool modal_open =
          editor_state.is_play_test_escape_menu_open || editor_state.is_modal_or_popup_open;
        const bool is_ui_captured = overlay_open || modal_open || DebugUI::GetWantCaptureMouse() ||
                                    editor_state.is_mouse_hovering_over_ui;
        if (IsGameplayActive()) {
            UpdateCursorMode(is_ui_captured ? CursorMode::Normal : CursorMode::Locked);
        }
        input_router_.SetActiveContext(client_runtime_.GetInputContext(is_ui_captured));
        input_router_.SetKeyboardCaptured(overlay_open || modal_open || DebugUI::GetWantTextInput());
        SyncWeaponMenuCursor();
    }

    void UpdateWindowSize()
    {
        glm::ivec2 window_size = window_.GetWindowSize();
        client_state_.input.window_width = static_cast<float>(window_size.x);
        client_state_.input.window_height = static_cast<float>(window_size.y);
    }

    bool IsUiCaptured() const
    {
        return input_router_.GetActiveContext() == InputContext::UiCaptured;
    }

    glm::vec2 GetMouseScreenPosition() const { return window_.GetCursorScreenPosition(); }

    // The weapon menu borrows the cursor, so aiming continues from where it was.
    glm::vec2 GetAimCursorPosition() const
    {
        const auto& input = window_.GetPlatformInput();
        return saved_aim_cursor_.value_or(glm::vec2(input.GetX(), input.GetY()));
    }

    void SetAimCursorPosition(glm::vec2 position)
    {
        if (saved_aim_cursor_) {
            saved_aim_cursor_ = glm::clamp(position, glm::vec2(0.0F), GetWindowSize());
        } else {
            window_.SetCursorScreenPosition(position);
        }
    }

    glm::vec2 GetMouseMapPosition() const
    {
        if (IsTextOverlayOpen()) {
            return client_state_.input.mouse_map_position;
        }
        glm::vec2 window_size = window_.GetWindowSize();
        glm::vec2 mouse_map_position;
        if (window_.GetCursorMode() == CursorMode::Locked || saved_aim_cursor_) {
            const auto aim_cursor = GetAimCursorPosition();
            mouse_map_position = { aim_cursor.x, window_size.y - aim_cursor.y };
        } else {
            mouse_map_position = window_.GetCursorScreenPosition();
        }

        float ratio_x = window_size.x / client_state_.camera.view.GetWidth();
        float ratio_y = window_size.y / client_state_.camera.view.GetHeight();
        mouse_map_position.x /= ratio_x;
        mouse_map_position.y /= ratio_y;
        window_size.x /= ratio_x;
        window_size.y /= ratio_y;
        mouse_map_position.x =
          mouse_map_position.x - window_size.x / 2.0F + client_state_.camera.position.x;
        mouse_map_position.y =
          mouse_map_position.y - window_size.y / 2.0F - client_state_.camera.position.y;
        return mouse_map_position;
    }

private:
    bool IsTextOverlayOpen() const { return client_state_.chat.open || client_state_.console.open; }

    glm::vec2 GetWindowSize() const { return window_.GetWindowSize(); }

    WeaponType GetCurrentMenuChoice() const
    {
        return client_state_.GetWeaponChoice(client_state_.weapon_menu.GetCategory().slot);
    }

    void SelectWeapon(std::size_t segment)
    {
        auto& menu = client_state_.weapon_menu;
        const auto previous_category = menu.GetCategoryIndex();
        if (const auto selection = menu.Select(segment, GetCurrentMenuChoice())) {
            client_state_.SetWeaponChoice(selection->slot, selection->weapon);
        }
        // Start the next category from the center, so a second click cannot select by accident.
        if (menu.IsVisible() && menu.GetCategoryIndex() != previous_category) {
            window_.SetCursorScreenPosition(MakeWeaponMenuLayout(GetWindowSize()).center);
        }
    }

    void PointWeaponMenu()
    {
        const auto layout = MakeWeaponMenuLayout(GetWindowSize());
        if (!saved_aim_cursor_ || IsUiCaptured() || layout.radius <= 0.0F) {
            return;
        }
        const auto& input = window_.GetPlatformInput();
        const glm::vec2 cursor(input.GetX(), input.GetY());
        client_state_.weapon_menu.PointAt((cursor - layout.center) / layout.radius);
    }

    // Lends the cursor to the visible menu and gives it back afterwards. Movement keys stay live.
    void SyncWeaponMenuCursor()
    {
        const bool visible = client_state_.weapon_menu.IsVisible();
        if (visible == saved_aim_cursor_.has_value()) {
            return;
        }
        if (!IsGameplayActive()) {
            saved_aim_cursor_.reset();
            return;
        }
        if (IsUiCaptured()) {
            return;
        }
        if (visible) {
            saved_aim_cursor_ = GetAimCursorPosition();
            window_.SetCursorScreenPosition(MakeWeaponMenuLayout(GetWindowSize()).center);
        } else {
            window_.SetCursorScreenPosition(*saved_aim_cursor_);
            saved_aim_cursor_.reset();
            // The click that closed the menu must not fire the weapon.
            window_.GetPlatformInput().SuppressHeldButton(GLFW_MOUSE_BUTTON_LEFT);
        }
        ResetMousePositions();
    }

    // Returns true when the weapon menu used the key.
    bool HandleWeaponMenuKey(int key, int modifiers)
    {
        constexpr auto SYSTEM_MODIFIERS =
          static_cast<unsigned int>(GLFW_MOD_ALT | GLFW_MOD_CONTROL | GLFW_MOD_SUPER);
        if (!IsGameplayActive() || (static_cast<unsigned int>(modifiers) & SYSTEM_MODIFIERS) != 0) {
            return false;
        }
        auto& menu = client_state_.weapon_menu;
        if (key == GLFW_KEY_TAB) {
            menu.Toggle();
            return true;
        }
        if (!menu.IsVisible() || key < GLFW_KEY_0 || key > GLFW_KEY_9) {
            return false;
        }
        for (std::size_t segment = 0; segment < menu.GetCategory().weapons.size(); ++segment) {
            if (GetWeaponMenuKeyLabel(segment) == static_cast<char>('0' + key - GLFW_KEY_0)) {
                SelectWeapon(segment);
                break;
            }
        }
        return true;
    }

    void HandleKey(int key, int action, int modifiers)
    {
        if (IsTextOverlayOpen()) {
            if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS) {
                if (client_state_.console.open) {
                    client_state_.console.open = false;
                } else {
                    client_state_.chat.open = false;
                }
                UpdateContext();
            }
            return;
        }
        if (action == GLFW_PRESS && HandleWeaponMenuKey(key, modifiers)) {
            return;
        }
        if (action == GLFW_PRESS) {
            client_state_.event_key_pressed.Notify(key, modifiers);
            if (IsGameplayActive() && client_state_.client_soldier_id &&
                !world_.GetSoldier(*client_state_.client_soldier_id).IsSpectator()) {
                if (key == GLFW_KEY_J) {
                    MoveKeyboardAimCursor(*client_state_.client_soldier_id, -1.0F);
                } else if (key == GLFW_KEY_L) {
                    MoveKeyboardAimCursor(*client_state_.client_soldier_id, 1.0F);
                }
            }
        }
        if (action == GLFW_RELEASE) {
            client_state_.event_key_released.Notify(key, modifiers);
        }
    }

    bool IsGameplayActive() const
    {
        return game_session_.IsGameplayActive(client_runtime_.GetClientMode(),
                                              client_runtime_.GetEditorMode());
    }

    void UpdateCursorMode(CursorMode cursor_mode)
    {
        if (window_.GetCursorMode() == cursor_mode) {
            return;
        }

        const PlatformInput& platform_input = window_.GetPlatformInput();
        const glm::vec2 cursor_position = { static_cast<float>(platform_input.GetX()),
                                            static_cast<float>(platform_input.GetY()) };
        window_.SetCursorMode(cursor_mode);
        if (cursor_mode == CursorMode::Normal) {
            window_.SetCursorScreenPosition(cursor_position);
        }
    }

    void MoveKeyboardAimCursor(std::uint8_t soldier_id, float direction)
    {
        constexpr float KEYBOARD_CURSOR_DISTANCE = 150.0F;
        const glm::vec2& soldier_position = world_.GetSoldier(soldier_id).particle.position;
        glm::vec2 window_size = window_.GetWindowSize();
        float ratio_x = window_size.x / client_state_.camera.view.GetWidth();
        float ratio_y = window_size.y / client_state_.camera.view.GetHeight();
        glm::vec2 soldier_screen_position = {
            (soldier_position.x - client_state_.camera.position.x +
             client_state_.camera.view.GetWidth() / 2.0F) *
              ratio_x,
            (soldier_position.y + client_state_.camera.position.y +
             client_state_.camera.view.GetHeight() / 2.0F) *
              ratio_y
        };
        soldier_screen_position.y = window_size.y - soldier_screen_position.y;
        soldier_screen_position.x += direction * KEYBOARD_CURSOR_DISTANCE;
        SetAimCursorPosition(soldier_screen_position);
    }

    Window& window_;
    IWorld& world_;
    ClientState& client_state_;
    ClientRuntime& client_runtime_;
    const GameSession& game_session_;
    InputRouter input_router_;
    bool overlay_was_open_{};
    glm::vec2 saved_overlay_cursor_{};
    std::optional<glm::vec2> saved_aim_cursor_;
};
} // namespace Soldank
