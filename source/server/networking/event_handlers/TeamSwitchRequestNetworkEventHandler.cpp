module;

#include <cstdint>

export module Networking.EventHandlers.TeamSwitchRequestNetworkEventHandler;

import Networking.IGameServer;
import Runtime.ServerCommandQueues;
import Shared.Core.GameModes.GameModeRuntime;
import Shared.Core.Simulation.SimulationCommands;
import Shared.Core.State.StateManager;
import Shared.Core.Types.TeamType;
import Shared.Networking.NetworkEvent;
import Shared.Networking.NetworkEventDispatcher;
import Shared.Networking.NetworkPackets;

export namespace Soldank
{
class TeamSwitchRequestNetworkEventHandler : public NetworkEventHandlerBase<TeamSwitchRequestPacket>
{
public:
    TeamSwitchRequestNetworkEventHandler(IGameServer& server,
                                         ServerCommandQueues& queues,
                                         const StateManager& state)
        : server_(server)
        , queues_(queues)
        , state_(state)
    {
    }

private:
    NetworkEvent GetTargetNetworkEvent() const override { return NetworkEvent::TeamSwitchRequest; }

    NetworkEventHandlerResult HandleNetworkMessageImpl(unsigned int connection,
                                                       TeamSwitchRequestPacket packet) override
    {
        const auto id = server_.GetSoldierIdFromConnectionId(connection);
        const auto* mode = state_.GetGameMode();
        if (id >= state_.GetSoldiersCount() ||
            !IsAvailableTeam(packet.team, mode ? mode->Settings().team_count : 0U)) {
            return NetworkEventHandlerResult::Failure;
        }

        const auto soldier_id = static_cast<std::uint8_t>(id);
        queues_.EnqueueSimulationCommand(SwitchTeamCommand{
          .soldier_id = soldier_id,
          .team = packet.team,
          .participant_generation = state_.GetParticipantGeneration(soldier_id),
        });
        return NetworkEventHandlerResult::Success;
    }

    IGameServer& server_;
    ServerCommandQueues& queues_;
    const StateManager& state_;
};
} // namespace Soldank
