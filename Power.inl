#include <powrprof.h>
#include <wtsapi32.h>
#pragma comment(lib, "wtsapi32.lib")
#pragma comment(lib, "powrprof.lib")
namespace Power {
enum Action { SleepPC, Hibernate, Shutdown, Restart, LockPC, SignOut, SwitchUser, Cancel };
const wchar_t *actionName(Action action) {
    const wchar_t *names[] = {
        tr(L"Sleep", L"スリープ"), tr(L"Hibernate", L"休止状態"),
        tr(L"Shut down", L"シャットダウン"), tr(L"Restart", L"再起動"),
        tr(L"Lock", L"ロック"), tr(L"Sign out", L"サインアウト"),
        tr(L"Switch user", L"ユーザーの切り替え"), tr(L"Cancel", L"キャンセル")};
    return names[action];
}
bool canSwitch() {
    DWORD hidden = 0, size = sizeof(hidden), session = 0;
    RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Policies\\System",
                 L"HideFastUserSwitching", RRF_RT_REG_DWORD, nullptr, &hidden, &size);
    return !hidden && ProcessIdToSessionId(GetCurrentProcessId(), &session) &&
           session == WTSGetActiveConsoleSessionId();
}
vector<Action> items;
bool visible = false, hot = false, failed = false;
bool account = false, accountHot = false;
ULONGLONG confirmAt = 0;
int selected = -1, pressed = -1;
Action pending = Cancel, simulated = Cancel;
RectF button() { return {W - 132, 55, 52, 55}; }
RectF profile() { return {W - 438, 55, 304, 55}; }
RectF panel() {
    if (account)
        return {profile().X, 113, profile().Width, 16 + 46.f * items.size() +
                (pending != Cancel || failed ? 46.f : 0.f)};
    return {W - 284, 113, 204, 16 + 46.f * items.size() + (pending != Cancel || failed ? 46 : 0)};
}
RectF row(int i) {
    auto r = panel();
    return {r.X + 2, r.Y + 8 + (pending != Cancel || failed ? 46 : 0) + 46.f * i, r.Width - 4, 46};
}
int hitItem(PointF pt) {
    for (int i = 0; i < int(items.size()); i++)
        if (row(i).Contains(pt))
            return i;
    return -1;
}
void close() {
    visible = hot = accountHot = account = failed = false;
    selected = pressed = -1;
    pending = Cancel;
    InvalidateRect(win, nullptr, FALSE);
}
void open(bool keys = false, bool forAccount = false) {
    close();
    visible = true;
    items.clear();
    account = forAccount;
    if (account) {
        items = {LockPC, SignOut};
        if (test || canSwitch())
            items.push_back(SwitchUser);
        selected = keys ? 0 : -1;
        return;
    }
    SYSTEM_POWER_CAPABILITIES caps{};
    if (IsPwrSuspendAllowed() || (GetPwrCapabilities(&caps) && caps.AoAc))
        items.push_back(SleepPC);
    if (IsPwrHibernateAllowed())
        items.push_back(Hibernate);
    items.push_back(Shutdown);
    items.push_back(Restart);
    selected = keys ? 0 : -1;
}
bool execute(Action action) {
    if (test || roundtrip) {
        simulated = action;
        return true;
    }
    if (action == LockPC)
        return LockWorkStation() != FALSE;
    if (action == SignOut)
        return ExitWindowsEx(EWX_LOGOFF, 0) != FALSE;
    if (action == SwitchUser)
        return canSwitch() && WTSDisconnectSession(WTS_CURRENT_SERVER_HANDLE, WTS_CURRENT_SESSION, FALSE);
    HANDLE token{};
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token))
        return false;
    TOKEN_PRIVILEGES enable{}, before{};
    DWORD size = sizeof before;
    enable.PrivilegeCount = 1;
    enable.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    bool ok = false;
    if (LookupPrivilegeValue(nullptr, SE_SHUTDOWN_NAME, &enable.Privileges[0].Luid) &&
        AdjustTokenPrivileges(token, FALSE, &enable, sizeof before, &before, &size) &&
        GetLastError() == ERROR_SUCCESS) {
        if (action == SleepPC || action == Hibernate)
            ok = SetSuspendState(action == Hibernate, FALSE, FALSE) != FALSE;
        else if (action == Restart || action == Shutdown)
            ok = ExitWindowsEx(action == Restart ? EWX_REBOOT : EWX_POWEROFF,
                               SHTDN_REASON_MAJOR_OTHER | SHTDN_REASON_MINOR_OTHER |
                                   SHTDN_REASON_FLAG_PLANNED) != FALSE;
        AdjustTokenPrivileges(token, FALSE, &before, 0, nullptr, nullptr);
    }
    CloseHandle(token);
    return ok;
}
void choose(int i) {
    if (i < 0 || i >= int(items.size()))
        return;
    Action a = items[i];
    if (a == Cancel) {
        close();
        return;
    }
    if (pending == Cancel) {
        confirmAt = GetTickCount64();
        pending = a;
        items = {a, Cancel};
        selected = 1;
        pressed = -1;
        InvalidateRect(win, nullptr, FALSE);
        return;
    }
    const bool wasAccount = account;
    close();
    if (!execute(a)) {
        account = wasAccount;
        visible = failed = true;
        items = {Cancel};
        selected = 0;
        InvalidateRect(win, nullptr, FALSE);
    } else if (!test && !roundtrip)
        ShowWindow(win, SW_HIDE);
}
void draw(Graphics &g) {
    auto b = button();
    if (accountHot || account)
        fill(g, profile(), account ? 0x50ffffff : 0x28ffffff);
    if (hot || (visible && !account))
        fill(g, b, visible && !account ? 0x50ffffff : 0x28ffffff);
    Pen pen(Color(white), 2.3f);
    float cx = b.X + b.Width / 2, cy = b.Y + b.Height / 2;
    g.DrawArc(&pen, cx - 9.5f, cy - 9, 19.f, 19.f, -58.f, 296.f);
    g.DrawLine(&pen, cx, cy - 12, cx, cy);
    if (!visible)
        return;
    auto box = panel();
    fill(g, box, 0xff292929);
    box.Inflate(-2, -2);
    fill(g, box, white);
    if (pending != Cancel || failed)
        label(g, failed ? tr(L"Action failed", L"実行できませんでした")
                  : pending == SwitchUser ? tr(L"Switch user?", L"ユーザーを切り替えますか？")
                  : S(actionName(pending)) + tr(L"?", L"しますか？"),
              {box.X + 9, box.Y + 5, box.Width - 16, 46}, 15, 0, L"Yu Gothic UI", 0xff222222);
    for (int i = 0; i < int(items.size()); i++) {
        auto r = row(i);
        if (i == selected)
            fill(g, r, pressed == i ? 0xff44248a : 0xffdedede);
        label(g, actionName(items[i]), {r.X + 16, r.Y, r.Width - 22, r.Height}, 18, 0, L"Yu Gothic UI",
              pressed == i && selected == i ? white : 0xff161616);
    }
}
bool input(HWND h, UINT msg, WPARAM key, LPARAM data, PointF p) {
    if (msg == WM_MOUSEMOVE && GetCapture() != h) {
        bool over = button().Contains(p);
        bool overProfile = profile().Contains(p);
        int n = visible ? hitItem(p) : -1;
        if (hot != over || accountHot != overProfile || selected != n) {
            hot = over;
            accountHot = overProfile;
            selected = n;
            InvalidateRect(h, nullptr, FALSE);
        }
    }
    if (msg == WM_LBUTTONDOWN && (button().Contains(p) || profile().Contains(p)) && GetCapture() != h) {
        bool target = profile().Contains(p);
        if (visible && account == target)
            close();
        else
            open(false, target);
        return true;
    }
    if (msg == WM_KEYDOWN && (key == VK_F10 || key == VK_F9)) {
        if (!(data & (1LL << 30))) {
            if (visible && account == (key == VK_F9))
                close();
            else
                open(true, key == VK_F9);
        }
        return true;
    }
    if (!visible)
        return false;
    switch (msg) {
    case WM_LBUTTONDOWN:
        if (!panel().Contains(p)) {
            close();
            return true;
        }
        pressed = selected = hitItem(p);
        InvalidateRect(h, nullptr, FALSE);
        return true;
    case WM_LBUTTONUP: {
        int n = pressed;
        pressed = -1;
        if (n >= 0 && n == hitItem(p) &&
            !(pending != Cancel && n == 0 && GetTickCount64() - confirmAt < GetDoubleClickTime()))
            choose(n);
        InvalidateRect(h, nullptr, FALSE);
        return true;
    }
    case WM_KEYDOWN:
        if (key == VK_ESCAPE || key == VK_TAB) {
            close();
            return true;
        }
        if (key == VK_UP || key == VK_DOWN) {
            int count = int(items.size());
            selected = selected < 0 ? (key == VK_UP ? count - 1 : 0)
                                    : (selected + (key == VK_UP ? -1 : 1) + count) % count;
            InvalidateRect(h, nullptr, FALSE);
        } else if ((key == VK_RETURN || key == VK_SPACE) && !(data & (1LL << 30)))
            choose(selected);
        return true;
    case WM_CHAR:
    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL:
    case WM_MOUSEMOVE:
        return true;
    case WM_CANCELMODE:
    case WM_RBUTTONUP:
        close();
        return true;
    }
    return false;
}
} // namespace Power
