// Interactive session only. No launch commands, file writes or keyboard diagnostics.
#define NOMINMAX
#define METRO_INPUT_ONLY
#include <windows.h>
#include "Input.h"

HWND win{};
DWORD owner{};
WinGesture gesture;
bool clicked = false;
constexpr ULONG_PTR ourInput = 0x4D533831;
constexpr wchar_t request[] = L"MetroStart81.InputRequested";
bool connected() {
    DWORD pid = 0;
    return GetWindowThreadProcessId(win, &pid) && pid == owner;
}
bool requested() { return connected() && GetPropW(win, request) != nullptr; }
void notifyStart(WPARAM source) {
    if (requested()) {
        AllowSetForegroundWindow(owner);
        PostMessage(win, WM_APP + 1, source, 0);
    }
}
#include "ShellInput.inl"

HANDLE findClient(const wchar_t *expected) {
    win = FindWindow(L"MetroStart81.Native", L"MetroStart");
    if (!win || !GetWindowThreadProcessId(win, &owner) || !requested())
        return nullptr;
    HANDLE process = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, owner);
    if (!process)
        return nullptr;
    wchar_t path[32768]{};
    DWORD length = 32768;
    HANDLE token{};
    TOKEN_ELEVATION level{};
    DWORD size = 0;
    bool ok = QueryFullProcessImageName(process, 0, path, &length) && !_wcsicmp(path, expected) &&
              OpenProcessToken(process, TOKEN_QUERY, &token) &&
              GetTokenInformation(token, TokenElevation, &level, sizeof level, &size) &&
              !level.TokenIsElevated;
    if (token)
        CloseHandle(token);
    if (ok)
        return process;
    CloseHandle(process);
    return nullptr;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR args, int) {
    if (!wcscmp(args, L"/unit"))
        return verifyGestures() ? 0 : 1;
    // The scheduled task supplies only the expected path. It is never executed.
    if (wcsncmp(args, L"/client ", 8))
        return 2;
    auto path = args + 8;
    if (*path == L'"') {
        ++path;
        size_t n = wcslen(path);
        if (!n || path[n - 1] != L'"')
            return 2;
        path[n - 1] = 0;
    }
    if (!wcsrchr(path, L'\\') || _wcsicmp(wcsrchr(path, L'\\'), L"\\MetroStart.exe"))
        return 2;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HANDLE singleton = CreateMutex(nullptr, FALSE, L"Local\\MetroStart81.Input");
    if (!singleton || GetLastError() == ERROR_ALREADY_EXISTS)
        return 3;
    HANDLE client = nullptr;
    for (int i = 0; !client && i < 240; i++) {
        client = findClient(path);
        if (!client)
            Sleep(500);
    }
    if (!client)
        return 4;
    HHOOK keyboard = nullptr, mouse = nullptr;
    auto release = [&] {
        if (keyboard)
            UnhookWindowsHookEx(keyboard);
        if (mouse)
            UnhookWindowsHookEx(mouse);
        keyboard = mouse = nullptr;
        gesture = {};
        clicked = false;
    };
    bool running = true;
    ULONGLONG next = 0;
    while (running && connected()) {
        if (GetTickCount64() >= next) {
            if (requested()) {
                locate();
                if (!keyboard) {
                    keyboard = SetWindowsHookEx(WH_KEYBOARD_LL, keyhook, instance, 0);
                    mouse = SetWindowsHookEx(WH_MOUSE_LL, mousehook, instance, 0);
                    if (!keyboard || !mouse) {
                        release();
                        break;
                    }
                }
                if (!PostMessage(win, WM_APP + 8, GetCurrentProcessId(), 0))
                    break;
            } else
                release();
            next = GetTickCount64() + 1000;
        }
        DWORD result = MsgWaitForMultipleObjects(1, &client, FALSE, 500, QS_ALLINPUT);
        if (result == WAIT_OBJECT_0 || result == WAIT_FAILED)
            break;
        MSG msg{};
        while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                running = false;
                break;
            }
            DispatchMessage(&msg);
        }
    }
    release();
    if (connected())
        PostMessage(win, WM_APP + 8, 0, 0);
    CloseHandle(client);
    CloseHandle(singleton);
    return 0;
}
