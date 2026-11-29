module;

#include <algorithm>
#include <cstdint>
#include <tuple>
#include <cstring>
#include <optional>
#include <span>
#include <type_traits>
#include <vector>

#include "core/utility/Expected.hpp"

export module Shared.Networking.WorldSnapshot;

import Shared.Core.State.State;
import Shared.Networking.NetworkEvent;
import Shared.Networking.NetworkMessage;
import Shared.Networking.NetworkPackets;

namespace Soldank
{
namespace
{
#pragma pack(push, 1)
struct SnapshotHeader
{
    std::uint32_t server_tick;
    std::uint16_t soldier_count;
    std::uint16_t item_count;
};
#pragma pack(pop)

template<typename Record>
void ReadRecords(std::span<const char>& data, std::size_t count, std::vector<Record>& records)
{
    static_assert(std::is_trivially_copyable_v<Record>);
    records.resize(count);
    const auto size = count * sizeof(Record);
    if (size != 0) {
        std::memcpy(records.data(), data.data(), size);
        data = data.subspan(size);
    }
}
} // namespace

export struct WorldSnapshot
{
    std::uint32_t server_tick{};
    std::vector<SoldierStatePacket> soldiers;
    std::vector<ItemStatePacket> items;
};

export NetworkMessage EncodeWorldSnapshot(const WorldSnapshot& snapshot)
{
    NetworkMessage message{ NetworkEvent::WorldSnapshot,
                            SnapshotHeader{ snapshot.server_tick,
                                            static_cast<std::uint16_t>(snapshot.soldiers.size()),
                                            static_cast<std::uint16_t>(snapshot.items.size()) } };
    for (const auto& soldier : snapshot.soldiers) {
        message.AppendBytes(soldier);
    }
    for (const auto& item : snapshot.items) {
        message.AppendBytes(item);
    }
    return message;
}

namespace
{
std::expected<SnapshotHeader, ParseError> ReadHeader(std::span<const char>& data)
{
    auto event = NetworkMessage::ParseData<NetworkEvent>(
      data.first(std::min(data.size(), sizeof(NetworkEvent))));
    if (!event) {
        return std::unexpected(event.error());
    }
    if (std::get<0>(*event) != NetworkEvent::WorldSnapshot) {
        return std::unexpected(ParseError::InvalidNetworkEvent);
    }
    constexpr auto HEADER_SIZE = sizeof(NetworkEvent) + sizeof(SnapshotHeader);
    if (data.size() < HEADER_SIZE) {
        return std::unexpected(ParseError::BufferTooSmall);
    }

    SnapshotHeader header{};
    std::memcpy(&header, data.data() + sizeof(NetworkEvent), sizeof(header));
    data = data.subspan(HEADER_SIZE);

    if (header.soldier_count > MAX_SOLDIERS_COUNT || header.item_count > MAX_ITEMS_COUNT) {
        return std::unexpected(ParseError::InvalidSnapshotCounts);
    }

    const auto payload_size = header.soldier_count * sizeof(SoldierStatePacket) +
                              header.item_count * sizeof(ItemStatePacket);
    if (data.size() < payload_size) {
        return std::unexpected(ParseError::BufferTooSmall);
    }
    if (data.size() > payload_size) {
        return std::unexpected(ParseError::BufferTooBig);
    }

    return header;
}
} // namespace

export std::optional<ParseError> ValidateWorldSnapshot(const NetworkMessage& message)
{
    auto data = message.GetData();
    const auto header = ReadHeader(data);
    if (!header) {
        return header.error();
    }
    return std::nullopt;
}

export std::expected<WorldSnapshot, ParseError> DecodeWorldSnapshot(const NetworkMessage& message)
{
    auto data = message.GetData();
    const auto header_or_error = ReadHeader(data);
    if (!header_or_error) {
        return std::unexpected(header_or_error.error());
    }

    const auto& header = *header_or_error;
    WorldSnapshot snapshot;
    snapshot.server_tick = header.server_tick;
    ReadRecords(data, header.soldier_count, snapshot.soldiers);
    ReadRecords(data, header.item_count, snapshot.items);
    return snapshot;
}
} // namespace Soldank
