#pragma once
// Serialize only discovery and creation. Never hold this while forwarding to the UI.
class StartupGuard {
    HANDLE handle = nullptr;
    bool acquired = false;

  public:
    StartupGuard() = default;
    StartupGuard(const StartupGuard &) = delete;
    StartupGuard &operator=(const StartupGuard &) = delete;
    bool enter(const wchar_t *name) {
        handle = CreateMutexW(nullptr, FALSE, name);
        if (!handle)
            return false;
        DWORD result = WaitForSingleObject(handle, 20000);
        acquired = result == WAIT_OBJECT_0 || result == WAIT_ABANDONED;
        return acquired;
    }
    void leave() {
        if (acquired)
            ReleaseMutex(handle);
        if (handle)
            CloseHandle(handle);
        handle = nullptr;
        acquired = false;
    }
    ~StartupGuard() { leave(); }
};

// SetTimer does not remove old WM_TIMER messages already in the queue.
struct InputLease {
    static constexpr UINT timeout = 4500;
    DWORD owner = 0;
    ULONGLONG last = 0;
    bool accept(DWORD pid, ULONGLONG tick) {
        if (!pid || (owner && owner != pid))
            return false;
        owner = pid;
        last = tick;
        return true;
    }
    bool expired(ULONGLONG tick) const { return owner && tick >= last && tick - last >= timeout; }
};
inline bool verifyLease() {
    InputLease lease;
    return !lease.accept(0, 0) && lease.accept(7, 1000) && !lease.accept(8, 1100) &&
           lease.accept(7, 5400) && !lease.expired(5500) && !lease.expired(9899) &&
           lease.expired(9900) && lease.expired(20000);
}
