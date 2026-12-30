module;

#include "spdlog/spdlog.h"

#include <algorithm>
#include <random>
#include <ranges>
#include <memory>
#include <stdexcept>
#include <tuple>
#include <functional>
#include <utility>
#include <optional>
#include <vector>

export module Shared.Core.World;

import Extern.Glm;

import Shared.Core.IWorld;
import Shared.Core.GameModes.WorldGameModeAdapter;
import Shared.Core.GameModes.GameModeRuntime;
import Shared.Core.WorldEvents;
import Shared.Core.Physics.BulletPhysics;
import Shared.Core.Physics.Bullets.BulletEvents;
import Shared.Core.Physics.ItemPhysics;
import Shared.Core.Physics.SoldierPhysics;
import Shared.Core.Physics.Weapons.WeaponPhysics;
import Shared.Core.Physics.SoldierSkeletonPhysics;
import Shared.Core.State.StateManager;
import Shared.Core.State.State;
import Shared.Core.Entities.Bullet;
import Shared.Core.Entities.Soldier;
import Shared.Core.Physics.PhysicsEvents;
import Shared.Core.Physics.Constants;
import Shared.Core.Loop.FixedTimestepRunner;
import Shared.Core.Loop.PlatformFixedTimestepLoop;
import Shared.Core.Simulation.PlayerInputApplication;
import Shared.Core.Simulation.SimulationCommands;
import Shared.Core.Simulation.SimulationEvents;
import Shared.Core.Simulation.WorldTick;

import Shared.Core.Animations;
import Shared.Core.Animations.SoldierEmotes;
import Shared.Core.Animations.States;

import Shared.Core.Map.PMSEnums;
import Shared.Core.Physics.Particles;
import Shared.Core.State.Control;
import Shared.Core.Entities.WeaponParametersFactory;
import Shared.Core.Types.WeaponType;
import Shared.Core.Types.TeamType;
import Shared.Core.Utility.VisitHelper;

export namespace Soldank
{
class World final : public IWorld
{
public:
    World()

        : physics_events_(std::make_unique<PhysicsEvents>())
        , world_events_(std::make_unique<WorldEvents>())
        , fps_limit_(0)
    {
        animation_data_manager_.LoadAllAnimationDatas();
        state_manager_ = std::make_shared<StateManager>(animation_data_manager_);
    }

    void RunLoop() final
    {
        FixedTimestepRunner fixed_timestep_runner;
        PlatformFixedTimestepLoop platform_loop;
        FixedTimestepCallbacks callbacks{
            .should_continue =
              [&]() {
                  if (should_stop_game_loop_callback_) {
                      return !should_stop_game_loop_callback_();
                  }
                  return true;
              },
            .before_frame =
              [&]() {
                  if (pre_game_loop_iteration_callback_) {
                      pre_game_loop_iteration_callback_();
                  }
              },
            .should_tick = [&]() { return !state_manager_->IsGamePaused(); },
            .tick =
              [&](double /*delta_time*/) {
                  if (pre_world_update_callback_) {
                      pre_world_update_callback_();
                  }
                  const std::vector<PlayerInputCommand> player_inputs;
                  const std::vector<SimulationCommand> commands;
                  const WorldTickInput input{
                      .tick = state_manager_->GetGameTick(),
                      .player_inputs = player_inputs,
                      .commands = commands,
                  };
                  static_cast<void>(Tick(input));
              },
            .after_tick =
              [&](unsigned int next_game_tick) {
                  if (post_world_update_callback_) {
                      post_world_update_callback_(*state_manager_);
                  }
                  state_manager_->SetGameTick(next_game_tick);
              },
            .render =
              [&](double frame_percent, int last_fps) {
                  if (post_game_loop_iteration_callback_) {
                      post_game_loop_iteration_callback_(*state_manager_, frame_percent, last_fps);
                  }
              },
            .report_stats =
              [](int frame_count_since_last_fps_check, int world_updates) {
                  spdlog::info("{} ms/frame",
                               1000.0 / static_cast<double>(frame_count_since_last_fps_check));
                  spdlog::info("FPS: {}", frame_count_since_last_fps_check);
                  spdlog::info("World updates: {}", world_updates);
              },
        };

        platform_loop.Run(fixed_timestep_runner, callbacks, [&]() { return fps_limit_; });
    }

    WorldTickResult Tick(const WorldTickInput& input) final
    {
        pending_simulation_events_.clear();
        if (state_manager_->IsGamePaused()) {
            return {};
        }
        state_manager_->SetGameTick(input.tick);

        for (const auto& player_input : input.player_inputs) {
            ApplyPlayerInputCommand(*state_manager_, player_input);
        }

        for (const auto& command : input.commands) {
            ApplySimulationCommand(command);
        }

        Update(1.0 / 60.0);

        return WorldTickResult{ .events = std::move(pending_simulation_events_) };
    }

    void Update(double /*delta_time*/) final
    {
        mode_adapter_.BeginTick(*state_manager_, [this](std::uint8_t id) { SpawnSoldier(id); });
        if (const auto* mode = state_manager_->GetGameMode();
            mode && state_manager_->HasAuthoritativeProjectiles() && !mode->Settings().sandbox &&
            mode->GetState().phase != MatchPhase::Running) {
            // Survival winners celebrate while gameplay remains frozen between rounds.
            state_manager_->TransformSoldiers([&](Soldier& soldier) {
                if (soldier.IsAlive() && soldier.idle_random == static_cast<std::int8_t>(Emote::Victory)) {
                    if (soldier.body_animation->GetFrame() == soldier.body_animation->GetFramesCount()) {
                        SoldierEmotes::Finish(soldier, animation_data_manager_);
                    } else {
                        soldier.body_animation->DoAnimation();
                        soldier.legs_animation->DoAnimation();
                    }
                    RepositionSoldierSkeletonParts(soldier);
                }
                world_events_->after_soldier_updates.Notify(soldier, state_manager_->GetGameTick());
            });
            mode_adapter_.EndTick(*state_manager_);
            return;
        }
        // TODO: move this somewhere else
        static float gravity = 0.06F;

        std::vector<BulletParams> bullet_emitter;
        std::vector<std::uint8_t> living_soldiers;
        state_manager_->ForEachSoldier([&](const Soldier& soldier) {
            if (!soldier.dead_meat) {
                living_soldiers.push_back(soldier.id);
            }
        });
        state_manager_->UpdateWeaponMapItems();

        state_manager_->TransformSoldiers([&](auto& soldier) {
            soldier.RecordPosition(state_manager_->GetGameTick());
            bool should_update_current_soldier = true;
            if (pre_soldier_update_callback_) {
                should_update_current_soldier = pre_soldier_update_callback_(soldier);
            }

            if (should_update_current_soldier && !soldier.IsSpectator() &&
                mode_adapter_.CanSimulate(*state_manager_, soldier.id)) {
                state_manager_->UpdateSpawnLoadout(soldier);
                soldier.ApplyProjectilePushes(state_manager_->GetGameTick());
                SoldierPhysics::Update(*state_manager_,
                                       soldier,
                                       *physics_events_,
                                       animation_data_manager_,
                                       bullet_emitter,
                                       gravity);
                if (soldier.dead_meat) {
                    soldier.ticks_to_respawn--;
                    if (soldier.ticks_to_respawn <= 0 &&
                        mode_adapter_.CanRespawn(*state_manager_, soldier.id)) {
                        SpawnSoldier(soldier.id);
                    }
                }
            }
        });

        // Only a live world tick commits predicted projectiles.
        for (const auto& params : bullet_emitter) {
            state_manager_->EnqueueNewProjectile(params);
        }

        state_manager_->TransformBullets([&](auto& bullet) {
            BulletPhysics::UpdateBullet(
              *physics_events_, bullet, state_manager_->GetMap(), *state_manager_);
        });

        for (const auto& emitted_params : state_manager_->GetBulletEmitter()) {
            const auto bullet_params = state_manager_->PrepareProjectile(emitted_params);
            bool should_spawn_projectile = true;
            if (pre_projectile_spawn_callback_) {
                should_spawn_projectile = pre_projectile_spawn_callback_(bullet_params);
            }

            if (should_spawn_projectile && state_manager_->CreateProjectile(bullet_params) &&
                !bullet_params.predicted) {
                pending_simulation_events_.push_back(ProjectileSpawnedEvent{
                  .bullet_params = bullet_params,
                });
            }
        }

        state_manager_->TransformItems(
          [&](auto& item) { ItemPhysics::Update(*state_manager_, item, *physics_events_); });

        state_manager_->ClearBulletEmitter();
        for (const auto soldier_id : living_soldiers) {
            if (state_manager_->GetSoldier(soldier_id).dead_meat) {
                KillSoldier(soldier_id);
            }
        }
        mode_adapter_.EndTick(*state_manager_);
        if (const auto* mode = state_manager_->GetGameMode();
            mode && state_manager_->HasAuthoritativeProjectiles() && mode->Settings().rounds.enabled &&
            mode->GetState().phase == MatchPhase::RoundEnding) {
            state_manager_->TransformSoldiers([&](Soldier& soldier) {
                if (soldier.IsAlive() && !soldier.IsSpectator()) {
                    SoldierEmotes::CelebrateRound(soldier, animation_data_manager_);
                }
            });
        }
        // Publish only after all authoritative actions (including queued spawns) are committed.
        const auto projectile_events = state_manager_->GetProjectileEvents();
        state_manager_->ClearProjectileEvents();
        if (state_manager_->HasAuthoritativeProjectiles()) {
            for (const auto& event : projectile_events) {
                physics_events_->projectile_event.Notify(event);
            }
        }
        state_manager_->ForEachSoldier([&](const Soldier& soldier) {
            world_events_->after_soldier_updates.Notify(soldier, state_manager_->GetGameTick());
        });
        state_manager_->ForEachItem([&](const auto& item) {
            world_events_->after_item_updates.Notify(item, state_manager_->GetGameTick());
        });
    }

    void UpdateSoldier(unsigned int soldier_id) final
    {
        static float gravity = 0.06F;
        std::vector<BulletParams> bullet_emitter;

        state_manager_->TransformSoldier(soldier_id, [&](Soldier& soldier) {
            soldier.RecordPosition(state_manager_->GetGameTick());
            state_manager_->UpdateSpawnLoadout(soldier);
            soldier.ApplyProjectilePushes(state_manager_->GetGameTick());
            SoldierPhysics::Update(*state_manager_,
                                   soldier,
                                   *physics_events_,
                                   animation_data_manager_,
                                   bullet_emitter,
                                   gravity);
        });
        if (state_manager_->HasAuthoritativeProjectiles() &&
            state_manager_->GetSoldier(soldier_id).dead_meat &&
            !state_manager_->GetSoldier(soldier_id).death_committed) {
            KillSoldier(soldier_id);
        }
        world_events_->after_soldier_updates.Notify(state_manager_->GetSoldier(soldier_id),
                                                    state_manager_->GetGameTick());
    }

    const std::shared_ptr<StateManager>& GetStateManager() const final { return state_manager_; }

    const Soldier& GetSoldier(unsigned int soldier_id) const final
    {
        return state_manager_->GetSoldier(soldier_id);
    }

    PhysicsEvents& GetPhysicsEvents() final { return *physics_events_; }

    WorldEvents& GetWorldEvents() final { return *world_events_; }

    std::shared_ptr<const AnimationData> GetAnimationData(
      AnimationType animation_type) const override
    {
        return animation_data_manager_.Get(animation_type);
    }

    std::shared_ptr<AnimationState> GetBodyAnimationState(AnimationType animation_type) const final
    {
        return SoldierPhysics::CreateBodyAnimationState(animation_type, animation_data_manager_);
    }

    std::shared_ptr<AnimationState> GetLegsAnimationState(AnimationType animation_type) const final
    {
        return SoldierPhysics::CreateLegsAnimationState(animation_type, animation_data_manager_);
    }

    const Soldier& CreateSoldier(std::optional<unsigned int> force_soldier_id = std::nullopt) final
    {
        return state_manager_->CreateSoldier(force_soldier_id);
    }

    glm::vec2 SpawnSoldier(unsigned int soldier_id,
                           std::optional<glm::vec2> spawn_position = std::nullopt) final
    {
        auto initial_soldier_position = state_manager_->SpawnSoldier(soldier_id, spawn_position);
        state_manager_->TransformSoldier(soldier_id, [&](Soldier& soldier) {
            soldier.body_animation = GetBodyAnimationState(AnimationType::Stand);
            soldier.legs_animation = GetLegsAnimationState(AnimationType::Stand);
            soldier.control = {};
            soldier.stance = PhysicsConstants::STANCE_STAND;
            soldier.on_ground = false;
            soldier.on_ground_permanent = false;
            soldier.on_ground_for_law = false;
            soldier.on_ground_last_frame = false;
            soldier.particle.SetVelocity({});
            soldier.particle.SetForce({});
            RepositionSoldierSkeletonParts(soldier);
        });
        world_events_->after_soldier_spawns.Notify(state_manager_->GetSoldier(soldier_id));
        pending_simulation_events_.push_back(SoldierSpawnedEvent{
          .soldier_id = static_cast<std::uint8_t>(soldier_id),
          .position = initial_soldier_position,
        });
        return initial_soldier_position;
    }

    void SwitchSoldierTeam(std::uint8_t soldier_id, TeamType team) final
    {
        const auto* mode = state_manager_->GetGameMode();
        const auto team_count = mode ? mode->Settings().team_count : 0U;
        if (!state_manager_->HasAuthoritativeProjectiles() ||
            soldier_id >= state_manager_->GetSoldiersCount() ||
            !IsAvailableTeam(team, team_count)) {
            return;
        }

        auto& soldier = state_manager_->GetSoldier(soldier_id);
        if (!soldier.active || soldier.team == team) {
            return;
        }
        if (team != TeamType::Spectator && team_count > 0 && !mode->Settings().sandbox &&
            !std::ranges::any_of(state_manager_->GetConstMap().GetSpawnPoints(),
                                 [team](const auto& spawn) {
                                     return spawn.active && static_cast<unsigned int>(spawn.type) ==
                                                              static_cast<unsigned int>(team);
                                 })) {
            return;
        }

        soldier.SetTeam(team);
        mode_adapter_.RecordTeamSwitch(soldier_id, team);
        if (team == TeamType::Spectator ||
            (mode && mode->Settings().respawn.kind == RespawnKind::RoundOnly)) {
            state_manager_->DespawnSoldier(soldier_id);
            return;
        }
        SpawnSoldier(soldier_id);
    }

    void KillSoldier(unsigned int soldier_id) final
    {
        state_manager_->TransformSoldier(soldier_id, [&](Soldier& soldier) {
            if (soldier.death_committed) {
                return;
            }
            soldier.death_committed = true;
            if (!soldier.dead_meat || soldier.health > 0.0F) {
                soldier.health = 0;
            }
            soldier.dead_meat = true;
            auto fact = state_manager_->TakeLethalHit(soldier.id)
                          .value_or(KillFact{
                            .victim = soldier.id,
                            .killer = std::nullopt,
                            .victim_team = soldier.team,
                          });
            if (auto* mode = state_manager_->GetGameMode();
                mode && state_manager_->HasAuthoritativeProjectiles()) {
                const auto view = mode_adapter_.View(*state_manager_);
                mode->OnKill(fact, view);
                if ((soldier.emote.cues & static_cast<std::uint32_t>(EmoteCue::MercyFire)) != 0) {
                    mode->PenalizeAnimatedSuicide(soldier.id);
                }
                soldier.ticks_to_respawn = static_cast<int>(mode->RespawnDelay(view));
            } else {
                soldier.ticks_to_respawn = 180;
            }
            state_manager_->ReleaseSoldierFlags(soldier.id);
            WeaponPhysics::ThrowWeapon(*state_manager_, soldier);
            world_events_->soldier_died.Notify(soldier);
            if (soldier.has_cigar == 10)
                soldier.has_cigar = 0;
            pending_simulation_events_.push_back(SoldierKilledEvent{
              .soldier_id = static_cast<std::uint8_t>(soldier_id),
            });
        });
    }

    void HitSoldier(unsigned int soldier_id, float damage) final
    {
        state_manager_->TransformSoldier(soldier_id,
                                         [damage](Soldier& soldier) { soldier.health -= damage; });
    }

    void UpdateWeaponChoices(unsigned int soldier_id,
                             WeaponType primary_weapon_type,
                             WeaponType secondary_weapon_type) final
    {
        state_manager_->TransformSoldier(
          soldier_id, [primary_weapon_type, secondary_weapon_type](Soldier& soldier) {
              soldier.weapon_choices[0] = primary_weapon_type;
              soldier.weapon_choices[1] = secondary_weapon_type;
          });
    }

    void SetShouldStopGameLoopCallback(TShouldStopGameLoopCallback callback) final
    {
        should_stop_game_loop_callback_ = std::move(callback);
    }

    void SetPreGameLoopIterationCallback(TPreGameLoopIterationCallback callback) final
    {
        pre_game_loop_iteration_callback_ = std::move(callback);
    }

    void SetPreWorldUpdateCallback(TPreWorldUpdateCallback callback) final
    {
        pre_world_update_callback_ = std::move(callback);
    }

    void SetPostWorldUpdateCallback(TPostWorldUpdateCallback callback) final
    {
        post_world_update_callback_ = std::move(callback);
    }

    void SetPostGameLoopIterationCallback(TPostGameLoopIterationCallback callback) final
    {
        post_game_loop_iteration_callback_ = std::move(callback);
    }

    void SetPreSoldierUpdateCallback(TPreSoldierUpdateCallback callback) final
    {
        pre_soldier_update_callback_ = std::move(callback);
    }

    void SetPreProjectileSpawnCallback(TPreProjectileSpawnCallback callback) final
    {
        pre_projectile_spawn_callback_ = std::move(callback);
    }

    void SetFPSLimit(int new_fps_limit) final { fps_limit_ = new_fps_limit; }

private:
    void ApplySimulationCommand(const SimulationCommand& command)
    {
        std::visit(
          VisitOverload{
            [&](const SpawnSoldierCommand& spawn_command) {
                SpawnSoldier(spawn_command.soldier_id, spawn_command.spawn_position);
            },
            [&](const KillSoldierCommand& kill_command) { KillSoldier(kill_command.soldier_id); },
            [&](const SwitchTeamCommand& command) {
                if (state_manager_->GetParticipantGeneration(command.soldier_id) ==
                    command.participant_generation) {
                    SwitchSoldierTeam(command.soldier_id, command.team);
                }
            },
            [&](const EmoteCommand& command) {
                state_manager_->TransformSoldier(command.soldier_id, [&](Soldier& soldier) {
                    SoldierEmotes::Request(soldier, command.emote);
                });
            },
            [&](const RemoveSoldierCommand& remove_command) {
                state_manager_->RemoveSoldier(remove_command.soldier_id);
            },
            [&](const SetWeaponChoiceCommand& weapon_choice_command) {
                UpdateWeaponChoices(weapon_choice_command.soldier_id,
                                    weapon_choice_command.primary_weapon_type,
                                    weapon_choice_command.secondary_weapon_type);
            },
          },
          command);
    }

    WorldGameModeAdapter mode_adapter_;
    std::shared_ptr<StateManager> state_manager_;
    std::unique_ptr<PhysicsEvents> physics_events_;
    std::unique_ptr<WorldEvents> world_events_;

    TShouldStopGameLoopCallback should_stop_game_loop_callback_;
    TPreGameLoopIterationCallback pre_game_loop_iteration_callback_;
    TPreWorldUpdateCallback pre_world_update_callback_;
    TPostWorldUpdateCallback post_world_update_callback_;
    TPostGameLoopIterationCallback post_game_loop_iteration_callback_;

    TPreSoldierUpdateCallback pre_soldier_update_callback_;
    TPreProjectileSpawnCallback pre_projectile_spawn_callback_;

    AnimationDataManager animation_data_manager_;

    int fps_limit_;
    std::vector<SimulationEvent> pending_simulation_events_;
};

} // namespace Soldank
