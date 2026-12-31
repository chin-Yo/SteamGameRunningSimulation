#include "library.h"
#include "sessions.h"

#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <thread>

using namespace simulation;
using namespace std::chrono_literals;
namespace fs = std::filesystem;

#define CHECK(cond) do { if (!(cond)) throw std::runtime_error(#cond); } while (false)

namespace {

void write(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream out(file, std::ios::binary);
    CHECK(out << text);
}

void testLibrary(const fs::path& root) {
    CHECK(parseAppId("0") == 0);
    CHECK(parseAppId("-1") == 0);
    CHECK(parseAppId("4294967296") == 0);
    CHECK(parseAppId(" 100") == 0);
    CHECK(parseAppId("4294967295") == 4294967295u);
    CHECK(shortcutAppId("steam://rungameid/123") == 123);
    CHECK(shortcutAppId("STEAM://RUN/123/") == 123);
    CHECK(!shortcutAppId("https://example.com/id/123"));
    CHECK(!shortcutAppId("steam://rungameid/123 --bad"));
    CHECK(!shortcutAppId("steam://rungameid/123/path"));

    const auto steam = root / "Steam";
    const auto other = root / L"第二个 Steam 库";
    const auto desktop = root / L"桌面";
    auto acf = [](int id, const std::string& name, int flags = 4) {
        return "\"AppState\"\r\n{\r\n \"appid\" \"" + std::to_string(id) +
               "\"\r\n\"name\" \"" + name + "\"\r\n\"StateFlags\" \"" +
               std::to_string(flags) + "\"\r\n}\r\n";
    };
    std::ostringstream vdf;
    vdf << "\"libraryfolders\"\n{\n\"0\" " << std::quoted(utf8(root / "STEAM"))
        << "\n\"1\"\n{\n\"path\" " << std::quoted(utf8(other))
        << "\n}\n}\n";
    write(steam / "steamapps/libraryfolders.vdf", vdf.str());
    write(steam / "steamapps/appmanifest_10.acf", acf(10, "Local"));
    write(steam / "steamapps/appmanifest_228980.acf", acf(228980, "Shared"));
    write(steam / "steamapps/appmanifest_66.acf", acf(66, "Uninstalled", 1));
    write(steam / "steamapps/appmanifest_71.acf", acf(72, "Wrong ID"));
    write(steam / "steamapps/appmanifest_73.acf", acf(73, "Bad UTF-8 \xff"));
    write(other / "steamapps/appmanifest_20.acf", acf(20, "Game \\\"测试\\\"", 6));
    write(steam / "appcache/librarycache/20/hash/library_hero.jpg", "");
    write(desktop / "Duplicate.url", "[InternetShortcut]\r\nURL=steam://rungameid/10\r\n");
    write(desktop / L"测试联机.URL", "[InternetShortcut]\nURL=steam://run/30\n");
    write(desktop / "Other.url", "[InternetShortcut]\nURL=https://example.com/id/99\n");
    write(desktop / "Empty.url", "");

    const auto library = discover({steam, {desktop}});
    CHECK(library.folders == 2);
    CHECK(library.shortcuts == 2);
    CHECK(library.games.size() == 3);
    const auto& game = library.games[0];
    CHECK(game.id == 20 && game.name == "Game \"测试\"");
    CHECK(matches(game, "测试") && matches(game, "gaMe") && matches(game, "20"));
    CHECK(!matches(game, "missing"));
    CHECK(!game.hero.empty());
    CHECK(library.games[1].name == "Local");
    CHECK(library.games[2].name == "测试联机");
    CHECK(discover({{}, {desktop}}).games.size() == 2);
    CHECK(discover({}).games.empty());
}

template<class Done>
void waitFor(Sessions& sessions, Done done) {
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    do {
        for (const auto& change : sessions.poll()) {
            if (change.error) throw std::runtime_error(change.message);
        }
        if (done()) return;
        std::this_thread::sleep_for(10ms);
    } while (std::chrono::steady_clock::now() < deadline);
    throw std::runtime_error("Worker timed out");
}

void expectRejected(Sessions& sessions, AppId id, const std::string& reason) {
    CHECK(sessions.start(id).empty());
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    do {
        const auto changes = sessions.poll();
        if (!changes.empty()) {
            CHECK(changes.size() == 1);
            const auto& change = changes.front();
            CHECK(change.error && change.id == id);
            CHECK(change.message.find(reason) != std::string::npos);
            CHECK(!sessions.find(id));
            return;
        }
        std::this_thread::sleep_for(10ms);
    } while (std::chrono::steady_clock::now() < deadline);
    throw std::runtime_error("Expected a worker error");
}

void testSessions(const fs::path& fake) {
    const Library library{{{20, "测试游戏", "20/icon.jpg", {}},
                           {10, "Game Ten", {}, {}}, {30, "Inactive", {}, {}}}};
    Sessions missing(fake.parent_path() / "missing.exe");
    CHECK(!missing.start(10).empty() && !missing.size());
    Sessions sessions(fake);
    CHECK(!sessions.start(0).empty());
    CHECK(sessions.start(10).empty());
    CHECK(sessions.start(20).empty());
    CHECK(!sessions.start(10).empty());
    CHECK(sessions.size() == 2);
    CHECK(sessions.runningGames(library).empty()); // Still starting until polled.
    auto running = [&](AppId id) {
        const auto* state = sessions.find(id);
        return state && state->phase == Phase::running;
    };
    waitFor(sessions, [&] { return running(10) && running(20); });
    CHECK(sessions.find(10)->pid != sessions.find(20)->pid);
    const auto snapshot = sessions.runningGames(library);
    CHECK(snapshot.size() == 2);
    CHECK(snapshot[0].game.name == "测试游戏" && snapshot[0].game.icon == "20/icon.jpg");
    CHECK(snapshot[0].session.pid == sessions.find(20)->pid);
    CHECK(snapshot[1].game.id == 10 && snapshot[1].session.since == sessions.find(10)->since);
    CHECK(!fs::exists(fake.parent_path() / "steam_appid.txt"));
    Sessions anotherWindow(fake);
    expectRejected(anotherWindow, 20, "另一个窗口");
    CHECK(running(20));

    sessions.stop(10);
    CHECK(sessions.runningGames(library).size() == 1);
    waitFor(sessions, [&] { return !sessions.find(10); });
    CHECK(running(20));
    CHECK(sessions.start(10).empty());
    waitFor(sessions, [&] { return running(10); });
    sessions.stopAll();
    waitFor(sessions, [&] { return sessions.size() == 0; });
    CHECK(sessions.runningGames(library).empty());

    expectRejected(sessions, 403, "无法连接 Steam");
    expectRejected(sessions, 404, "App ID");
    expectRejected(sessions, 405, "安装");

    Handle process;
    {
        Sessions temporary(fake);
        CHECK(temporary.start(406).empty());
        process.reset(OpenProcess(SYNCHRONIZE, FALSE, temporary.find(406)->pid));
        CHECK(process);
    }
    CHECK(WaitForSingleObject(process.get(), 2000) == WAIT_OBJECT_0);
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    try {
        CHECK(argc == 1 || argc == 2);
        const auto root = fs::current_path() / (L"模拟测试 " + std::to_wstring(GetCurrentProcessId()));
        CHECK(fs::create_directory(root));
        if (argc == 1) {
            testLibrary(root);
        } else {
            const auto fake = root / L"SimulatedEntity.exe";
            fs::copy_file(argv[1], fake);
            testSessions(fake);
        }
        fs::remove_all(root);
        std::cout << "All tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Failed: " << error.what() << '\n';
        return 1;
    }
}
