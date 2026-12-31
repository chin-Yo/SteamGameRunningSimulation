#include "sessions.h"

#include <utility>

namespace simulation {
namespace {

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

std::string exitMessage(DWORD code) {
    switch (code) {
    case stopped: return "已停止模拟";
    case invalidArguments: return "无效的 App ID";
    case controlError: return "无法与模拟进程通信";
    case alreadyRunning: return "另一个窗口已在模拟此游戏";
    case steamUnavailable: return "无法连接 Steam，请先启动客户端并登录";
    case initFailed: return "Steam 初始化失败，请检查登录状态与游戏授权";
    case versionMismatch: return "Steam 接口版本不匹配，请更新客户端";
    case wrongApp: return "Steam 返回的 App ID 与所选游戏不符";
    case notInstalled: return "Steam 未检测到游戏安装，请检查游戏库";
    case steamClosed: return "Steam 已关闭，模拟已结束";
    case timedOut: return "模拟进程响应超时，已终止";
    case 0xC0000135: return "缺少运行库，请检查 steam_api64.dll";
    default: return "模拟进程意外退出，退出码 " + std::to_string(code);
    }
}

} // namespace

std::filesystem::path workerPath() {
    std::wstring path(32768, L'\0');
    const auto n = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (!n || n >= path.size()) return {};
    path.resize(n);
    return std::filesystem::path(path).parent_path() / L"SimulatedEntity.exe";
}

bool steamRunning() {
    DWORD pid = 0;
    DWORD bytes = sizeof(pid);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam\\ActiveProcess",
                     L"pid", RRF_RT_REG_DWORD, nullptr, &pid, &bytes) != ERROR_SUCCESS || !pid)
        return false;
    Handle client(OpenProcess(SYNCHRONIZE, FALSE, pid));
    return client && WaitForSingleObject(client.get(), 0) == WAIT_TIMEOUT;
}

Sessions::Sessions(std::filesystem::path worker)
    : worker_(std::move(worker)), job_(CreateJobObjectW(nullptr, nullptr)) {
    // Closing the last job handle is the fallback for a crashed UI or a
    // worker stuck inside the Steam API. Normal stops use an event instead.
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (job_ && !SetInformationJobObject(job_.get(), JobObjectExtendedLimitInformation,
                                         &limits, sizeof(limits))) {
        job_.reset();
    }
}

Sessions::~Sessions() {
    stopAll();
    const auto deadline = Clock::now() + 2s;
    for (const auto& [id, child] : processes_) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now());
        if (left <= 0ms) break;
        WaitForSingleObject(child.process.get(), static_cast<DWORD>(left.count()));
    }
}

const Session* Sessions::find(AppId id) const {
    const auto it = processes_.find(id);
    return it == processes_.end() ? nullptr : &it->second;
}

std::string Sessions::start(AppId id) {
    if (!id) return "无效的 App ID";
    if (find(id)) return "此游戏已有模拟进程";
    if (!job_) return "无法创建 Windows 作业对象";
    if (worker_.empty()) return "无法定位 SimulatedEntity.exe";

    std::wstring command = L"\"" + worker_.wstring() + L"\" " + std::to_wstring(id);
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION info{};
    if (!CreateProcessW(worker_.c_str(), command.data(), nullptr, nullptr, FALSE,
                        CREATE_SUSPENDED | CREATE_NO_WINDOW, nullptr,
                        worker_.parent_path().c_str(), &startup, &info)) {
        return "无法启动 SimulatedEntity.exe，Windows 错误 " + std::to_string(GetLastError());
    }

    Handle thread(info.hThread);
    Process child{{info.dwProcessId, Phase::starting, Clock::now()},
                  Handle(info.hProcess), {}, {}};
    child.ready.reset(CreateEventW(nullptr, TRUE, FALSE, eventName(child.pid, L"ready").c_str()));
    child.stop.reset(CreateEventW(nullptr, TRUE, FALSE, eventName(child.pid, L"stop").c_str()));
    if (!child.ready || !child.stop ||
        !AssignProcessToJobObject(job_.get(), child.process.get()) ||
        ResumeThread(thread.get()) == static_cast<DWORD>(-1)) {
        const auto code = GetLastError();
        TerminateProcess(child.process.get(), controlError);
        return "无法初始化模拟进程，Windows 错误 " + std::to_string(code);
    }
    processes_.emplace(id, std::move(child));
    return {};
}

std::vector<RunningGame> Sessions::runningGames(const Library& library) const {
    std::vector<RunningGame> result;
    if (processes_.empty()) return result;
    result.reserve(processes_.size());
    for (const auto& game : library.games) {
        const auto* session = find(game.id);
        if (session && session->phase == Phase::running)
            result.push_back({game, *session});
    }
    return result;
}

void Sessions::stop(AppId id) {
    auto it = processes_.find(id);
    if (it == processes_.end() || it->second.phase == Phase::stopping) return;
    auto& child = it->second;
    child.phase = Phase::stopping;
    child.since = Clock::now();
    SetEvent(child.stop.get());
}

void Sessions::stopAll() {
    for (const auto& [id, child] : processes_) stop(id);
}

std::vector<Change> Sessions::poll() {
    std::vector<Change> changes;
    const auto now = Clock::now();
    for (auto it = processes_.begin(); it != processes_.end();) {
        auto& [id, child] = *it;
        if (WaitForSingleObject(child.process.get(), 0) == WAIT_OBJECT_0) {
            DWORD code = controlError;
            GetExitCodeProcess(child.process.get(), &code);
            changes.push_back({id, exitMessage(code), code != stopped && code != steamClosed});
            it = processes_.erase(it);
            continue;
        }
        if (child.phase == Phase::starting &&
            WaitForSingleObject(child.ready.get(), 0) == WAIT_OBJECT_0) {
            child.phase = Phase::running;
            child.since = now;
            changes.push_back({id, "已开始模拟，PID " + std::to_string(child.pid), false});
        } else if ((child.phase == Phase::starting && now - child.since > 20s) ||
                   (child.phase == Phase::stopping && now - child.since > 4s)) {
            TerminateProcess(child.process.get(), timedOut);
        }
        ++it;
    }
    return changes;
}

} // namespace simulation
