LRESULT CALLBACK keyhook(int n, WPARAM w, LPARAM l) {
#ifdef METRO_INPUT_ONLY
    if (n == HC_ACTION && !requested())
        return CallNextHookEx(nullptr, n, w, l);
#endif
    if (n == HC_ACTION) {
        auto k = (KBDLLHOOKSTRUCT *)l;
        if (k->dwExtraInfo != ourInput) {
            const bool windowsKey = k->vkCode == VK_LWIN || k->vkCode == VK_RWIN;
            const bool up = (k->flags & LLKHF_UP) != 0;
            bool reset = windowsKey && !up && gesture.active &&
                         gesture.resetReleased((GetAsyncKeyState(gesture.active) & 0x8000) != 0);
#ifndef METRO_INPUT_ONLY
            if (reset)
                PostMessage(win, WM_APP + 6, 1, 0);
            if ((k->vkCode == VK_LWIN || k->vkCode == VK_RWIN) && !(k->flags & LLKHF_UP))
                PostMessage(win, WM_APP + 4, 0, 0);
            if (gesture.active && !(k->flags & LLKHF_UP) &&
                (k->vkCode == 69 || k->vkCode == 82 || k->vkCode == 68))
                PostMessage(win, WM_APP + 4, k->vkCode, 0);
#else
            (void)reset;
#endif
            bool modified = ((GetAsyncKeyState(VK_CONTROL) | GetAsyncKeyState(VK_SHIFT) |
                              GetAsyncKeyState(VK_MENU)) &
                             0x8000) != 0;
#ifndef METRO_INPUT_ONLY
            if (windowsKey && up)
                PostMessage(win, WM_APP + 6,
                            gesture.active != k->vkCode ? 2
                            : gesture.chord             ? 3
                            : modified                  ? 4
                                                        : 5,
                            0);
#endif
            if (gesture.feed(k->vkCode, up, modified)) {
                INPUT seq[3]{};
                for (auto &i : seq) {
                    i.type = INPUT_KEYBOARD;
                    i.ki.wVk = 0xE8;
                    i.ki.dwExtraInfo = ourInput;
                }
                seq[1].ki.dwFlags = KEYEVENTF_KEYUP;
                seq[2].ki.wVk = (WORD)k->vkCode;
                seq[2].ki.dwFlags = KEYEVENTF_EXTENDEDKEY | KEYEVENTF_KEYUP;
                UINT sent = SendInput(3, seq, sizeof(INPUT));
#ifndef METRO_INPUT_ONLY
                if (sent != 3)
                    PostMessage(win, WM_APP + 6, 6, sent);
#endif
                if (sent == 3) {
                    notifyStart(1);
                    return 1;
                }
            }
        }
    }
    return CallNextHookEx(nullptr, n, w, l);
}
RECT startRect{};
void locate() {
    HWND tray = FindWindow(L"Shell_TrayWnd", nullptr);
    HWND button = tray ? FindWindowEx(tray, nullptr, L"Start", nullptr) : nullptr;
    if (!button || !IsWindowVisible(button) || !GetWindowRect(button, &startRect))
        SetRectEmpty(&startRect);
}
// StartAllBack draws the orb in a separate popup owned by the taskbar.
// A generic Button elsewhere (including the notification area) must pass through.
bool startHit(POINT p) {
    if (!PtInRect(&startRect, p))
        return false;
    HWND hit = WindowFromPoint(p);
    if (!hit)
        return false;
    if (hit == win)
        return true;
    HWND tray = FindWindow(L"Shell_TrayWnd", nullptr);
    HWND start = tray ? FindWindowEx(tray, nullptr, L"Start", nullptr) : nullptr;
    RECT actual{};
    if (!start || !IsWindowVisible(start) || !GetWindowRect(start, &actual) ||
        !PtInRect(&actual, p))
        return false;
    if (hit == start || IsChild(start, hit))
        return true;
    if (GetWindow(hit, GW_OWNER) != tray)
        return false;
    DWORD pid = 0, shellPid = 0;
    GetWindowThreadProcessId(hit, &pid);
    GetWindowThreadProcessId(tray, &shellPid);
    wchar_t name[64]{};
    RECT bounds{};
    return pid && pid == shellPid && GetClassName(hit, name, 64) &&
           !wcscmp(name, L"Button") && GetWindowRect(hit, &bounds) &&
           EqualRect(&actual, &bounds);
}
LRESULT CALLBACK mousehook(int n, WPARAM w, LPARAM l) {
#ifdef METRO_INPUT_ONLY
    if (n == HC_ACTION && !requested())
        return CallNextHookEx(nullptr, n, w, l);
#endif
    if (n == HC_ACTION) {
        if (w == WM_LBUTTONDOWN || w == WM_RBUTTONDOWN)
            gesture.chord = true;
        if (w == WM_LBUTTONDOWN && startHit(((MSLLHOOKSTRUCT *)l)->pt)) {
            clicked = true;
            return 1;
        }
        if (w == WM_LBUTTONUP && clicked) {
            clicked = false;
            if (PtInRect(&startRect, ((MSLLHOOKSTRUCT *)l)->pt))
                notifyStart(2);
            return 1;
        }
    }
    return CallNextHookEx(nullptr, n, w, l);
}
