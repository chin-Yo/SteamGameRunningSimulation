#include "library.h"

#include <shlobj.h>

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <map>
#include <set>
#include <sstream>

namespace simulation {
namespace fs = std::filesystem;

namespace {

constexpr AppId steamRedistributables = 228980;

std::wstring fromUtf8(std::string_view text) {
    if (text.empty()) return {};
    const auto n = static_cast<int>(text.size());
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), n, nullptr, 0);
    if (size <= 0) return {};
    std::wstring output(size, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), n, output.data(), size);
    return output;
}

std::string toUtf8(std::wstring_view text) {
    if (text.empty()) return {};
    const auto n = static_cast<int>(text.size());
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), n, nullptr, 0, nullptr, nullptr);
    if (size <= 0) return {};
    std::string output(size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), n, output.data(), size, nullptr, nullptr);
    return output;
}

std::string lower(std::string text) {
    for (char& c : text) {
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    }
    return text;
}

// Steam writes one quoted key/value pair per line in libraryfolders.vdf
// and appmanifest_*.acf. std::quoted decodes escaped quotes and backslashes.
template<class Visit>
void readPairs(const fs::path& file, Visit visit) {
    std::error_code ec;
    if (fs::file_size(file, ec) > 8 * 1024 * 1024 || ec) return;
    std::ifstream stream(file, std::ios::binary);
    std::string line, key, value;
    while (std::getline(stream, line)) {
        std::istringstream row(line);
        if ((row >> std::ws).peek() == '"' && row >> std::quoted(key) &&
            (row >> std::ws).peek() == '"' && row >> std::quoted(value)) {
            visit(lower(key), value);
        }
    }
}

template<class Visit>
bool forEachEntry(const fs::path& folder, Visit visit) {
    std::error_code ec;
    fs::directory_iterator it(folder, ec);
    if (ec) return false;
    for (; it != fs::directory_iterator(); it.increment(ec)) {
        if (ec) break;
        visit(*it);
    }
    return true;
}

Game readManifest(const fs::path& file, AppId expected) {
    Game game;
    bool installed = false;
    readPairs(file, [&](const std::string& key, const std::string& value) {
        if (key == "appid") game.id = parseAppId(value);
        if (key == "name") game.name = value;
        if (key == "stateflags") installed = (parseAppId(value) & 4u) != 0;
    });
    if (!installed || game.id != expected || fromUtf8(game.name).empty()) return {};
    return game;
}

void readArt(const fs::path& cache, Game& game) {
    const auto id = std::to_string(game.id);
    const auto folder = cache / id;
    std::string header;
    auto consider = [&](const fs::directory_entry& entry) {
        const auto name = lower(utf8(entry.path().filename()));
        if (!name.ends_with(".jpg")) return;
        const auto rel = utf8(entry.path().lexically_relative(cache));
        if (name == "library_hero.jpg") game.hero = rel;
        if (name == "header.jpg" || name.starts_with("library_header")) header = rel;
        if (name.size() == 44 && name.find_first_not_of("0123456789abcdef") == 40)
            game.icon = rel;
    };
    // Recent clients put localized artwork one level below the App ID.
    forEachEntry(folder, [&](const fs::directory_entry& entry) {
        std::error_code ec;
        if (entry.is_directory(ec) && !entry.is_symlink(ec))
            forEachEntry(entry.path(), consider);
        else
            consider(entry);
    });
    if (game.hero.empty()) {
        const auto legacy = id + "_library_hero.jpg";
        std::error_code ec;
        game.hero = fs::is_regular_file(cache / legacy, ec) ? legacy : header;
    }
    if (game.icon.empty()) game.icon = header;
}

} // namespace

std::string utf8(const fs::path& path) {
    return toUtf8(path.native());
}

AppId shortcutAppId(std::string_view url) {
    constexpr std::string_view prefixes[] = {"steam://rungameid/", "steam://run/"};
    const auto normalized = lower(std::string(url));
    for (const auto prefix : prefixes) {
        if (!normalized.starts_with(prefix)) continue;
        auto value = url.substr(prefix.size());
        if (value.ends_with('/')) value.remove_suffix(1);
        return parseAppId(value);
    }
    return 0;
}

bool matches(const Game& game, std::string_view search) {
    if (search.empty() || std::to_string(game.id).find(search) != std::string::npos) return true;
    const auto name = fromUtf8(game.name);
    const auto query = fromUtf8(search);
    return !query.empty() && FindStringOrdinal(FIND_FROMSTART, name.c_str(), -1,
                                               query.c_str(), -1, TRUE) >= 0;
}

Locations localPaths() {
    Locations paths;
    wchar_t root[32768]{};
    DWORD bytes = sizeof(root);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath",
                     RRF_RT_REG_SZ, nullptr, root, &bytes) == ERROR_SUCCESS ||
        RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Valve\\Steam", L"InstallPath",
                     RRF_RT_REG_SZ | RRF_SUBKEY_WOW6432KEY, nullptr, root, &bytes) == ERROR_SUCCESS)
        paths.steam = fs::path(root).lexically_normal();
    for (const auto& folder : {FOLDERID_Desktop, FOLDERID_PublicDesktop}) {
        PWSTR path = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(folder, 0, nullptr, &path)))
            paths.desktops.emplace_back(path);
        CoTaskMemFree(path);
    }
    return paths;
}

Library discover(const Locations& paths) {
    Library result;
    std::map<AppId, Game> byId;
    // The registry and libraryfolders.vdf often spell the same drive d: and D:.
    const auto before = [](const fs::path& a, const fs::path& b) {
        return _wcsicmp(a.c_str(), b.c_str()) < 0;
    };
    std::set<fs::path, decltype(before)> folders;
    if (!paths.steam.empty()) {
        folders.insert(paths.steam.lexically_normal());
        readPairs(paths.steam / "steamapps" / "libraryfolders.vdf",
                  [&](const std::string& key, const std::string& value) {
            if (key != "path" && key.find_first_not_of("0123456789") != std::string::npos)
                return;
            const fs::path path(fromUtf8(value));
            if (path.is_absolute()) folders.insert(path.lexically_normal());
        });
    }

    for (const auto& folder : folders) {
        bool opened = forEachEntry(folder / "steamapps", [&](const fs::directory_entry& entry) {
            const auto& file = entry.path();
            constexpr std::string_view prefix = "appmanifest_";
            const auto stem = lower(utf8(file.stem()));
            if (!stem.starts_with(prefix) || lower(utf8(file.extension())) != ".acf") return;
            const auto id = parseAppId(std::string_view(stem).substr(prefix.size()));
            if (!id || id == steamRedistributables) return;
            auto game = readManifest(file, id);
            if (game.id) byId.emplace(id, std::move(game));
        });
        if (opened) ++result.folders;
    }

    for (const auto& desktop : paths.desktops) {
        forEachEntry(desktop, [&](const fs::directory_entry& entry) {
            const auto& file = entry.path();
            if (lower(utf8(file.extension())) != ".url") return;
            wchar_t value[256]{};
            GetPrivateProfileStringW(L"InternetShortcut", L"URL", L"", value,
                                     static_cast<DWORD>(std::size(value)), file.c_str());
            const auto id = shortcutAppId(toUtf8(value));
            if (!id || id == steamRedistributables) return;
            ++result.shortcuts;
            byId.try_emplace(id, Game{id, utf8(file.stem()), {}, {}});
        });
    }

    for (auto& [id, game] : byId) {
        if (!paths.steam.empty()) readArt(paths.steam / "appcache" / "librarycache", game);
        result.games.push_back(std::move(game));
    }
    std::ranges::sort(result.games, [](const Game& a, const Game& b) {
        const auto byName = _stricmp(a.name.c_str(), b.name.c_str());
        return byName ? byName < 0 : a.id < b.id;
    });
    return result;
}

} // namespace simulation
