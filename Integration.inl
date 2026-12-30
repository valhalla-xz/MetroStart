WinGesture gesture;
bool clicked = false;
constexpr ULONG_PTR ourInput = 0x4D533831;
ofstream diagnostic;
void report(const char *event) {
    if (diagnostic.is_open())
        diagnostic << GetTickCount64() << " " << event << endl;
}
// Classify the foreground without logging titles or arbitrary application names.
void diagnoseWindow(HWND h, const char *stage) {
    if (!diagnostic.is_open())
        return;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    const char *type = h ? "other" : "none";
    wchar_t path[1024]{};
    DWORD length = 1024;
    int elevated = -1, uiAccess = -1;
    if (proc) {
        if (QueryFullProcessImageName(proc, 0, path, &length)) {
            auto name = filesystem::path(path).filename().wstring();
            if (h == win)
                type = "metro";
            else if (!_wcsicmp(name.c_str(), L"Taskmgr.exe"))
                type = "task-manager";
            else if (!_wcsicmp(name.c_str(), L"StartMenuExperienceHost.exe"))
                type = "native-start";
            else if (!_wcsicmp(name.c_str(), L"explorer.exe"))
                type = "explorer";
        }
        HANDLE token{};
        if (OpenProcessToken(proc, TOKEN_QUERY, &token)) {
            DWORD bytes = 0, flag = 0;
            if (GetTokenInformation(token, TokenElevation, &flag, sizeof flag, &bytes))
                elevated = int(flag);
            if (GetTokenInformation(token, TokenUIAccess, &flag, sizeof flag, &bytes))
                uiAccess = int(flag);
            CloseHandle(token);
        }
        CloseHandle(proc);
    }
    diagnostic << GetTickCount64() << " " << stage << " " << type << " elevated=" << elevated
               << " uiaccess=" << uiAccess
               << " top=" << bool(GetWindowLongPtr(h, GWL_EXSTYLE) & WS_EX_TOPMOST) << endl;
}
void CALLBACK foreground(HWINEVENTHOOK, DWORD, HWND h, LONG, LONG, DWORD, DWORD) {
    diagnoseWindow(h, "foreground");
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    wchar_t path[MAX_PATH]{};
    DWORD n = MAX_PATH;
    if (proc && QueryFullProcessImageName(proc, 0, path, &n)) {
        auto name = filesystem::path(path).filename().wstring();
        if (!_wcsicmp(name.c_str(), L"MetroApps.exe"))
            report("app-foreground");
        if (!_wcsicmp(name.c_str(), L"StartMenuExperienceHost.exe"))
            report("native-start-foreground");
        if (!_wcsicmp(name.c_str(), L"explorer.exe")) {
            wchar_t cls[80]{};
            GetClassName(h, cls, 80);
            if (!wcscmp(cls, L"CabinetWClass"))
                report("explorer-window");
            if (!wcscmp(cls, L"#32770"))
                report("explorer-dialog");
            if (!wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW"))
                report("desktop");
        }
    }
    if (proc)
        CloseHandle(proc);
    if (h == win)
        report("metro-foreground");
}

