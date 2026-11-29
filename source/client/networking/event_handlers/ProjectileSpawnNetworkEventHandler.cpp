module;

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>

export module Networking.ProjectileSpawnNetworkEventHandler;

import ClientState;
import Shared.Core.Entities.Bullet;
import Shared.Core.IWorld;
import Shared.Core.Physics.BulletPhysics;
import Shared.Core.Physics.Bullets.BulletEvents;
import Shared.Core.Physics.PhysicsEvents;
import Shared.Core.Types.BulletType;
import Shared.Core.Types.TeamType;
import Shared.Core.Types.WeaponType;
import Shared.Core.Utility.SerialNumber;
import Shared.Networking.NetworkEvent;
import Shared.Networking.NetworkEventDispatcher;
import Shared.Networking.NetworkPackets;
import Shared.Networking.ProtocolConversions;

export namespace Soldank
{
class ProjectileSpawnNetworkEventHandler final
    : public NetworkEventHandlerBase<ProjectileSpawnPacket>
{
public:
    ProjectileSpawnNetworkEventHandler(const std::shared_ptr<IWorld>& world,
                                       const std::shared_ptr<ClientState>& client_state)
        : world_(world)
        , client_state_(client_state)
    {
    }

private:
    NetworkEvent GetTargetNetworkEvent() const override { return NetworkEvent::ProjectileSpawn; }

    NetworkEventHandlerResult HandleNetworkMessageImpl(unsigned int /*sender*/,
                                                       ProjectileSpawnPacket packet) override
    {
        if (packet.projectile_id == 0 || packet.style < BulletType::Bullet ||
            packet.style > BulletType::M2Bullet || packet.weapon < WeaponType::DesertEagles ||
            packet.weapon > WeaponType::ThrownKnife || packet.team > TeamType::Spectator ||
            packet.timeout <= 0 || !std::isfinite(packet.position_x) ||
            !std::isfinite(packet.position_y) || !std::isfinite(packet.velocity_x) ||
            !std::isfinite(packet.velocity_y) || !std::isfinite(packet.hit_multiply) ||
            !std::isfinite(packet.push)) {
            return NetworkEventHandlerResult::Failure;
        }

        auto state = world_->GetStateManager();
        const auto event = ProtocolConversions::ToProjectileSpawnedEvent(packet);
        auto* bullet = state->CreateProjectile(event.bullet_params);
        if (!bullet) {
            return NetworkEventHandlerResult::Success;
        }
        world_->GetPhysicsEvents().projectile_event.Notify(
          MakeProjectileEvent(ProjectileEventKind::ProjectileSpawned, *bullet, packet.spawn_tick));
        const auto latest_tick = client_state_->network.latest_world_snapshot_tick;
        if (latest_tick && IsSerialNumberNewer(*latest_tick, packet.spawn_tick)) {
            // The spawn happened at the end of its tick. Replay only the elapsed motion.
            // Corrections and removal arrive on the same ordered channel as the spawn.
            const auto elapsed = SerialNumberForwardDistance(packet.spawn_tick, *latest_tick);
            const auto steps = std::min(elapsed, static_cast<std::uint32_t>(packet.timeout));
            for (std::uint32_t step = 0; step < steps; ++step) {
                BulletPhysics::AdvanceReplicatedProjectile(*bullet, *state);
            }
        }
        return NetworkEventHandlerResult::Success;
    }

    std::shared_ptr<IWorld> world_;
    std::shared_ptr<ClientState> client_state_;
};
} // namespace Soldank
