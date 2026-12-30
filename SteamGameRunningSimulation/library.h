#pragma once

#include "protocol.h"

#include <filesystem>
#include <vector>

namespace simulation {

struct Game {
    AppId id = 0;
    std::string name;
    std::string icon; // Paths relative to Steam's appcache/librarycache.
    std::string hero;
};

struct Locations {
    std::filesystem::path steam;
    std::vector<std::filesystem::path> desktops;
};

struct Library {
    std::vector<Game> games;
    size_t folders = 0;
    size_t shortcuts = 0;
};

Locations localPaths();
Library discover(const Locations& paths);
std::string utf8(const std::filesystem::path& path);
AppId shortcutAppId(std::string_view url);
bool matches(const Game& game, std::string_view search);

} // namespace simulation
