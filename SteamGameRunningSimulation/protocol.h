#pragma once

#include <windows.h>

#include <charconv>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace simulation {

using AppId = std::uint32_t;

// Zero is Steam's invalid App ID. Do not pass URL fragments or switches
// through to a child command line.
inline AppId parseAppId(std::string_view text) {
    if (text.empty()) return 0;
    AppId id = 0;
    const auto end = text.data() + text.size();
    auto [next, ec] = std::from_chars(text.data(), end, id);
    return ec == std::errc{} && next == end ? id : 0;
}

struct CloseHandleDeleter {
    void operator()(HANDLE value) const { CloseHandle(value); }
};
using Handle = std::unique_ptr<void, CloseHandleDeleter>;

// The parent creates both events before resuming the worker. Using the
// worker PID keeps event names distinct without inheriting other handles.
inline std::wstring eventName(DWORD pid, const wchar_t* signal) {
    return L"Local\\SteamGameRunningSimulation." + std::to_wstring(pid) + L"." + signal;
}

enum WorkerExit : int {
    stopped = 0,
    invalidArguments = 1,
    controlError,
    alreadyRunning,
    steamUnavailable,
    initFailed,
    versionMismatch,
    wrongApp,
    notInstalled,
    steamClosed,
    timedOut,
};

} // namespace simulation
