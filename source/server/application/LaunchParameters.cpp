module;

#include <charconv>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string_view>

export module Application.ServerLaunchParameters;

import Extern.Spdlog;

export namespace Soldank
{
std::optional<std::uint16_t> ParseServerPort(int argc, char* argv[])
{
    if (argc == 1) {
        return std::nullopt;
    }

    const std::string_view option(argv[1]);
    std::string_view value;
    if (argc == 3 && (option == "--port" || option == "-p")) {
        value = argv[2];
    } else if (argc == 2 && option.starts_with("--port=")) {
        value = option.substr(sizeof("--port=") - 1);
    } else {
        Spdlog::critical("Usage: server [--port PORT | -p PORT]");
        throw std::invalid_argument("Invalid server arguments");
    }

    std::uint16_t port = 0;
    const auto* end = value.data() + value.size();
    const auto [ptr, error] = std::from_chars(value.data(), end, port);
    if (error != std::errc{} || ptr != end || port == 0) {
        Spdlog::critical("Port must be an integer from 1 to 65535");
        throw std::invalid_argument("Invalid server port");
    }
    return port;
}
} // namespace Soldank
