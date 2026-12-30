#pragma once

// Test-only API for the real worker entry point. This target never links
// steam_api64.dll or connects to the user's Steam client.
#include <windows.h>

struct SteamShutdown_t {};
template<class T, class Event>
struct CCallback {
    CCallback(T*, void (T::*)(Event*)) {}
};

enum ESteamAPIInitResult {
    k_ESteamAPIInitResult_OK,
    k_ESteamAPIInitResult_NoSteamClient,
    k_ESteamAPIInitResult_VersionMismatch,
    k_ESteamAPIInitResult_FailedGeneric
};
using SteamErrMsg = char[1024];

struct FakeSteam {
    unsigned long id = 0;
    unsigned long GetAppID() const { return id == 404 ? 0 : id; }
    bool BIsAppInstalled(unsigned long app) const { return app != 405; }
};
inline FakeSteam client;
inline FakeSteam* SteamUtils() { return &client; }
inline FakeSteam* SteamApps() { return &client; }
inline bool SteamAPI_IsSteamRunning() { return true; }
inline void SteamAPI_RunCallbacks() {}
inline void SteamAPI_Shutdown() {}

inline ESteamAPIInitResult SteamAPI_InitEx(SteamErrMsg*) {
    wchar_t app[32]{}, game[32]{};
    if (!GetEnvironmentVariableW(L"SteamAppId", app, 32) ||
        !GetEnvironmentVariableW(L"SteamGameId", game, 32) || wcscmp(app, game))
        return k_ESteamAPIInitResult_FailedGeneric;
    client.id = wcstoul(app, nullptr, 10);
    if (client.id == 403) return k_ESteamAPIInitResult_NoSteamClient;
    if (client.id == 406) Sleep(100);
    return k_ESteamAPIInitResult_OK;
}
