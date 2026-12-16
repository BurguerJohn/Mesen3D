#pragma once
#include <atomic>
#include <mfplay.h>
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "mfuuid.lib")

// Decoder thread publishes one edge. The UI owns all HWND and COM operations.
struct GatoVictory {
    bool armed = false;
    bool update(bool battle, int crono, int gato, bool reset) {
        bool won = !reset && armed && battle && crono > 0 && gato == 0;
        armed = battle && crono > 0 && gato > 0;
        return won;
    }
};
class FilmSession {
    HWND screen = nullptr;
    IMFPMediaPlayer* film = nullptr;
    ULONGLONG started = 0;
    bool playing = false;
    const char* reason = nullptr;
    m3d::Telemetry* log = nullptr;
    int stateCode = -1;
    HRESULT status = S_OK;
    double position = -1, duration = -1;
    ULONGLONG lastSample = 0;

    double clockValue(bool length) {
        PROPVARIANT value{};
        HRESULT result = length ? film->GetDuration(MFP_POSITIONTYPE_100NS, &value)
                                : film->GetPosition(MFP_POSITIONTYPE_100NS, &value);
        double ms = -1;
        if (SUCCEEDED(result)) {
            if (value.vt == VT_I8)
                ms = value.hVal.QuadPart / 10000.;
            if (value.vt == VT_UI8)
                ms = value.uhVal.QuadPart / 10000.;
        }
        PropVariantClear(&value);
        return ms;
    }
    int finish(const char* why, HRESULT code = S_OK) {
        reason = why;
        if (FAILED(code))
            status = code;
        return 0;
    }
    int failed(const char* why, HRESULT code) {
        finish(why, code);
        end();
        return 0;
    }

  public:
    std::atomic<bool> pending{false};
    static FilmSession& active() {
        static FilmSession instance;
        return instance;
    }
    void end(const char* hostReason = "HostStopped") {
        if (log) {
            char detail[48]{};
            if (FAILED(status))
                sprintf_s(detail, "HRESULT 0x%08lx", status);
            log->activity("cutscene", "end", reason ? reason : hostReason, double(GetTickCount64() - started),
                          detail, stateCode, position, duration);
            log = nullptr;
        }
        if (film) {
            film->Shutdown();
            film->Release();
            film = nullptr;
        }
        if (screen)
            DestroyWindow(screen);
        screen = nullptr;
        playing = false;
    }

    int start(HWND parent, const wchar_t* path) {
        if (screen)
            return 0;
        log = telemetry();
        started = GetTickCount64();
        stateCode = -1;
        status = S_OK;
        reason = nullptr;
        duration = position = -1;
        lastSample = 0;
        if (log)
            log->activity("cutscene", "start", "GatoVictory");
        // Media Foundation is optional on Windows N. Keep the renderer usable there.
        static HMODULE lib = LoadLibraryExW(L"mfplay.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        static auto create = lib ? reinterpret_cast<decltype(&MFPCreateMediaPlayer)>(
                                       GetProcAddress(lib, "MFPCreateMediaPlayer"))
                                 : nullptr;
        if (!create)
            return failed("MediaFoundationUnavailable", E_NOINTERFACE);
        if (!IsWindow(parent))
            return failed("InvalidParent", E_HANDLE);
        screen = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | SS_BLACKRECT | WS_CLIPSIBLINGS, 0, 0, 1, 1,
                                 parent, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!screen)
            return failed("WindowCreationFailed", HRESULT_FROM_WIN32(GetLastError()));
        HRESULT result = create(path, TRUE, MFP_OPTION_NONE, nullptr, screen, &film);
        if (FAILED(result))
            return failed("OpenFailed", result);
        return 1;
    }

    int update(int x, int y, int width, int height) {
        if (!film || !IsWindow(screen))
            return finish("WindowLost", E_HANDLE);
        MFP_MEDIAPLAYER_STATE state;
        HRESULT result = film->GetState(&state);
        if (FAILED(result))
            return finish("StateError", result);
        const auto elapsed = GetTickCount64() - started;
        stateCode = int(state);
        if (state == MFP_MEDIAPLAYER_STATE_PLAYING) {
            if (log && (!playing || elapsed - lastSample >= 250)) {
                if (duration < 0)
                    duration = clockValue(true);
                position = clockValue(false);
                lastSample = elapsed;
                if (!playing)
                    log->activity("cutscene", "playing", "DecoderReady", double(elapsed), {}, stateCode,
                                  position, duration);
            }
            playing = true;
        } else if (playing) {
            if (log && duration > 0 && position >= 0 && position + 550 < duration)
                return finish("EarlyStop");
            return finish(state == MFP_MEDIAPLAYER_STATE_STOPPED ? "Completed" : "StateChanged");
        } else if (elapsed > 4000)
            return finish("StartupTimeout", HRESULT_FROM_WIN32(ERROR_TIMEOUT));
        if (elapsed > 19000)
            return finish("PlaybackTimeout", HRESULT_FROM_WIN32(ERROR_TIMEOUT));
        if (playing && width > 0 && height > 0) {
            SetWindowPos(screen, HWND_TOP, x, y, width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            HRESULT updated = film->UpdateVideo();
            if (log && FAILED(updated) && SUCCEEDED(status))
                status = updated;
        }
        return 1;
    }
};
M3D_EXPORT int TakeVictory() {
    return FilmSession::active().pending.exchange(false);
}
M3D_EXPORT void EndFilm() {
    FilmSession::active().end();
}
M3D_EXPORT int StartFilm(HWND parent, const wchar_t* path) {
    return FilmSession::active().start(parent, path);
}
M3D_EXPORT int UpdateFilm(int x, int y, int width, int height) {
    return FilmSession::active().update(x, y, width, height);
}

// Optional host diagnostic. Old players still use EndFilm.
M3D_EXPORT void EndFilmWithReason(int code) {
    static constexpr const char* reasons[] = {"HostStopped",      "Escape",       "WindowClosed",
                                              "EmulationResumed", "PauseTimeout", "StartFailed"};
    auto& session = FilmSession::active();
    if (code == 4) {
        if (auto* log = telemetry())
            log->activity("cutscene", "end", "PauseTimeout", 0, "Pause not acknowledged");
    }
    session.end(reasons[code >= 0 && code < 6 ? code : 0]);
}
