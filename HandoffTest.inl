// Only records overlap and foreground metadata. No screen pixels or window titles.
struct CoverageProbe {
    std::atomic<bool> run{false};
    std::atomic<DWORD> child{0};
    int total = 0, gaps = 0, desktop = 0;
    std::thread worker;
    void start(HWND host) {
        RECT expected{};
        GetWindowRect(host, &expected);
        run = true;
        worker = std::thread([=] {
            auto covers = [&](HWND h) {
                RECT r{};
                DWORD cloaked = 0;
                if (!h || !IsWindowVisible(h) || IsIconic(h) || !GetWindowRect(h, &r))
                    return false;
                DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
                return !cloaked && r.left <= expected.left + 1 && r.right >= expected.right - 1 &&
                       r.top <= expected.top + 1 && r.bottom >= expected.bottom - 1;
            };
            HWND appWindow = nullptr;
            while (run) {
                DWORD pid = 0;
                HWND fg = GetForegroundWindow();
                GetWindowThreadProcessId(fg, &pid);
                wchar_t cls[64]{};
                GetClassName(fg, cls, 64);
                if (!wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW"))
                    ++desktop;
                if (pid && pid == child && covers(fg))
                    appWindow = fg;
                if (!covers(appWindow) && child) {
                    struct Target {
                        DWORD id;
                        HWND found;
                    };
                    Target target{child, nullptr};
                    EnumWindows(
                        [](HWND wnd, LPARAM param) -> BOOL {
                            auto &t = *reinterpret_cast<Target *>(param);
                            DWORD id = 0;
                            GetWindowThreadProcessId(wnd, &id);
                            if (id == t.id && IsWindowVisible(wnd) && !GetWindow(wnd, GW_OWNER)) {
                                t.found = wnd;
                                return FALSE;
                            }
                            return TRUE;
                        },
                        reinterpret_cast<LPARAM>(&target));
                    appWindow = target.found;
                }
                bool app = covers(appWindow);
                if (!app && !covers(host))
                    ++gaps;
                ++total;
                Sleep(8);
            }
        });
    }
    void stop() {
        run = false;
        if (worker.joinable())
            worker.join();
    }
} probe;
int roundApp = 7;
