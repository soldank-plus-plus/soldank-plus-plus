module;

#include "spdlog/spdlog.h"

#include <utility>
#include <cstdint>
#include <vector>
#include <memory>
#include <array>
#include <deque>
#include <optional>
#include <algorithm>
#include <cmath>

export module Shared.Core.Entities.Soldier;

import Extern.Glm;

import Shared.Core.Physics.Particles;
import Shared.Core.Entities.WeaponParametersFactory;
import Shared.Core.Types.WeaponType;
import Shared.Core.Animations.States;
import Shared.Core.Animations;
export import Shared.Core.Animations.EmoteTypes;
import Shared.Core.State.Control;
import Shared.Core.Entities.Weapon;
import Shared.Core.Entities.Bullet;
import Shared.Core.Types.TeamType;
import Shared.Core.Map.Polygons.PolygonBackgroundState;
import Shared.Core.Physics.Polygons.PolygonContact;

const float GRAV = 0.06F;

export namespace Soldank
{
enum class HairStyle : std::uint8_t
{
    None,
    Dreadlocks,
    Punk,
    MrT,
    Normal,
};

struct SoldierAppearance
{
    HairStyle hair_style{ HairStyle::Normal };
    std::uint8_t headgear{}; // 0 = none, 1 = helmet, 2 = cap
    std::uint8_t chain{};    // 0 = none, 1 = silver, 2 = gold
    std::uint8_t cigar{};
    glm::vec4 shirt{ 0.2F, 0.3F, 0.2F, 1.0F };
    glm::vec4 pants{ 0.15F, 0.2F, 0.15F, 1.0F };
    glm::vec4 hair{ 0.2F, 0.12F, 0.06F, 1.0F };
    glm::vec4 skin{ 230.0F / 255.0F, 180.0F / 255.0F, 120.0F / 255.0F, 1.0F };
    glm::vec4 jet{ 1.0F, 0.75F, 0.3F, 1.0F };

    bool IsValid() const
    {
        if (hair_style > HairStyle::Normal || headgear > 2 || chain > 2 || cigar > 1) {
            return false;
        }
        for (const auto& color : { shirt, pants, hair, skin, jet }) {
            for (int component = 0; component < 4; ++component) {
                if (!std::isfinite(color[component]) || color[component] < 0.0F ||
                    color[component] > 1.0F) {
                    return false;
                }
            }
        }
        return true;
    }
};

struct Soldier
{
    SoldierAppearance appearance{};
    PolygonBackgroundState polygon_background{};
    bool background_touched{};
    std::vector<PolygonContact> polygon_contacts;
    std::uint32_t life_sequence{};
    DeathSeverity death_severity{};
    bool death_committed{};
    Soldier() = default;
    Soldier(std::uint8_t soldier_id,
            const AnimationDataManager& animation_data_manager,
            std::shared_ptr<ParticleSystem> skeleton,
            const std::vector<Weapon>& initial_weapons)
        : id(soldier_id)
        , num(1)
        , visible(1)
        , direction(1)
        , old_direction(1)
        , health(150.0)
        , alpha(255.0)
        , has_cigar(1)
        , collider_distance(255)
        , skeleton(std::move(skeleton))
        , legs_animation(std::make_shared<LegsStandAnimationState>(animation_data_manager))
        , body_animation(std::make_shared<BodyStandAnimationState>(animation_data_manager))
        , control()
        , weapons{ initial_weapons }
        , weapon_choices{ WeaponType::DesertEagles, WeaponType::Knife }
        , particle(false,
                   { 0.0F, 0.0F },
                   { 0.0F, 0.0F },
                   glm::vec2(0.0F, 0.0F),
                   glm::vec2(0.0F, 0.0F),
                   1.0F,
                   1.0F,
                   GRAV,
                   0.99,
                   0.0F)
    {
    }

    void SetDefaultValues()
    {
        appearance = {};
        projectile_pushes.clear();
        projectile_push_history.clear();
        latest_authoritative_tick.reset();
        projectile_input_sequence.reset();
        projectile_input_ordinal = 0;
        position_history.clear();
        active = false;
        dead_meat = true;
        weapon_choices = { WeaponType::DesertEagles, WeaponType::Knife };
        can_change_loadout = false;
        active_weapon = 0;
        style = 0;
        num = 1;
        visible = 1;
        on_ground = false;
        on_ground_for_law = false;
        on_ground_last_frame = false;
        on_ground_permanent = false;
        direction = 1;
        old_direction = 1;
        health = 150.0;
        alpha = 255.0;
        jets_count = 0;
        jets_count_prev = 0;
        wear_helmet = 0;
        has_cigar = 1;
        vest = 0.0;
        idle_time = DEFAULT_IDLE_TICKS;
        idle_random = -1;
        emote = {};
        stance = 0;
        on_fire = 0;
        polygon_background = {};
        polygon_contacts.clear();
        background_touched = false;
        death_committed = false;
        death_severity = DeathSeverity::Normal;
        is_holding_flags = false;
        collider_distance = 255;
        half_dead = false;
        is_shooting = false;
        has_authoritative_health_snapshot = false;
        hit_spray = 0;
        mounted_weapon = -1;
        combat_bonus = CombatBonus::None;
        bonus_ticks = 0;
    }

    void ApplyTeamShirtColor()
    {
        // OpenSoldat TPlayer.ApplyShirtColorFromTeam (ARGB).
        switch (team) {
            case TeamType::Alpha:
                appearance.shirt = { 210.0F / 255.0F, 15.0F / 255.0F, 5.0F / 255.0F, 1.0F };
                break;
            case TeamType::Bravo:
                appearance.shirt = { 21.0F / 255.0F, 31.0F / 255.0F, 217.0F / 255.0F, 1.0F };
                break;
            case TeamType::Charlie:
                appearance.shirt = { 210.0F / 255.0F, 210.0F / 255.0F, 5.0F / 255.0F, 1.0F };
                break;
            case TeamType::Delta:
                appearance.shirt = { 5.0F / 255.0F, 210.0F / 255.0F, 5.0F / 255.0F, 1.0F };
                break;
            default:
                break;
        }
    }
    void SetTeam(TeamType new_team)
    {
        team = new_team;
        ApplyTeamShirtColor();
    }
    TeamType GetTeam() const { return team; }
    bool IsSpectator() const { return team == TeamType::Spectator; }
    bool IsInSameTeam(const Soldier& other) const
    {
        return team != TeamType::None && team == other.team;
    }
    bool IsAlive() const { return active && !dead_meat; }
    bool IsRagdoll() const { return dead_meat; }

    void SetCeaseFireCounter(std::int16_t new_cease_fire_counter)
    {
        cease_fire_counter = new_cease_fire_counter;
    }
    std::int16_t GetCeaseFireCounter() const { return cease_fire_counter; }
    bool CanReceiveCombatImpact() const
    {
        return active && !IsSpectator() && cease_fire_counter < 0;
    }

    void AddBink(std::uint16_t bink)
    {
        if (bink == 0) {
            return;
        }
        const float accumulated = hit_spray;
        const auto reduction = std::lround(accumulated * accumulated /
                                           ((10.0F * static_cast<float>(bink)) + accumulated));
        hit_spray =
          static_cast<std::uint16_t>(std::clamp<long>(hit_spray + bink - reduction, 0, 65535));
    }

    void SetPingTicks(std::uint16_t new_ping_ticks) { ping_ticks = new_ping_ticks; }
    std::uint16_t GetPingTicks() const { return ping_ticks; }

    struct HistoricalPosition
    {
        unsigned int tick;
        glm::vec2 position;
    };

    void RecordPosition(unsigned int tick)
    {
        while (!position_history.empty() && position_history.back().tick >= tick) {
            position_history.pop_back();
        }
        position_history.push_back({ tick, particle.position });
        if (position_history.size() > 125) {
            position_history.pop_front();
        }
    }

    glm::vec2 GetHistoricalPosition(unsigned int tick) const
    {
        for (auto sample = position_history.rbegin(); sample != position_history.rend(); ++sample) {
            if (sample->tick <= tick) {
                return sample->position;
            }
        }
        return position_history.empty() ? particle.position : position_history.front().position;
    }

    std::deque<HistoricalPosition> position_history;

    struct ProjectilePush
    {
        unsigned int tick;
        glm::vec2 impulse;
    };

    void ScheduleProjectilePush(unsigned int tick, unsigned int owner_ping, glm::vec2 impulse)
    {
        const unsigned int delay = std::min(125U, ping_ticks / 2U + owner_ping + 1U);
        AddProjectilePush(tick + delay, impulse);
    }

    void AddProjectilePush(unsigned int tick, glm::vec2 impulse)
    {
        projectile_pushes.push_back({ tick, impulse });
        projectile_push_history.push_back({ tick, impulse });
    }

    void RestoreProjectilePushesAfterTick(unsigned int tick)
    {
        projectile_pushes.clear();
        for (const auto& push : projectile_push_history) {
            if (push.tick > tick) {
                projectile_pushes.push_back(push);
            }
        }
    }

    void ApplyProjectilePushes(unsigned int tick)
    {
        for (const auto& push : projectile_pushes) {
            if (push.tick <= tick) {
                particle.SetVelocity(particle.GetVelocity() + push.impulse);
            }
        }
        std::erase_if(projectile_pushes, [tick](const auto& push) { return push.tick <= tick; });
        std::erase_if(projectile_push_history, [tick](const auto& push) {
            return tick > push.tick && tick - push.tick > 125;
        });
    }

    std::vector<ProjectilePush> projectile_pushes;
    std::vector<ProjectilePush> projectile_push_history;
    std::optional<unsigned int> latest_authoritative_tick;

    Weapon& GetActiveWeapon() { return weapons.at(active_weapon); }
    const Weapon& GetActiveWeapon() const { return weapons.at(active_weapon); }

    std::uint8_t id{};

    glm::vec2 mouse{};
    float game_width{};
    float game_height{};

    bool active{};
    bool dead_meat{ true };
    TeamType team{ TeamType::None };
    std::int16_t cease_fire_counter{ -1 };
    std::uint16_t ping_ticks{};
    std::uint8_t style{};
    std::uint32_t num{};
    std::uint8_t visible{};
    bool on_ground{};
    bool on_ground_for_law{};
    bool on_ground_last_frame{};
    bool on_ground_permanent{};
    std::int8_t direction{};
    std::int8_t old_direction{};
    float health{};
    std::uint8_t alpha{};
    std::int32_t jets_count{};
    std::int32_t jets_count_prev{};
    std::uint8_t wear_helmet{};
    std::uint8_t has_cigar{};
    float vest{};
    std::int32_t idle_time{ DEFAULT_IDLE_TICKS };
    std::int8_t idle_random{ -1 };
    EmoteProgress emote{};
    std::uint8_t stance{};
    std::uint8_t on_fire{};
    std::uint8_t collider_distance{};
    bool half_dead{};
    std::shared_ptr<ParticleSystem> skeleton;
    std::shared_ptr<AnimationState> legs_animation;
    std::shared_ptr<AnimationState> body_animation;
    void SetProjectileInputSequence(std::optional<std::uint32_t> sequence)
    {
        if (projectile_input_sequence != sequence) {
            projectile_input_sequence = sequence;
            projectile_input_ordinal = 0;
        }
    }

    std::optional<std::uint32_t> projectile_input_sequence;
    std::uint32_t projectile_input_ordinal{};
    Control control{};
    std::uint32_t weapon_generation{};
    std::uint8_t active_weapon{};
    std::vector<Weapon> weapons;
    std::array<WeaponType, 2> weapon_choices{};
    // True from a spawn until the soldier moves or acts. New choices are equipped at once.
    bool can_change_loadout{};
    std::uint8_t fired{};
    Particle particle;
    CombatBonus combat_bonus{ CombatBonus::None };
    std::uint16_t bonus_ticks{};
    std::int16_t mounted_weapon{ -1 };
    bool has_authoritative_health_snapshot{};
    bool is_shooting{};
    std::uint16_t hit_spray{};
    bool is_holding_flags{};

    int ticks_to_respawn{};

    bool grenade_can_throw{};
};

class SoldierSnapshot
{
public:
    SoldierSnapshot(const Soldier& soldier)
        : emote_(soldier.emote)
        , idle_time_(soldier.idle_time)
        , idle_random_(soldier.idle_random)
        , has_cigar_(soldier.has_cigar)
        , wear_helmet_(soldier.wear_helmet)
        , polygon_background_(soldier.polygon_background)
        , carrying_flag_(soldier.is_holding_flags)
        , life_sequence_(soldier.life_sequence)
        , body_animation_type_(soldier.body_animation->GetType())
        , legs_animation_type_(soldier.legs_animation->GetType())
        , body_animation_frame_(soldier.body_animation->GetFrame())
        , legs_animation_frame_(soldier.legs_animation->GetFrame())
        , body_animation_speed_(soldier.body_animation->GetSpeed())
        , legs_animation_speed_(soldier.legs_animation->GetSpeed())
        , body_animation_count_(soldier.body_animation->GetCount())
        , legs_animation_count_(soldier.legs_animation->GetCount())
        , on_ground_(soldier.on_ground)
        , on_ground_for_law_(soldier.on_ground_for_law)
        , on_ground_last_frame_(soldier.on_ground_last_frame)
        , on_ground_permanent_(soldier.on_ground_permanent)
        , direction_(soldier.direction)
        , old_direction_(soldier.old_direction)
        , control_(soldier.control)
        , position_(soldier.particle.position)
        , old_position_(soldier.particle.old_position)
        , jets_count_(soldier.jets_count)
        , jets_count_prev_(soldier.jets_count_prev)
        , stance_(soldier.stance)
        , velocity_(soldier.particle.GetVelocity())
        , force_(soldier.particle.GetForce())
        , grenade_can_throw_(soldier.grenade_can_throw)
        , active_weapon_(soldier.active_weapon)
        , weapon_generation_(soldier.weapon_generation)
        , can_change_loadout_(soldier.can_change_loadout)
        , hit_spray_(soldier.hit_spray)
        , mounted_weapon_(soldier.mounted_weapon)
        , combat_bonus_(soldier.combat_bonus)
        , bonus_ticks_(soldier.bonus_ticks)
    {
        for (const auto& weapon : soldier.weapons) {
            weapons_.push_back(weapon.GetState());
        }
    }

    const EmoteProgress& GetEmote() const { return emote_; }
    std::int32_t GetIdleTime() const { return idle_time_; }
    std::int8_t GetIdleRandom() const { return idle_random_; }
    std::uint8_t GetCigar() const { return has_cigar_; }
    std::uint8_t GetHelmet() const { return wear_helmet_; }
    const PolygonBackgroundState& GetPolygonBackground() const { return polygon_background_; }
    bool IsCarryingFlag() const { return carrying_flag_; }
    std::uint32_t GetLifeSequence() const { return life_sequence_; }
    AnimationType GetBodyAnimationType() const { return body_animation_type_; }
    AnimationType GetLegsAnimationType() const { return legs_animation_type_; }
    std::uint32_t GetBodyAnimationFrame() const { return body_animation_frame_; }
    std::uint32_t GetLegsAnimationFrame() const { return legs_animation_frame_; }
    std::int32_t GetBodyAnimationSpeed() const { return body_animation_speed_; }
    std::int32_t GetLegsAnimationSpeed() const { return legs_animation_speed_; }
    std::int32_t GetBodyAnimationCount() const { return body_animation_count_; }
    std::int32_t GetLegsAnimationCount() const { return legs_animation_count_; }
    const glm::vec2& GetPosition() const { return position_; }
    const glm::vec2& GetOldPosition() const { return old_position_; }
    const glm::vec2& GetVelocity() const { return velocity_; }
    const glm::vec2& GetForce() const { return force_; }
    bool IsOnGround() const { return on_ground_; }
    bool IsOnGroundForLaw() const { return on_ground_for_law_; }
    bool WasOnGroundLastFrame() const { return on_ground_last_frame_; }
    bool IsOnGroundPermanent() const { return on_ground_permanent_; }
    std::int8_t GetDirection() const { return direction_; }
    std::int8_t GetOldDirection() const { return old_direction_; }
    std::uint8_t GetStance() const { return stance_; }
    std::int32_t GetJetsCount() const { return jets_count_; }
    std::int32_t GetPreviousJetsCount() const { return jets_count_prev_; }
    bool IsUsingJets() const { return control_.jets; }
    const Control& GetControl() const { return control_; }
    bool CanThrowGrenade() const { return grenade_can_throw_; }
    CombatBonus GetCombatBonus() const { return combat_bonus_; }
    std::uint16_t GetBonusTicks() const { return bonus_ticks_; }
    std::int16_t GetMountedWeapon() const { return mounted_weapon_; }
    std::uint16_t GetHitSpray() const { return hit_spray_; }
    std::uint32_t GetWeaponGeneration() const { return weapon_generation_; }
    bool CanChangeLoadout() const { return can_change_loadout_; }
    std::uint8_t GetActiveWeapon() const { return active_weapon_; }
    const std::vector<WeaponState>& GetWeapons() const { return weapons_; }

    void CompareAndLog(const Soldier& other_soldier)
    {
        if (body_animation_type_ != other_soldier.body_animation->GetType()) {
            spdlog::debug("body_animation type difference: {} != {}",
                          std::to_underlying(body_animation_type_),
                          std::to_underlying(other_soldier.body_animation->GetType()));
        }
        if (legs_animation_type_ != other_soldier.legs_animation->GetType()) {
            spdlog::debug("legs_animation type difference: {} != {}",
                          std::to_underlying(legs_animation_type_),
                          std::to_underlying(other_soldier.legs_animation->GetType()));
        }

        if (body_animation_frame_ != other_soldier.body_animation->GetFrame()) {
            spdlog::debug("body_animation_frame difference: {} != {}",
                          body_animation_frame_,
                          other_soldier.body_animation->GetFrame());
        }
        if (legs_animation_frame_ != other_soldier.legs_animation->GetFrame()) {
            spdlog::debug("legs_animation_frame difference: {} != {}",
                          legs_animation_frame_,
                          other_soldier.legs_animation->GetFrame());
        }

        if (body_animation_speed_ != other_soldier.body_animation->GetSpeed()) {
            spdlog::debug("body_animation_speed difference: {} != {}",
                          body_animation_speed_,
                          other_soldier.body_animation->GetSpeed());
        }
        if (legs_animation_speed_ != other_soldier.legs_animation->GetSpeed()) {
            spdlog::debug("legs_animation_speed difference: {} != {}",
                          legs_animation_speed_,
                          other_soldier.legs_animation->GetSpeed());
        }

        if (body_animation_count_ != other_soldier.body_animation->GetCount()) {
            spdlog::debug("body_animation_count difference: {} != {}",
                          body_animation_count_,
                          other_soldier.body_animation->GetCount());
        }
        if (legs_animation_count_ != other_soldier.legs_animation->GetCount()) {
            spdlog::debug("legs_animation_count difference: {} != {}",
                          legs_animation_count_,
                          other_soldier.legs_animation->GetCount());
        }

        if (on_ground_ != other_soldier.on_ground) {
            spdlog::debug("on_ground difference: {} != {}", on_ground_, other_soldier.on_ground);
        }

        if (control_.jets != other_soldier.control.jets) {
            spdlog::debug(
              "control.jets difference: {} != {}", control_.jets, other_soldier.control.jets);
        }
        if (control_.left != other_soldier.control.left) {
            spdlog::debug(
              "control.left difference: {} != {}", control_.left, other_soldier.control.left);
        }
        if (control_.right != other_soldier.control.right) {
            spdlog::debug(
              "control.right difference: {} != {}", control_.right, other_soldier.control.right);
        }
        if (control_.down != other_soldier.control.down) {
            spdlog::debug(
              "control.down difference: {} != {}", control_.down, other_soldier.control.down);
        }
        if (control_.up != other_soldier.control.up) {
            spdlog::debug("control.up difference: {} != {}", control_.up, other_soldier.control.up);
        }
        if (control_.prone != other_soldier.control.prone) {
            spdlog::debug(
              "control.prone difference: {} != {}", control_.prone, other_soldier.control.prone);
        }

        if ((std::abs(position_.x - other_soldier.particle.position.x) > 0.001F) ||
            (std::abs(position_.y - other_soldier.particle.position.y) > 0.001F)) {
            spdlog::debug("position difference: ({}, {}) != ({}, {})",
                          position_.x,
                          position_.y,
                          other_soldier.particle.position.x,
                          other_soldier.particle.position.y);
        }
        if ((std::abs(old_position_.x - other_soldier.particle.old_position.x) > 0.001F) ||
            (std::abs(old_position_.y - other_soldier.particle.old_position.y) > 0.001F)) {
            spdlog::debug("old_position difference: ({}, {}) != ({}, {})",
                          old_position_.x,
                          old_position_.y,
                          other_soldier.particle.old_position.x,
                          other_soldier.particle.old_position.y);
        }

        if (jets_count_ != other_soldier.jets_count) {
            spdlog::debug("jets_count difference: {} != {}", jets_count_, other_soldier.jets_count);
        }
        if (jets_count_prev_ != other_soldier.jets_count_prev) {
            spdlog::debug("jets_count_prev difference: {} != {}",
                          jets_count_prev_,
                          other_soldier.jets_count_prev);
        }

        if (stance_ != other_soldier.stance) {
            spdlog::debug("stance difference: {} != {}", stance_, other_soldier.stance);
        }

        if ((std::abs(velocity_.x - other_soldier.particle.GetVelocity().x) > 0.001F) ||
            (std::abs(velocity_.y - other_soldier.particle.GetVelocity().y) > 0.001F)) {
            spdlog::debug("velocity difference: ({}, {}) != ({}, {})",
                          velocity_.x,
                          velocity_.y,
                          other_soldier.particle.GetVelocity().x,
                          other_soldier.particle.GetVelocity().y);
        }

        if ((std::abs(force_.x - other_soldier.particle.GetForce().x) > 0.001F) ||
            (std::abs(force_.y - other_soldier.particle.GetForce().y) > 0.001F)) {
            spdlog::debug("velocity difference: ({}, {}) != ({}, {})",
                          force_.x,
                          force_.y,
                          other_soldier.particle.GetForce().x,
                          other_soldier.particle.GetForce().y);
        }
    }

private:
    EmoteProgress emote_;
    std::int32_t idle_time_;
    std::int8_t idle_random_;
    std::uint8_t has_cigar_;
    std::uint8_t wear_helmet_;
    PolygonBackgroundState polygon_background_{};
    bool carrying_flag_{};
    std::uint32_t life_sequence_{};
    AnimationType body_animation_type_;
    AnimationType legs_animation_type_;

    std::uint32_t body_animation_frame_;
    std::uint32_t legs_animation_frame_;

    std::int32_t body_animation_speed_;
    std::int32_t legs_animation_speed_;

    std::int32_t body_animation_count_;
    std::int32_t legs_animation_count_;

    bool on_ground_;
    bool on_ground_for_law_;
    bool on_ground_last_frame_;
    bool on_ground_permanent_;

    std::int8_t direction_;
    std::int8_t old_direction_;

    Control control_;

    glm::vec2 position_;
    glm::vec2 old_position_;

    std::int32_t jets_count_;
    std::int32_t jets_count_prev_;

    std::uint8_t stance_;

    glm::vec2 velocity_;
    glm::vec2 force_;

    bool grenade_can_throw_;
    std::uint8_t active_weapon_;
    std::uint32_t weapon_generation_;
    bool can_change_loadout_{};
    std::uint16_t hit_spray_;
    std::int16_t mounted_weapon_;
    CombatBonus combat_bonus_;
    std::uint16_t bonus_ticks_;
    std::vector<WeaponState> weapons_;
};
} // namespace Soldank
