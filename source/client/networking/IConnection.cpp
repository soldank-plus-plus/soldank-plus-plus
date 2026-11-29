module;

#include <chrono>
#include <cstdint>
#include <deque>
#include <memory>

export module Networking.IConnection;

import Shared.Networking.NetworkEventDispatcher;
import Shared.Networking.NetworkMessage;
import Shared.Networking.DeliveryMode;

export namespace Soldank
{
struct NetworkTraffic
{
    std::uint64_t sent_bytes = 0;
    std::uint64_t received_bytes = 0;
};

class IConnection
{
public:
    virtual ~IConnection() = default;

    virtual void PollIncomingMessages(
      const std::shared_ptr<NetworkEventDispatcher>& network_event_dispatcher) = 0;

    virtual void CloseConnection() = 0;
    virtual bool HasDisconnected() const { return false; }

    virtual void SendNetworkMessage(const NetworkMessage& network_message,
                                    DeliveryMode delivery_mode = DeliveryMode::Unreliable) = 0;

    NetworkTraffic GetTrafficLastSecond()
    {
        PruneTraffic(Clock::now());
        return traffic_;
    }

protected:
    void RecordTraffic(NetworkTraffic bytes)
    {
        const auto now = Clock::now();
        PruneTraffic(now);
        samples_.push_back({ now, bytes });
        traffic_.sent_bytes += bytes.sent_bytes;
        traffic_.received_bytes += bytes.received_bytes;
    }

private:
    using Clock = std::chrono::steady_clock;

    struct TrafficSample
    {
        Clock::time_point time;
        NetworkTraffic bytes;
    };

    void PruneTraffic(Clock::time_point now)
    {
        const auto cutoff = now - std::chrono::seconds(1);
        while (!samples_.empty() && samples_.front().time <= cutoff) {
            traffic_.sent_bytes -= samples_.front().bytes.sent_bytes;
            traffic_.received_bytes -= samples_.front().bytes.received_bytes;
            samples_.pop_front();
        }
    }

    std::deque<TrafficSample> samples_;
    NetworkTraffic traffic_;
};
} // namespace Soldank
