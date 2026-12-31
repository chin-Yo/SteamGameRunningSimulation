#pragma once

#include "library.h"

#include <chrono>
#include <filesystem>
#include <map>
#include <vector>

namespace simulation {

enum class Phase { starting, running, stopping };

struct Session {
    DWORD pid;
    Phase phase;
    std::chrono::steady_clock::time_point since;
};

struct RunningGame {
    Game game;
    Session session;
};

struct Change {
    AppId id;
    std::string message;
    bool error;
};

std::filesystem::path workerPath();
bool steamRunning();

class Sessions {
public:
    explicit Sessions(std::filesystem::path worker = workerPath());
    ~Sessions();

    std::string start(AppId id);
    void stop(AppId id);
    void stopAll();
    std::vector<Change> poll();
    const Session* find(AppId id) const;
    std::vector<RunningGame> runningGames(const Library& library) const;
    size_t size() const { return processes_.size(); }

private:
    struct Process : Session {
        Handle process;
        Handle ready;
        Handle stop;
    };

    std::filesystem::path worker_;
    Handle job_;
    std::map<AppId, Process> processes_;
};

} // namespace simulation
