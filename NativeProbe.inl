// /verify only. No screenshots, window titles, or text input.
namespace NativeProbe {
std::atomic<bool> running{false};
std::thread worker;
std::atomic<HWND> observedSurface{nullptr};
HWINEVENTHOOK visibility{}, cloak{};
bool host(HWND h) {
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process)
        return false;
    wchar_t path[1024]{};
    DWORD size = 1024;
    bool match =
        QueryFullProcessImageName(process, 0, path, &size) &&
        !_wcsicmp(filesystem::path(path).filename().c_str(), L"StartMenuExperienceHost.exe");
    CloseHandle(process);
    return match;
}
bool displayed(HWND h) {
    RECT r{};
    DWORD hidden = 0;
    return IsWindowVisible(h) && !IsIconic(h) && GetWindowRect(h, &r) && r.right - r.left > 60 &&
           r.bottom - r.top > 60 && MonitorFromRect(&r, MONITOR_DEFAULTTONULL) &&
           SUCCEEDED(DwmGetWindowAttribute(h, DWMWA_CLOAKED, &hidden, sizeof hidden)) && !hidden;
}
void CALLBACK observed(HWINEVENTHOOK, DWORD event, HWND h, LONG object, LONG child, DWORD,
                       DWORD at) {
    if (!h || object != OBJID_WINDOW || child != CHILDID_SELF || GetAncestor(h, GA_ROOT) != h ||
        !host(h))
        return;
    if (displayed(h))
        observedSurface = h;
    diagnostic << GetTickCount64() << " native-event "
               << (event == EVENT_OBJECT_SHOW      ? "show"
                   : event == EVENT_OBJECT_HIDE    ? "hide"
                   : event == EVENT_OBJECT_CLOAKED ? "cloak"
                                                   : "uncloak")
               << " at=" << at << " displayed-now=" << displayed(h) << endl;
}
void watch() {
    ofstream out("native-visibility.log");
    vector<HWND> windows;
    ULONGLONG next = 0, prev = 0, nextSummary = 0, gap = 0;
    int count = 0, shown = 0, prior = -1;
    while (running) {
        auto tick = GetTickCount64();
        if (tick >= next) {
            windows.clear();
            int remaining = 4096;
            for (HWND h = GetTopWindow(nullptr); h && remaining-- > 0;
                 h = GetWindow(h, GW_HWNDNEXT)) {
                if (!running)
                    break;
                if (host(h))
                    windows.push_back(h);
            }
            next = tick + 750;
        }
        auto t = GetTickCount64();
        if (prev)
            gap = max(gap, t - prev);
        prev = t;
        HWND surface = observedSurface.load();
        bool observedValid = surface && IsWindow(surface);
        bool seen = (observedValid && displayed(surface)) ||
                    any_of(windows.begin(), windows.end(), displayed);
        if (prior != int(seen)) {
            out << t << (seen ? " native-visible" : " native-hidden") << endl;
            prior = seen;
        }
        ++count;
        shown += seen;
        if (t >= nextSummary) {
            out << t << " handles=" << windows.size() << " tracked=" << observedValid
                << " samples=" << count << " visible=" << shown << " max-gap-ms=" << gap << endl;
            count = shown = 0;
            gap = 0;
            nextSummary = t + 1000;
        }
        Sleep(4);
    }
}
void start() {
    visibility = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_HIDE, nullptr, observed, 0, 0,
                                 WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    cloak = SetWinEventHook(EVENT_OBJECT_CLOAKED, EVENT_OBJECT_UNCLOAKED, nullptr, observed, 0, 0,
                            WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    report(visibility && cloak ? "native-observers-ok" : "native-observers-incomplete");
    running = true;
    worker = std::thread(watch);
}
void stop() {
    running = false;
    if (worker.joinable())
        worker.join();
    if (visibility)
        UnhookWinEvent(visibility);
    if (cloak)
        UnhookWinEvent(cloak);
}
} // namespace NativeProbe
