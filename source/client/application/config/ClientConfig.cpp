module;

#include <array>
#include <charconv>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

export module Application.ClientConfig;

import Application.LaunchParameters;
import Application.WindowBackendAdapter;
import Extern.TomlPlusPlus;

namespace Soldank
{
namespace
{
constexpr auto CONFIG_PATH = "client.toml";
constexpr auto UPDATE_DIRECTORY = "client.toml.update";

constexpr std::array WINDOW_MODES{
    std::pair{ "fullscreen", WindowSizeMode::Fullscreen },
    std::pair{ "borderless", WindowSizeMode::BorderlessFullscreen },
    std::pair{ "windowed", WindowSizeMode::Windowed },
};

Toml::Table DefaultSettings()
{
    const ParsedLaunchParameters defaults;
    return Toml::Table{
        { "max-fps", defaults.fps_limit },
        { "window-width", defaults.window_width },
        { "window-height", defaults.window_height },
        { "window-mode",
          defaults.window_size_mode == WindowSizeMode::Windowed ? "windowed" : "fullscreen" },
        { "debug-ui", defaults.is_debug_ui_enabled },
        { "debug-draw", defaults.debug_draw },
    };
}

Toml::Table ReadConfigFile()
{
    if (!std::filesystem::exists(CONFIG_PATH)) {
        return {};
    }
    return Toml::ParseFile(CONFIG_PATH);
}

WindowSizeMode ParseWindowMode(std::string_view value)
{
    for (const auto& [name, mode] : WINDOW_MODES) {
        if (value == name) {
            return mode;
        }
    }
    throw std::invalid_argument("window-mode must be fullscreen, borderless, or windowed");
}

int ValidateInteger(std::string_view name, std::int64_t value)
{
    const int minimum = name == "max-fps" ? 0 : 1;
    if (value < minimum || value > std::numeric_limits<int>::max()) {
        throw std::invalid_argument(std::string{ name } + " must be an integer from " +
                                    std::to_string(minimum) + " to " +
                                    std::to_string(std::numeric_limits<int>::max()));
    }
    return static_cast<int>(value);
}

Toml::Table EffectiveSettings(const Toml::Table& stored)
{
    Toml::Table settings = DefaultSettings();
    for (const auto& [key, default_value] : DefaultSettings()) {
        const auto name = key.str();
        const auto* value = stored.get(name);
        if (value == nullptr) {
            continue;
        }
        if (value->type() != default_value.type()) {
            throw std::invalid_argument("Invalid type for setting '" + std::string{ name } + "'");
        }
        if (value->is_integer()) {
            ValidateInteger(name, *value->value_exact<std::int64_t>());
        } else if (value->is_string()) {
            ParseWindowMode(*value->value_exact<std::string_view>());
        }
        settings.insert_or_assign(name, *value);
    }
    return settings;
}

void AssignSetting(Toml::Table& stored,
                   std::string_view name,
                   const Toml::Node& default_value,
                   std::string_view text)
{
    if (default_value.is_integer()) {
        std::int64_t value = 0;
        const auto* end = text.data() + text.size();
        const auto result = std::from_chars(text.data(), end, value);
        if (result.ec != std::errc{} || result.ptr != end) {
            throw std::invalid_argument(std::string{ name } + " requires an integer");
        }
        stored.insert_or_assign(name, ValidateInteger(name, value));
    } else if (default_value.is_boolean()) {
        if (text != "true" && text != "false") {
            throw std::invalid_argument(std::string{ name } + " requires true or false");
        }
        stored.insert_or_assign(name, text == "true");
    } else {
        ParseWindowMode(text);
        stored.insert_or_assign(name, text);
    }
}

void PrintValue(const Toml::Node& value)
{
    if (const auto integer = value.value_exact<std::int64_t>()) {
        std::cout << *integer;
    } else if (const auto boolean = value.value_exact<bool>()) {
        std::cout << (*boolean ? "true" : "false");
    } else {
        std::cout << *value.value_exact<std::string_view>();
    }
}

class ConfigUpdate
{
public:
    ConfigUpdate()
    {
        if (!std::filesystem::create_directory(UPDATE_DIRECTORY)) {
            throw std::runtime_error("Client configuration update directory already exists");
        }
    }

    ConfigUpdate(const ConfigUpdate&) = delete;
    ConfigUpdate& operator=(const ConfigUpdate&) = delete;

    ~ConfigUpdate()
    {
        std::error_code error;
        std::filesystem::remove(std::filesystem::path{ UPDATE_DIRECTORY } / CONFIG_PATH, error);
        std::filesystem::remove(UPDATE_DIRECTORY, error);
    }

    void Save(const Toml::Table& stored) const
    {
        const auto temporary_path = std::filesystem::path{ UPDATE_DIRECTORY } / CONFIG_PATH;
        std::ofstream file(temporary_path);
        file << Toml::Format(stored) << '\n';
        file.close();
        if (!file) {
            throw std::runtime_error("Could not write client configuration");
        }
        std::filesystem::rename(temporary_path, CONFIG_PATH);
    }
};
} // namespace

export ParsedLaunchParameters LoadClientConfig()
{
    if (!std::filesystem::exists(CONFIG_PATH)) {
        const ConfigUpdate update;
        if (!std::filesystem::exists(CONFIG_PATH)) {
            update.Save(DefaultSettings());
        }
    }

    const auto settings = EffectiveSettings(ReadConfigFile());
    ParsedLaunchParameters defaults;
    defaults.fps_limit = static_cast<int>(*settings["max-fps"].value_exact<std::int64_t>());
    defaults.window_width = static_cast<int>(*settings["window-width"].value_exact<std::int64_t>());
    defaults.window_height =
      static_cast<int>(*settings["window-height"].value_exact<std::int64_t>());
    defaults.window_size_mode =
      ParseWindowMode(*settings["window-mode"].value_exact<std::string_view>());
    defaults.debug_draw = *settings["debug-draw"].value_exact<bool>();
    defaults.is_debug_ui_enabled = *settings["debug-ui"].value_exact<bool>();
    return defaults;
}

export std::optional<int> RunClientConfigCommand(int argc, const char* argv[])
{
    if (argc < 2) {
        return std::nullopt;
    }
    const std::string_view command = argv[1];
    if (command != "config" && command != "print-config") {
        return std::nullopt;
    }

    try {
        if (command == "config") {
            if (argc != 3 && argc != 4) {
                throw std::invalid_argument("Usage: client config <name> [value]");
            }
            const std::string_view name = argv[2];
            const auto defaults = DefaultSettings();
            const auto* default_value = defaults.get(name);
            if (default_value == nullptr) {
                throw std::invalid_argument("Unknown client setting '" + std::string{ name } + "'");
            }
            if (argc == 4) {
                const ConfigUpdate update;
                auto stored = ReadConfigFile();
                AssignSetting(stored, name, *default_value, argv[3]);
                update.Save(stored);
            } else {
                const auto settings = EffectiveSettings(ReadConfigFile());
                PrintValue(*settings.get(name));
                std::cout << '\n';
            }
        } else {
            const bool json = argc == 3 && std::string_view{ argv[2] } == "--json";
            if (argc != 2 && !json) {
                throw std::invalid_argument("Usage: client print-config [--json]");
            }
            const auto settings = EffectiveSettings(ReadConfigFile());
            if (json) {
                std::cout << Toml::FormatJson(settings) << '\n';
            } else {
                for (const auto& [key, value] : settings) {
                    std::cout << key.str() << " = ";
                    PrintValue(value);
                    std::cout << '\n';
                }
            }
        }
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << "Client configuration error: " << exception.what() << '\n';
        return 1;
    }
}
} // namespace Soldank
