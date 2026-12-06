export module Shared.Networking.DeliveryMode;

import std;

export namespace Soldank
{
enum class DeliveryMode : std::uint8_t
{
    Unreliable,
    Reliable
};
} // namespace Soldank
