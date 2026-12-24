module;

#include <GLFW/glfw3.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <algorithm>
#include <array>

export module Gameplay.PlayerController;

import Extern.Glm;

import Application.Input.ApplicationInputController;
import Application.Input.PlatformInput;
import Application.Input.PlayerInput;
import Application.Window;
import ClientState;

import Shared.Core.Entities.Soldier;
import Shared.Core.Entities.Weapon;
import Shared.Core.Utility.SerialNumber;
import Gameplay.WeaponRecoil;
import Shared.Core.Types.WeaponType;
import Shared.Core.Animations;
import Shared.Core.IWorld;
import Shared.Core.State.Control;
import Shared.Core.State.StateManager;

export namespace Soldank
{
class PlayerController
{
public:
    PlayerController(IWorld& world,
                     Window& window,
                     std::shared_ptr<ClientState> client_state,
                     ApplicationInputController& input_controller)
        : world_(world)
        , window_(window)
        , client_state_(std::move(client_state))
        , input_controller_(input_controller)
    {
    }

    bool IsSpectating() const
    {
        if (!client_state_->client_soldier_id) {
            return false;
        }
        const auto& soldier = world_.GetSoldier(*client_state_->client_soldier_id);
        return soldier.active && soldier.IsSpectator();
    }

    void UseFreeSpectatorCamera()
    {
        followed_soldier_id_.reset();
        was_spectating_ = true;
        window_.SetCursorScreenPosition(glm::vec2(window_.GetWindowSize()) * 0.5F);
    }

    void CycleSpectatorTarget(bool forward)
    {
        const auto& state = *world_.GetStateManager();
        const int slots = static_cast<int>(state.GetSoldiersCount());
        const int direction = forward ? 1 : -1;
        const int start = followed_soldier_id_ ? *followed_soldier_id_ : (forward ? slots - 1 : 0);
        for (int step = 1; step <= slots; ++step) {
            const auto id = static_cast<std::uint8_t>((start + direction * step + slots) % slots);
            const auto& target = state.GetSoldier(id);
            if (target.active && !target.IsSpectator()) {
                if (followed_soldier_id_ != id) {
                    followed_soldier_id_ = id;
                    CenterCameraOn(target);
                }
                was_spectating_ = true;
                return;
            }
        }
        UseFreeSpectatorCamera();
    }

    void Update(std::uint8_t soldier_id)
    {
        if (IsSpectating()) {
            UpdateSpectatorCamera();
            recoil_initialized_ = false;
            return;
        }
        if (was_spectating_) {
            was_spectating_ = false;
            followed_soldier_id_.reset();
            CenterCameraOn(world_.GetSoldier(soldier_id));
        }

        // Choices are plain settings, so open interface windows must not hold them back.
        if (world_.GetSoldier(soldier_id).active) {
            world_.UpdateWeaponChoices(soldier_id,
                                       client_state_->primary_weapon_type_choice,
                                       client_state_->secondary_weapon_type_choice);
        }

        if (client_state_->chat.open || input_controller_.IsUiCaptured()) {
            world_.GetStateManager()->SoldierControlApply(
              soldier_id, [](const Soldier& /*soldier*/, Control& control) { control = {}; });
            client_state_->player_was_holding_left = false;
            client_state_->player_was_holding_right = false;
            client_state_->player_was_running_left = false;
            client_state_->player_was_jumping = false;
            return;
        }
        UpdateRecoil(world_.GetSoldier(soldier_id));
        const PlatformInput& input = window_.GetPlatformInput();
        client_state_->input.mouse_screen_position = { input.GetX(), input.GetY() };
        glm::vec2 mouse_position = input_controller_.GetAimCursorPosition();

        float ratio_x = client_state_->input.window_width / client_state_->camera.view.GetWidth();
        float ratio_y = client_state_->input.window_height / client_state_->camera.view.GetHeight();
        mouse_position.x /= ratio_x;
        mouse_position.y /= ratio_y;
        client_state_->camera.previous_position = client_state_->camera.position;

        const Soldier& soldier = world_.GetStateManager()->GetSoldier(soldier_id);
        if (!soldier.active) {
            client_state_->camera.position = { 0.0F, 0.0F };
            return;
        }

        if (!soldier.dead_meat) {
            UpdateControlActions(soldier_id, input);
        }

        if (client_state_->appearance.IsValid()) {
            world_.GetStateManager()->TransformSoldier(soldier_id, [&](auto& player) {
                if (player.appearance.headgear != client_state_->appearance.headgear) {
                    player.wear_helmet = client_state_->appearance.headgear != 0 ? 1 : 0;
                }
                if (player.appearance.cigar != client_state_->appearance.cigar) {
                    player.has_cigar = client_state_->appearance.cigar != 0 ? 5 : 0;
                }
                player.appearance = client_state_->appearance;
                player.ApplyTeamShirtColor();
            });
        }
        UpdatePlayerCamera(soldier, mouse_position);
        world_.GetStateManager()->ChangeSoldierMouseMapPosition(
          soldier_id, input_controller_.GetMouseMapPosition());
    }

private:
    void CenterCameraOn(const Soldier& soldier)
    {
        auto& camera = client_state_->camera;
        camera.position = { soldier.particle.position.x, -soldier.particle.position.y };
        camera.previous_position = camera.position;
    }

    void UpdateSpectatorCamera()
    {
        auto& camera = client_state_->camera;
        camera.previous_position = camera.position;
        if (input_controller_.IsUiCaptured()) {
            return;
        }
        if (!was_spectating_) {
            UseFreeSpectatorCamera();
        }
        if (followed_soldier_id_) {
            const auto& target = world_.GetSoldier(*followed_soldier_id_);
            if (!target.active || target.IsSpectator()) {
                CycleSpectatorTarget(true);
            }
        }

        const glm::vec2 window_size{ client_state_->input.window_width,
                                     client_state_->input.window_height };
        if (window_size.x <= 0.0F || window_size.y <= 0.0F) {
            return;
        }
        const auto& input = window_.GetPlatformInput();
        const glm::vec2 cursor{ input.GetX(), input.GetY() };
        client_state_->input.mouse_screen_position = cursor;
        const glm::vec2 cursor_fraction = cursor / window_size;
        if (followed_soldier_id_) {
            UpdateCamera(world_.GetSoldier(*followed_soldier_id_),
                         cursor_fraction *
                           glm::vec2(camera.view.GetWidth(), camera.view.GetHeight()),
                         DEFAULT_AIM_DISTANCE);
            return;
        }

        constexpr float DEAD_ZONE = 0.18F;
        constexpr float MAX_SPEED_PER_TICK = 12.0F;
        const glm::vec2 offset = cursor_fraction * 2.0F - 1.0F;
        const float distance = glm::length(offset);
        if (distance > DEAD_ZONE) {
            const float speed = (std::min(distance, 1.0F) - DEAD_ZONE) / (1.0F - DEAD_ZONE);
            camera.position += offset / distance * (speed * speed * MAX_SPEED_PER_TICK);
        }
    }

    void UpdateRecoil(const Soldier& soldier)
    {
        if (!soldier.IsAlive()) {
            recoil_initialized_ = false;
            return;
        }
        const auto slot = soldier.active_weapon;
        const auto current = soldier.GetActiveWeapon().GetState();
        auto& previous = recoil_weapons_.at(slot);
        if (recoil_initialized_ && previous.kind == current.kind &&
            previous.instance_id == current.instance_id &&
            previous.realistic == current.realistic &&
            IsSerialNumberNewer(current.shot_sequence, previous.shot_sequence)) {
            const auto aim_cursor = input_controller_.GetAimCursorPosition();
            const glm::vec2 scale(
              client_state_->input.window_width / client_state_->camera.view.GetWidth(),
              client_state_->input.window_height / client_state_->camera.view.GetHeight());
            const glm::vec2 player =
              (glm::vec2(client_state_->camera.view.GetWidth(),
                         client_state_->camera.view.GetHeight()) /
                 2.0F +
               glm::vec2(soldier.particle.position.x - client_state_->camera.position.x,
                         soldier.particle.position.y + client_state_->camera.position.y)) *
              scale;
            const glm::vec2 cursor(aim_cursor.x, client_state_->input.window_height - aim_cursor.y);
            const auto result = ApplyWeaponRecoil(soldier, player, cursor);
            input_controller_.SetAimCursorPosition(
              { result.x, client_state_->input.window_height - result.y });
        }
        if (!recoil_initialized_ || previous.kind != current.kind ||
            previous.instance_id != current.instance_id ||
            previous.realistic != current.realistic ||
            !IsSerialNumberOlder(current.shot_sequence, previous.shot_sequence)) {
            previous = current;
        }
        recoil_initialized_ = true;
    }

    void UpdateControlActions(std::uint8_t soldier_id, const PlatformInput& input)
    {
        const std::shared_ptr<StateManager>& state_manager = world_.GetStateManager();
        state_manager->ChangeSoldierControlActionState(
          soldier_id, ControlActionType::MoveLeft, input.Key(GLFW_KEY_A));
        state_manager->ChangeSoldierControlActionState(
          soldier_id, ControlActionType::MoveRight, input.Key(GLFW_KEY_D));
        state_manager->ChangeSoldierControlActionState(
          soldier_id, ControlActionType::Jump, input.Key(GLFW_KEY_W));
        state_manager->ChangeSoldierControlActionState(
          soldier_id, ControlActionType::Crouch, input.Key(GLFW_KEY_S));
        state_manager->ChangeSoldierControlActionState(
          soldier_id, ControlActionType::ChangeWeapon, input.Key(GLFW_KEY_Q));
        state_manager->ChangeSoldierControlActionState(
          soldier_id, ControlActionType::ThrowGrenade, input.Key(GLFW_KEY_E));
        state_manager->ChangeSoldierControlActionState(
          soldier_id, ControlActionType::DropWeapon, input.Key(GLFW_KEY_F));
        state_manager->ChangeSoldierControlActionState(
          soldier_id, ControlActionType::Prone, input.Key(GLFW_KEY_X));
        state_manager->ChangeSoldierControlActionState(
          soldier_id, ControlActionType::ThrowFlag, input.Key(GLFW_KEY_W) && input.Key(GLFW_KEY_S));
        state_manager->ChangeSoldierControlActionState(soldier_id,
                                                       ControlActionType::UseJets,
                                                       input.Button(GLFW_MOUSE_BUTTON_RIGHT) ||
                                                         input.Key(GLFW_KEY_K));
        // The left button belongs to the weapon menu while it is visible.
        const bool mouse_fire =
          input.Button(GLFW_MOUSE_BUTTON_LEFT) && !client_state_->weapon_menu.IsVisible();
        state_manager->ChangeSoldierControlActionState(
          soldier_id, ControlActionType::Fire, mouse_fire || input.Key(GLFW_KEY_I));

        state_manager->SoldierControlApply(
          soldier_id, [this](const Soldier& soldier, Control& control) {
              PlayerInput::UpdatePlayerSoldierControlCollisions(soldier, control, client_state_);
          });
    }

    void UpdatePlayerCamera(const Soldier& soldier, glm::vec2 mouse_position)
    {
        const auto& weapon = soldier.GetActiveWeapon();
        const auto body = soldier.body_animation->GetType();
        const bool scope_ready = weapon.GetWeaponParameters().kind == WeaponType::Barrett &&
                                 weapon.GetFireIntervalCount() == 0 && !weapon.IsReloading() &&
                                 (body == AnimationType::Prone || body == AnimationType::Aim);
        const auto aim_delta =
          glm::abs(glm::vec2(soldier.control.mouse_aim_x, soldier.control.mouse_aim_y) -
                   soldier.particle.position);
        if (scope_ready && (aim_delta.x >= 640.0F / 1.035F || aim_delta.y >= 480.0F / 1.035F)) {
            aim_distance_ =
              std::max(body == AnimationType::Prone ? 3.5F : 4.5F, aim_distance_ - 0.05F);
        } else {
            aim_distance_ = DEFAULT_AIM_DISTANCE;
        }
        UpdateCamera(soldier, mouse_position, aim_distance_);
    }

    void UpdateCamera(const Soldier& soldier, glm::vec2 mouse_position, float aim_distance)
    {
        auto& camera = client_state_->camera;
        const float width = camera.view.GetWidth();
        const float height = camera.view.GetHeight();
        const glm::vec2 position{ soldier.particle.position.x, -soldier.particle.position.y };
        if (camera.smooth) {
            const glm::vec2 mouse_offset{
                (mouse_position.x - width / 2.0F) / aim_distance * (2.0F * 640.0F / width - 1.0F),
                (mouse_position.y - height / 2.0F) / aim_distance,
            };
            camera.position += (position - camera.position) * 0.14F + mouse_offset;
        } else {
            camera.position = position + mouse_position - glm::vec2(width, height) * 0.5F;
        }
    }

    static constexpr float DEFAULT_AIM_DISTANCE = 7.0F;
    std::optional<std::uint8_t> followed_soldier_id_;
    bool was_spectating_ = false;
    bool recoil_initialized_{};
    std::array<WeaponState, 2> recoil_weapons_{};
    float aim_distance_{ DEFAULT_AIM_DISTANCE };
    IWorld& world_;
    Window& window_;
    std::shared_ptr<ClientState> client_state_;
    ApplicationInputController& input_controller_;
};
} // namespace Soldank
