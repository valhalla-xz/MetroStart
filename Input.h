#pragma once
#include <initializer_list>
// Keep the system key down visible to Explorer. Only consume an isolated release.
struct WinGesture {
    DWORD active = 0;
    bool chord = false;
    bool resetReleased(bool stillDown) {
        if (!active || stillDown)
            return false;
        active = 0;
        chord = false;
        return true;
    }
    bool feed(DWORD key, bool up, bool modified = false) {
        if (key != VK_LWIN && key != VK_RWIN) {
            if (active && !up)
                chord = true;
            return false;
        }
        if (!up) {
            if (!active) {
                active = key;
                chord = modified;
            } else if (active != key)
                chord = true;
            return false;
        }
        if (active != key)
            return false;
        active = 0;
        return !chord && !modified;
    }
};
inline bool verifyGestures() {
    for (DWORD key : {VK_LWIN, VK_RWIN}) {
        WinGesture g;
        if (g.feed(key, false) || g.feed(key, false) || !g.feed(key, true) || g.feed(key, true))
            return false;
        for (DWORD c : {'E', 'R', 'D'})
            for (bool reverse : {false, true}) {
                if (g.feed(key, false) || g.feed(c, false))
                    return false;
                if (reverse ? (g.feed(key, true) || g.feed(c, true))
                            : (g.feed(c, true) || g.feed(key, true)))
                    return false;
            }
        // A missing Win-up after Show Desktop must not poison the next press.
        g.feed(key, false);
        g.feed('D', false);
        if (g.resetReleased(true) || !g.resetReleased(false))
            return false;
        if (g.feed(key, false) || !g.feed(key, true))
            return false;
        // Auto-repeat while the chord is held must never open Start.
        g.feed(key, false);
        g.feed('D', false);
        g.feed(key, false);
        if (g.feed(key, true))
            return false;
        if (g.feed(key, false, true) || g.feed(key, true))
            return false;
    }
    return true;
}
