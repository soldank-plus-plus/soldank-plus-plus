module;

#include <string>
#include <cassert>
#include <cstdint>
#include <string_view>
#include <span>
#include <memory>

export module Networking.Connection;

import Networking.IConnection;
import Shared.Networking.ClientHello;

import Shared.Networking.NetworkEventDispatcher;
import Shared.Networking.NetworkMessage;
import Shared.Networking.DeliveryMode;

import Extern.GameNetworkingSockets;
import Extern.Spdlog;

export namespace Soldank
{
class Connection : public IConnection
{
public:
    Connection(GNS::ISteamNetworkingSockets* interface, GNS::HSteamNetConnection connection_handle)
        : interface_(interface)
        , connection_handle_(connection_handle)
    {
        std::string message = MakeClientHello("test name");
        SendBytes(message, DeliveryMode::Reliable);
    }

    void PollIncomingMessages(
      const std::shared_ptr<NetworkEventDispatcher>& network_event_dispatcher) final
    {
        while (true) {
            GNS::ISteamNetworkingMessage* p_incoming_msg = nullptr;
            int num_msgs =
              interface_->ReceiveMessagesOnConnection(connection_handle_, &p_incoming_msg, 1);
            if (num_msgs == 0) {
                return;
            }
            if (num_msgs < 0) {
                Spdlog::error("Error checking for messages");
                return;
            }

            std::span<const char> received_bytes{ static_cast<char*>(p_incoming_msg->m_pData),
                                                  static_cast<unsigned int>(
                                                    p_incoming_msg->m_cbSize) };

            RecordTraffic({ .received_bytes = received_bytes.size() });
            NetworkMessage received_message(received_bytes);
            ConnectionMetadata connection_metadata{ .connection_id = p_incoming_msg->m_conn,
                                                    .send_message_to_connection =
                                                      [](const NetworkMessage& /*message*/) {} };
            // We don't need this anymore.
            p_incoming_msg->Release();
            network_event_dispatcher->ProcessNetworkMessage(connection_metadata, received_message);
        }
    }

    void CloseConnection() final
    {
        interface_->CloseConnection(connection_handle_, 0, nullptr, false);
    }

    void AssertConnectionInfo(GNS::SteamNetConnectionStatusChangedCallback_t* connection_info) const
    {
        assert(connection_info->m_hConn == connection_handle_ ||
               connection_handle_ == GNS::HSteamNetConnection_Enum::Invalid);
    }

    void SendNetworkMessage(const NetworkMessage& network_message,
                            DeliveryMode delivery_mode = DeliveryMode::Unreliable) final
    {
        const auto data = network_message.GetData();
        SendBytes({ data.data(), data.size() }, delivery_mode);
    }

private:
    void SendBytes(std::string_view bytes, DeliveryMode delivery_mode)
    {
        const auto result = interface_->SendMessageToConnection(connection_handle_,
                                                                bytes.data(),
                                                                bytes.size(),
                                                                ToSendFlag(delivery_mode),
                                                                nullptr);
        if (result == GNS::EResult::OK) {
            RecordTraffic({ .sent_bytes = bytes.size() });
        }
    }

    static int ToSendFlag(DeliveryMode delivery_mode)
    {
        return delivery_mode == DeliveryMode::Reliable ? GNS::nSteamNetworkingSend::Reliable
                                                       : GNS::nSteamNetworkingSend::Unreliable;
    }

    GNS::ISteamNetworkingSockets* interface_;
    GNS::HSteamNetConnection connection_handle_;
};
} // namespace Soldank
