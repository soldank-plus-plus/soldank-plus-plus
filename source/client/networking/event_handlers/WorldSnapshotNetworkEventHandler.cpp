module;

#include <bitset>
#include <memory>
#include <optional>

export module Networking.WorldSnapshotNetworkEventHandler;

import ClientState;
import Networking.ItemStateNetworkEventHandler;
import Networking.SoldierStateNetworkEventHandler;
import Shared.Core.Entities.Item;
import Shared.Core.IWorld;
import Shared.Core.State.State;
import Shared.Core.Utility.SerialNumber;
import Shared.Networking.NetworkEvent;
import Shared.Networking.NetworkEventDispatcher;
import Shared.Networking.NetworkMessage;
import Shared.Networking.NetworkPackets;
import Shared.Networking.WorldSnapshot;

export namespace Soldank
{
class WorldSnapshotNetworkEventHandler final : public INetworkEventHandler
{
public:
    WorldSnapshotNetworkEventHandler(const std::shared_ptr<IWorld>& world,
                                     const std::shared_ptr<ClientState>& client_state)
        : world_(world)
        , client_state_(client_state)
        , soldiers_(world, client_state)
        , items_(world)
    {
    }

    bool ShouldHandleNetworkEvent(NetworkEvent event) const override
    {
        return event == NetworkEvent::WorldSnapshot;
    }

    std::optional<ParseError> ValidateNetworkMessage(const NetworkMessage& message) const override
    {
        return ValidateWorldSnapshot(message);
    }

    NetworkEventHandlerResult HandleNetworkMessage(unsigned int /*sender*/,
                                                   const NetworkMessage& message) override
    {
        auto decoded = DecodeWorldSnapshot(message);
        if (!decoded) {
            return NetworkEventHandlerResult::Failure;
        }
        auto& snapshot = *decoded;
        auto& latest_tick = client_state_->network.latest_world_snapshot_tick;
        if (latest_tick && !IsSerialNumberNewer(snapshot.server_tick, *latest_tick)) {
            return NetworkEventHandlerResult::Success;
        }

        std::bitset<MAX_SOLDIERS_COUNT> soldier_ids;
        for (const auto& soldier : snapshot.soldiers) {
            if (soldier.player_id >= soldier_ids.size() || soldier_ids.test(soldier.player_id)) {
                return NetworkEventHandlerResult::Failure;
            }
            soldier_ids.set(soldier.player_id);
        }
        std::bitset<MAX_ITEMS_COUNT> item_ids;
        for (const auto& item : snapshot.items) {
            if (item.id >= item_ids.size() || item_ids.test(item.id) || !item.active) {
                return NetworkEventHandlerResult::Failure;
            }
            item_ids.set(item.id);
        }

        auto state = world_->GetStateManager();
        latest_tick = snapshot.server_tick;
        client_state_->network.latest_world_snapshot_local_tick = state->GetGameTick();
        state->ForEachItem([&](const Item& item) {
            if (!item_ids.test(item.id)) {
                state->RemoveItem(item.id);
            }
        });
        auto result = NetworkEventHandlerResult::Success;
        for (auto& item : snapshot.items) {
            item.server_tick = snapshot.server_tick;
            if (items_.ApplyState(item) == NetworkEventHandlerResult::Failure) {
                result = NetworkEventHandlerResult::Failure;
            }
        }
        for (auto& soldier : snapshot.soldiers) {
            soldier.server_tick = snapshot.server_tick;
            if (soldiers_.ApplyState(soldier) == NetworkEventHandlerResult::Failure) {
                result = NetworkEventHandlerResult::Failure;
            }
        }
        return result;
    }

private:
    std::shared_ptr<IWorld> world_;
    std::shared_ptr<ClientState> client_state_;
    SoldierStateNetworkEventHandler soldiers_;
    ItemStateNetworkEventHandler items_;
};
} // namespace Soldank
