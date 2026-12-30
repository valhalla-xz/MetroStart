// Read-only Start hit test on the live taskbar. No hooks or synthetic clicks.
#define METRO_INPUT_ONLY
#include <windows.h>
#include <cstdio>
#include "Input.h"
HWND win{};
WinGesture gesture;
bool clicked{};
constexpr ULONG_PTR ourInput = 0x4D533831;
bool requested() { return false; }
void notifyStart(WPARAM) {}
#include "ShellInput.inl"

int main() {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    locate();
    if (IsRectEmpty(&startRect)) return 2;
    auto tray = FindWindow(L"Shell_TrayWnd", nullptr);
    int oldCount = 0, hits = 0, outside = 0, total = 0;
    for (int y = startRect.top - 1; y <= startRect.bottom; ++y)
        for (int x = startRect.left - 1; x <= startRect.right; ++x) {
            POINT p{x, y};
            if (!PtInRect(&startRect, p)) {
                outside += startHit(p);
                continue;
            }
            ++total;
            HWND h = WindowFromPoint(p);
            wchar_t cls[64]{};
            GetClassName(h, cls, 64);
            bool old = !wcscmp(cls, L"Start") && GetAncestor(h, GA_ROOT) == tray;
            bool now = startHit(p);
            if (x == (startRect.left + startRect.right)/2 && y == (startRect.top + startRect.bottom)/2)
                wprintf(L"Center %ls owner=tray:%d old=%d new=%d\n", cls, GetWindow(h,GW_OWNER)==tray,old,now);
            oldCount += old;
            hits += now;
        }
    wprintf(L"Start pixels=%d old=%d new=%d outside hits=%d\n",total,oldCount,hits,outside);
    return outside || hits != total ? 1 : 0;
}
