#define _SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING
#define NOMINMAX
#include <windowsx.h>
#include <windows.h>
#include <dwmapi.h>
#include <wincrypt.h>
#include <sstream>
#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "dwmapi.lib")
#include <shlobj.h>
#include <gdiplus.h>
#include <wrl/client.h>
#include <algorithm>
#include <atomic>
#include <thread>
#include <future>
#include <cmath>
#include <chrono>
#include <vector>
#include <string>
#include <fstream>
#include <iomanip>
#include <filesystem>
#include <memory>
#include <codecvt>
#include <locale>
#include "Input.h"
#include "StartupGuard.h"
using namespace std;
using namespace Gdiplus;
using Microsoft::WRL::ComPtr;
using S = wstring;
HWND win;
constexpr wchar_t languageKey[] = L"Software\\valhalla-xz\\MetroStart";
DWORD language = 0; // 0 follows Windows, 1 English, 2 Japanese
bool japanese() {
    return language == 2 || (!language && PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_JAPANESE);
}
const wchar_t *tr(const wchar_t *en, const wchar_t *ja) { return japanese() ? ja : en; }
struct App {
    S name, id;
    shared_ptr<void> pid;
    shared_ptr<Bitmap> image, mono;
    bool tried = false;
};
struct Tile {
    int app, size, group;
    bool live;
};
struct Box {
    int i;
    RectF r;
    S title;
};
vector<App> apps;
vector<int> alphabetical;
vector<Tile> tiles;
vector<S> groups;
vector<Box> boxes, heads;
filesystem::path file;
bool all = false, byType = false, integrated = false, test = false;
S query, user, editing;
int edit = -1, focusIndex = 0, down = -1, hover = -1;
float dpi = 1, W, H, scroll = 0, limit = 0;
PointF origin, mouse;
bool drag = false, pan = false;
ULONGLONG opened, flip, pressedAt;
HHOOK kb, mh;
constexpr UINT toggle = WM_APP + 1;
S lower(S s) {
    CharLowerBuffW(s.data(), (DWORD)s.size());
    return s;
}
int findApp(S id) {
    for (int i = 0; i < (int)apps.size(); i++)
        if (apps[i].id == id)
            return i;
    return -1;
}
vector<App> builtins() {
    return {{tr(L"Desktop", L"デスクトップ"), L":desktop"},
            {tr(L"Calendar", L"カレンダー"), L":date"},
            {tr(L"Clock", L"時計"), L":clock"},
            {tr(L"Settings", L"設定"), L"ms-settings:"},
            {tr(L"File Explorer", L"エクスプローラー"), L"explorer.exe"},
            {tr(L"Control Panel", L"コントロール パネル"), L"control.exe"},
            {tr(L"Mail", L"メール"), L":mail"},
            {tr(L"Weather", L"天気"), L":weather"},
            {tr(L"News", L"ニュース"), L":news"}};
}
bool enumerateApps(vector<App> &output) {
    ComPtr<IShellItem> folder;
    ComPtr<IEnumShellItems> items;
    if (SUCCEEDED(SHGetKnownFolderItem(FOLDERID_AppsFolder, KF_FLAG_DEFAULT, nullptr,
                                       IID_PPV_ARGS(&folder))) &&
        SUCCEEDED(folder->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&items)))) {
        ComPtr<IShellItem> item;
        HRESULT hr;
        while ((hr = items->Next(1, &item, nullptr)) == S_OK) {
            PWSTR name = nullptr, id = nullptr;
            PIDLIST_ABSOLUTE p = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_NORMALDISPLAY, &name)) &&
                SUCCEEDED(item->GetDisplayName(SIGDN_PARENTRELATIVEPARSING, &id)) &&
                SUCCEEDED(SHGetIDListFromObject(item.Get(), &p)))
                output.push_back({name, id, {p, CoTaskMemFree}});
            CoTaskMemFree(name);
            CoTaskMemFree(id);
            item.Reset();
        }
        if (hr != S_FALSE)
            return false;
    } else
        return false;
    sort(output.begin() + 9, output.end(),
         [](auto &a, auto &b) { return lower(a.name) < lower(b.name); });
    return output.size() > 9;
}
void sortCatalog() {
    alphabetical.clear();
    for (int i = 0; i < (int)apps.size(); ++i)
        alphabetical.push_back(i);
    stable_sort(alphabetical.begin(), alphabetical.end(), [](int a, int b) {
        return CompareStringEx(LOCALE_NAME_USER_DEFAULT, NORM_IGNORECASE, apps[a].name.c_str(), -1,
                               apps[b].name.c_str(), -1, nullptr, nullptr, 0) == CSTR_LESS_THAN;
    });
}
bool catalogPending = false;
void save() {
    if (catalogPending)
        return; // Never persist the partial set of pins.

    auto temp = file;
    temp += L".tmp";
    wofstream out(temp, ios::binary);
    out.imbue(locale(locale::classic(), new codecvt_utf8_utf16<wchar_t>));
    for (auto &g : groups)
        out << L"G " << quoted(g) << L'\n';
    for (auto &t : tiles)
        out << L"T " << t.group << L" " << t.size << L" " << t.live << L" "
            << quoted(apps[t.app].id) << L'\n';
    out.close();
    if (out)
        MoveFileEx(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}
void load(bool defaults = false) {
    wifstream in;
    if (!defaults)
        in.open(file, ios::binary);
    in.imbue(locale(locale::classic(), new codecvt_utf8_utf16<wchar_t>));
    wchar_t c;
    S s;
    Tile t{};
    while (in >> c) {
        if (c == 'G' && in >> quoted(s))
            groups.push_back(s);
        else if (c == 'T' && in >> t.group >> t.size >> t.live >> quoted(s)) {
            t.app = findApp(s);
            if (t.app >= 0 && t.size >= 0 && t.size < 4 && t.group >= 0 &&
                t.group < (int)groups.size())
                tiles.push_back(t);
        } else
            break;
    }
    if (groups.size())
        return;
    groups = {L"", L""};
    auto pin = [](S key, int size, int group = 0) {
        for (int i = 9; i < (int)apps.size(); i++)
            if (apps[i].id.find(key) != S::npos) {
                tiles.push_back({i, size, group, key.find(L"Photos_") != S::npos});
                return;
            }
    };
    tiles = {{6, 2, 0, true}, {1, 2, 0, true}};
    pin(L"WindowsCamera_", 1);
    pin(L"WindowsTerminal_", 0);
    pin(L"ScreenSketch_", 0);
    pin(L"WindowsSoundRecorder_", 0);
    pin(L"WindowsAlarms_", 0);
    tiles.push_back({4, 1, 0, false});
    pin(L"WindowsNotepad_", 1);
    tiles.push_back({2, 2, 0, true});
    pin(L"MSEdge", 1);
    pin(L"WindowsCalculator_", 1);
    tiles.push_back({3, 1, 0, false});
    pin(L"Microsoft.Paint_", 1);
    tiles.push_back({7, 3, 0, true});
    tiles.push_back({8, 2, 0, true});
    tiles.push_back({0, 2, 0, true});
    pin(L"WindowsStore_", 3, 1);
    pin(L"OneDrive.Photos_", 2, 1);
    tiles.push_back({5, 1, 1, false});
    pin(L"ZuneMusic_", 2, 0);
}
#include "HandoffTest.inl"
bool roundtrip = false, firstReady = false, backPainted = false;
HANDLE readyEvent = nullptr, childProcess = nullptr;
ULONGLONG waitStarted = 0;
void finishSwitch() {
    KillTimer(win, 4);
    if (readyEvent)
        CloseHandle(readyEvent);
    if (childProcess)
        CloseHandle(childProcess);
    readyEvent = childProcess = nullptr;
}
void signalBack(const S &name) {
    DwmFlush();
    if (auto event = OpenEvent(EVENT_MODIFY_STATE, FALSE, name.c_str())) {
        SetEvent(event);
        CloseHandle(event);
    }
}
bool launchApp(int i) {
    if (readyEvent)
        return false;
    if (i == 0) {
        ShowWindow(win, SW_HIDE);
        return true;
    }
    auto &a = apps[i];
    S path = i == 2 ? L"ms-settings:dateandtime" : a.id;
    SHELLEXECUTEINFO e{sizeof e};
    e.hwnd = win;
    e.nShow = SW_SHOWNORMAL;
    wchar_t module[32768]{};
    GetModuleFileName(nullptr, module, 32768);
    auto companion = filesystem::path(module).parent_path() / L"MetroApps.exe";
    S params;
    if (i == 1 || (i >= 6 && i <= 8)) {
        S channel =
            L"MetroReady" + to_wstring(GetCurrentProcessId()) + L"_" + to_wstring(GetTickCount64());
        readyEvent = CreateEvent(nullptr, TRUE, FALSE, channel.c_str());
        params = (i == 1 ? S(L"calendar") : a.id.substr(1)) + L" " + channel;
        if (roundtrip)
            params += L" /roundtrip";
        RECT bounds{};
        GetWindowRect(win, &bounds);
        params += L" /bounds " + to_wstring(bounds.left) + L" " + to_wstring(bounds.top) + L" " +
                  to_wstring(bounds.right - bounds.left) + L" " +
                  to_wstring(bounds.bottom - bounds.top);
        e.fMask = SEE_MASK_NOCLOSEPROCESS;
        e.lpFile = companion.c_str();
        e.lpParameters = params.c_str();
    } else if (a.pid) {
        e.fMask = SEE_MASK_IDLIST;
        e.lpIDList = a.pid.get();
    } else {
        e.lpFile = path.c_str();
    }
    if (ShellExecuteEx(&e)) {
        if (readyEvent) {
            childProcess = e.hProcess;
            if (roundtrip && childProcess)
                probe.child = GetProcessId(childProcess);
            waitStarted = GetTickCount64();
            SetTimer(win, 4, 16, nullptr);
        } else {
            if (e.hProcess)
                CloseHandle(e.hProcess);
            ShowWindow(win, SW_HIDE);
        }
        return true;
    }
    finishSwitch();
    MessageBox(win, tr(L"Could not start the app.", L"アプリを起動できませんでした。"), a.name.c_str(), MB_ICONWARNING);
    return false;
}
#include "Logo.inl"
void decodeIcon(App &a) {
    if (!a.tried) {
        a.tried = true;
        ComPtr<IShellItemImageFactory> f;
        HBITMAP b = nullptr;
        if (a.pid ? SUCCEEDED(SHCreateItemFromIDList(static_cast<PCIDLIST_ABSOLUTE>(a.pid.get()),
                                                     IID_PPV_ARGS(&f)))
                  : false) {
            if (SUCCEEDED(f->GetImage({96, 96}, SIIGBF_ICONONLY, &b))) {
                BITMAP bm{};
                GetObject(b, sizeof bm, &bm);
                a.image.reset(new Bitmap(bm.bmWidth, bm.bmHeight, PixelFormat32bppPARGB));
                BitmapData data{};
                Rect bounds(0, 0, bm.bmWidth, bm.bmHeight);
                if (a.image->LockBits(&bounds, ImageLockModeWrite, PixelFormat32bppPARGB, &data) ==
                    Ok) {
                    BITMAPINFO info{};
                    info.bmiHeader = {
                        sizeof(BITMAPINFOHEADER), bm.bmWidth, -bm.bmHeight, 1, 32, BI_RGB};
                    HDC dc = GetDC(nullptr);
                    int lines = GetDIBits(dc, b, 0, bm.bmHeight, data.Scan0, &info, DIB_RGB_COLORS);
                    ReleaseDC(nullptr, dc);
                    a.image->UnlockBits(&data);
                    if (lines != bm.bmHeight)
                        a.image.reset();
                } else
                    a.image.reset();
                DeleteObject(b);
            }
        }
    }
    if (a.image && !a.mono)
        a.mono = whiteLogo(a.image.get());
}
// Only the UI thread touches apps. Jobs carry PIDL ownership and private images.
using IconBatch = vector<pair<int, App>>;
IconBatch pendingIcons;
future<IconBatch> iconJob;
bool deferIcons = true;
void pumpIcons() {
    if (iconJob.valid()) {
        if (iconJob.wait_for(0ms) != future_status::ready) return;
        for (auto &item : iconJob.get()) {
            auto &target = apps[item.first];
            target.image = move(item.second.image);
            target.mono = move(item.second.mono);
        }
        if (IsWindowVisible(win)) InvalidateRect(win, nullptr, FALSE);
    }
    if (pendingIcons.empty()) {
        KillTimer(win, 22);
        return;
    }
    auto end = pendingIcons.begin() + min<size_t>(8, pendingIcons.size());
    IconBatch work(pendingIcons.begin(), end);
    pendingIcons.erase(pendingIcons.begin(), end);
    iconJob = async(std::launch::async, [batch = move(work)]() mutable {
        if (SUCCEEDED(OleInitialize(nullptr))) {
            for (auto &entry : batch) decodeIcon(entry.second);
            OleUninitialize();
        }
        return move(batch);
    });
}
void icon(Graphics &g, App &a, RectF r, bool original) {
    if (!a.tried) {
        if (deferIcons && a.pid) {
            pendingIcons.emplace_back(int(&a - apps.data()), a);
            a.tried = true;
            if (pendingIcons.size() == 1) SetTimer(win, 22, 48, nullptr);
        } else decodeIcon(a);
    }
    if (original && a.image)
        g.DrawImage(a.image.get(), r);
    else if (a.mono)
        g.DrawImage(a.mono.get(), r);
    else {
        Pen outline(Color(255, 255, 255), 2);
        g.DrawRectangle(&outline, r);
        g.DrawLine(&outline, r.X, r.Y + 6, r.GetRight(), r.Y + 6);
    }
}

constexpr ARGB white = 0xffffffff;
ARGB colors[] = {0xff008a9b, 0xff5133ab, 0xff0072c6, 0xffba141a,
                 0xff008a00, 0xffa000a8, 0xffd24726, 0xff006ac1};
void label(Graphics &g, S s, RectF r, float size, int align = 0,
           const wchar_t *family = L"Segoe UI Light", ARGB color = white) {
    Font f(family, size, FontStyleRegular, UnitPixel);
    SolidBrush b(color);
    StringFormat sf;
    sf.SetAlignment((StringAlignment)align);
    sf.SetLineAlignment(StringAlignmentCenter);
    sf.SetFormatFlags(StringFormatFlagsNoWrap);
    sf.SetTrimming(StringTrimmingEllipsisCharacter);
    g.DrawString(s.c_str(), -1, &f, r, &sf, &b);
}
void fill(Graphics &g, RectF r, ARGB c) {
    SolidBrush b(c);
    g.FillRectangle(&b, r);
}
int hit(vector<Box> &v, PointF p) {
    for (auto &b : v)
        if (b.r.Contains(p))
            return b.i;
    return -1;
}
float leftEdge() { return min(126.25f, W * .08768f); }
void layout() {
    boxes.clear();
    heads.clear();
    float x = leftEdge() - scroll;
    if (!all) {
        int rows = clamp(int((H - 266) / 67.5f), 4, 12);
        float top = H >= 805 ? 181.25f : 145.f;
        rows -= rows % 2;
        for (int j = 0; j < (int)groups.size(); j++) {
            vector<int> used;
            int width = 0;
            for (int i = 0; i < (int)tiles.size(); i++) {
                auto &t = tiles[i];
                if (t.group != j)
                    continue;
                int w[] = {1, 2, 4, 4}, h[] = {1, 2, 2, 4};
                int a = w[t.size], b = h[t.size];
                for (int k = 0;; k++) {
                    int columns = j == 1 ? 4 : 12;
                    int col = k / (rows * columns) * columns + k % columns,
                        row = k / columns % rows;
                    if (col % columns + a > columns || row + b > rows)
                        continue;
                    if (a > 1 && (col % 2 || row % 2))
                        continue;
                    if ((int)used.size() < col + a)
                        used.resize(col + a);
                    int mask = ((1 << b) - 1) << row;
                    bool free = true;
                    for (int u = col; u < col + a; u++)
                        if (used[u] & mask)
                            free = false;
                    if (!free)
                        continue;
                    for (int u = col; u < col + a; u++)
                        used[u] |= mask;
                    boxes.push_back(
                        {i, {x + 67.5f * col, top + 67.5f * row, 67.5f * a - 8, 67.5f * b - 8}});
                    width = max(width, col + a);
                    break;
                }
            }
            float span = max(190.f, width * 67.5f - 8);
            heads.push_back({j, {x, top - 43, span, 42}});
            x += span + 59.f;
        }
    } else {
        int rows = max(1, int((H - 240) / 58)), n = 0;
        S last;
        const auto needle = lower(query);
        for (int pass = 0; pass < (byType ? 2 : 1); pass++)
            for (int i : alphabetical) {
                auto &a = apps[i];
                bool pkg = a.id.find(L'!') != S::npos;
                if (byType && pkg != bool(pass))
                    continue;
                if (!needle.empty() && lower(a.name + L" " + a.id).find(needle) == S::npos)
                    continue;
                S category = byType ? (pkg ? tr(L"Packaged", L"パッケージ") : tr(L"Desktop / System", L"デスクトップ / システム"))
                                    : a.name.substr(0, 1);
                if (category != last && byType && n) {
                    x += 275;
                    n = 0;
                }
                if (!n || category != last) {
                    if (!n || byType)
                        heads.push_back({-1, {x, 117, 265, 40}, category});
                    last = category;
                }
                boxes.push_back({i, {x, 165.f + 58 * n, 268, 53}});
                if (++n == rows) {
                    n = 0;
                    x += 275;
                }
            }
        if (n)
            x += 275;
    }
    limit = max(0.f, x + scroll - W + leftEdge());
    if (scroll > limit + 0.01f) {
        scroll = limit;
        layout();
        return;
    }
    focusIndex = clamp(focusIndex, 0, max(0, (int)boxes.size() - 1));
}
unique_ptr<Bitmap> wallpaper;
void updateWallpaper() {
    wchar_t path[32768]{};
    if (!SystemParametersInfo(SPI_GETDESKWALLPAPER, 32768, path, 0) || !path[0]) {
        wallpaper.reset();
        return;
    }
    Image source(path);
    if (source.GetLastStatus() != Ok || !source.GetHeight())
        return;
    auto thumb = make_unique<Bitmap>(512, 288, PixelFormat32bppPARGB);
    Graphics canvas(thumb.get());
    if (canvas.DrawImage(&source, 0, 0, 512, 288) == Ok)
        wallpaper = move(thumb);
}
SYSTEMTIME now{};
S summary[9], forecast;
ULONGLONG checkedAt = 0;
void refreshProviders() {
    if (test || (checkedAt && GetTickCount64() - checkedAt < 900000))
        return;
    checkedAt = GetTickCount64();
    wchar_t exe[32768]{};
    GetModuleFileName(nullptr, exe, 32768);
    auto helper = filesystem::path(exe).parent_path() / L"MetroApps.exe";
    if (roundtrip)
        return;
    for (int app : {6, 7, 8}) {
        if (app == 6 && GetFileAttributes((file.parent_path() / L"mail-server.json").c_str()) ==
                            INVALID_FILE_ATTRIBUTES)
            continue;
        if (!any_of(tiles.begin(), tiles.end(), [=](auto &t) { return t.live && t.app == app; }))
            continue;
        auto path = file.parent_path() / (app == 6   ? L"mail-tile.bin"
                                          : app == 7 ? L"weather.txt"
                                                     : L"news.txt");
        error_code ec;
        auto stamp = filesystem::last_write_time(path, ec);
        if (!ec && filesystem::file_time_type::clock::now() - stamp < std::chrono::minutes(15))
            continue;
        ShellExecute(nullptr, L"open", helper.c_str(),
                     app == 6   ? L"refresh mail"
                     : app == 7 ? L"refresh weather"
                                : L"refresh news",
                     nullptr, SW_HIDE);
    }
}
#include "Marks.inl"
#include "Live.inl"
#include "MailTile.inl"
void summaries() {
    letters.clear();
    if (!test && !roundtrip &&
        any_of(tiles.begin(), tiles.end(), [](auto &t) { return t.live && t.app == 6; }))
        readLetters(file.parent_path() / L"mail-tile.bin");
    wchar_t today[30]{};
    SYSTEMTIME st;
    GetLocalTime(&st);
    swprintf_s(today, L"%04d%02d%02d.txt", st.wYear, st.wMonth, st.wDay);
    forecast.clear();
    for (int i : {1, 7, 8}) {
        if (roundtrip && i == 1)
            continue;
        summary[i].clear();
        wifstream in(file.parent_path() / (i == 1   ? today
                                           : i == 7 ? L"weather.txt"
                                                    : L"news.txt"),
                     ios::binary);
        in.imbue(locale(locale::classic(), new codecvt_utf8_utf16<wchar_t>));
        S line;
        if (getline(in, line))
            summary[i] = line.substr(0, line.find_first_of(L"\t\r"));
        if (i == 8) {
            readStories(in, line);
        }
        if (i == 7 && getline(in, line)) {
            forecast = line.substr(0, 17) + L"  JST";
            // The feed is in Japan time, even if the Windows clock uses another zone.
            FILETIME utc{};
            GetSystemTimeAsFileTime(&utc);
            ULARGE_INTEGER ticks{};
            ticks.LowPart = utc.dwLowDateTime;
            ticks.HighPart = utc.dwHighDateTime;
            auto japanDate = [&](int offset) {
                ULARGE_INTEGER local{};
                local.QuadPart = ticks.QuadPart + (9 + 24 * offset) * 36000000000ULL;
                FILETIME time{local.LowPart, local.HighPart};
                SYSTEMTIME day{};
                FileTimeToSystemTime(&time, &day);
                wchar_t date[20]{};
                swprintf_s(date, L"%04d-%02d-%02d", day.wYear, day.wMonth, day.wDay);
                return S(date);
            };
            auto current = japanDate(0), nextDay = japanDate(1);
            for (int n = 0; n < 7 && getline(in, line); ++n) {
                if (line.size() <= 10)
                    continue;
                S date = line.substr(0, 10);
                if (date == current || date == nextDay)
                    forecast +=
                        S(date == current ? tr(L"\n\nToday\n", L"\n\n今日\n") : tr(L"\n\nTomorrow\n", L"\n\n明日\n")) + line.substr(10);
            }
        }
    }
}
void update() {
    SYSTEMTIME t;
    GetLocalTime(&t);
    if (t.wMinute != now.wMinute || t.wHour != now.wHour || t.wDay != now.wDay || !now.wYear) {
        now = t;
        summaries();
        refreshProviders();
        if (any_of(tiles.begin(), tiles.end(), [](auto &t) { return t.app == 0 && t.live; }))
            updateWallpaper();
        flip = GetTickCount64();
        SetTimer(win, 2, 16, nullptr);
        InvalidateRect(win, nullptr, FALSE);
    }
}

bool nativeList = false;
void drawTile(Graphics &g, Box b, bool selected) {
    RectF r = b.r;
    int i = all ? b.i : tiles[b.i].app;
    App &a = apps[i];
    bool live = !all && tiles[b.i].live;
    if (down == b.i && !drag)
        r.Inflate(-3, -3);
    auto state = g.Save();
    g.SetClip(r);
    bool compactTile = r.Width < 100;
    RectF face = r;
    if (all) {
        face.Width = 53;
        if (hover == b.i)
            fill(g, r, 0x35ffffff);
    }
    ARGB palette[] = {0xff00899a, 0xff5133ab, 0xff008299, 0xff5133ab, 0xff2672ec,
                      0xff0050ef, 0xff0078c8, 0xff2672ec, 0xffb91d47};
    bool storeTile = a.id.find(L"WindowsStore_") != S::npos;
    ARGB tint = storeTile ? 0xff008a00 : i < 9 ? palette[i] : colors[(i * 5 + 2) % 8];
    Color base(tint);
    LinearGradientBrush surface(face, base,
                                Color(255, (BYTE)min(255, base.GetR() + 12),
                                      (BYTE)min(255, base.GetG() + 18),
                                      (BYTE)min(255, base.GetB() + 22)),
                                0.f);
    g.FillRectangle(&surface, face);
    if (i == 0 && wallpaper && live)
        g.DrawImage(wallpaper.get(), face);
    if (all)
        label(g, a.name, {r.X + 62, r.Y, r.Width - 65, 53}, 15, 0, L"Segoe UI");
    bool photo = live && a.id.find(L"Photos_") != S::npos && !photos.empty();
    bool news = live && i == 8 && !compactTile && !headlines.empty();
    bool mail = live && i == 6 && !compactTile && !letters.empty();
    if (mail)
        mailPanel(g, r);
    else if (photo || news) {
        rotatingPanel(g, r, news);
    } else if (live && !compactTile && i == 7 && !summary[i].empty()) {
        weatherPanel(g, r);
    } else if (live && (i == 1 || i == 2)) {
        wchar_t buf[64];
        GetDateFormatEx(tr(L"en-US", L"ja-JP"), 0, &now, L"dddd", buf, 64, nullptr);
        float offset = reduced ? 0.f : max(0.f, 1 - (GetTickCount64() - flip) / 420.f) * r.Height;
        RectF text = r;
        text.Y += offset;
        if (i == 1) {
            if (r.Width > 200 && !summary[1].empty())
                label(g, summary[1], {r.X + 10, r.Y + 6, r.Width - 110, 49}, 16);
            float sz = compactTile ? 29.f : min(72.f, r.Height * .55f);
            label(g, to_wstring(now.wDay), {r.X, text.Y, r.Width - 9, sz + 10}, sz, 2);
            label(g, S(buf),
                  {r.X, text.Y + sz + 3, r.Width - 10, 21}, compactTile ? 10.f : 13.f, 2);
            if (!compactTile)
                label(g, L"\uE787", {r.X + 9, text.Y + r.Height - 36, 33, 30}, 21, 1,
                      L"Segoe MDL2 Assets");
        } else {
            swprintf_s(buf, L"%02d:%02d", now.wHour, now.wMinute);
            label(g, buf, text, min(r.Width * .31f, r.Height * .53f), 1);
        }
    } else {
        float size = all ? 40.f : min(face.Width, face.Height) * .52f;
        RectF img(face.X + (face.Width - size) / 2,
                  face.Y + (face.Height - size) / 2 - (all || compactTile ? 0 : 6), size, size);
        if (i >= 9 && !storeTile) {
            if (!glyph(g, face, a, tint, all && nativeList))
                icon(g, a, img, all && nativeList);
        } else if (storeTile || i == 6 || i == 8)
            metroMark(g, face, i, tint);
        else if (i < 9 || !a.image) {
            const wchar_t *symbols[] = {L"\uE7F4", L"\uE787", L"\uE823", L"\uE713", L"\uE838",
                                        L"\uE912", L"\uE715", L"\uE706", L"\uE900"};
            if (i != 0 || !wallpaper || !live)
                label(g, i < 9 ? symbols[i] : L"\uE71D",
                      {face.X, face.Y, face.Width, face.Height - (all || compactTile ? 0 : 12)},
                      size * .73f, 1, L"Segoe MDL2 Assets");
        }
    }
    if (!all && !compactTile && !(live && i == 1) && !news && !mail) {
        if (i == 0 || photo)
            fill(g, {r.X, r.GetBottom() - 30, r.Width, 30}, 0x65000000);
        label(g, a.name, {r.X + 8, r.GetBottom() - 29, r.Width - 13, 26}, 13, 0, L"Segoe UI");
    }
    g.Restore(state);
    if (hover == b.i || selected) {
        Pen pen(Color(selected ? white : 0x99ffffff), 2);
        r.Inflate(-1, -1);
        g.DrawRectangle(&pen, r);
    }
}
#include "Motion.inl"
bool keyboard = false;
int direction = 0;
bool firstTransitionFrame = false;
HBITMAP previousFrame = nullptr, slideFrame = nullptr;
void discardSlide() {
    if (slideFrame) DeleteObject(slideFrame);
    slideFrame = nullptr;
}
int frameWidth = 0, frameHeight = 0;
void discardFrame() {
    discardSlide();
    if (previousFrame)
        DeleteObject(previousFrame);
    previousFrame = nullptr;
}
bool captureFrame = false;
const wchar_t *outputPath = L"test.png";
void snapshot(HDC rendered) {
    HDC dc = rendered;
    HDC dst = CreateCompatibleDC(dc);
    auto bitmap = CreateCompatibleBitmap(dc, 1152, 648);
    auto old = SelectObject(dst, bitmap);
    SetStretchBltMode(dst, HALFTONE);
    StretchBlt(dst, 0, 0, 1152, 648, dc, 0, 0, int(W * dpi), int(H * dpi), SRCCOPY);
    SelectObject(dst, old);
    CLSID png{0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
    {
        Bitmap snap(bitmap, nullptr);
        snap.Save(outputPath, &png);
    }
    DeleteObject(bitmap);
    DeleteDC(dst);
}
#include "Power.inl"
void paint() {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(win, &ps);
    RECT rc;
    GetClientRect(win, &rc);
    HDC mem = CreateCompatibleDC(dc);
    const bool sameSize = frameWidth == rc.right && frameHeight == rc.bottom;
    // A slide moves two opaque surfaces. Do not re-enumerate or repaint icons per frame.
    if (direction && slideFrame && previousFrame && sameSize && !captureFrame) {
        auto age = GetTickCount64() - opened;
        if (age < 370) {
            int dy = int(rc.bottom * ease(age / 370.f)) * direction;
            auto original = SelectObject(mem, previousFrame);
            BitBlt(dc, 0, -dy, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
            SelectObject(mem, slideFrame);
            BitBlt(dc, 0, direction * rc.bottom - dy, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
            SelectObject(mem, original);
            DeleteDC(mem);
            EndPaint(win, &ps);
            return;
        }
        direction = 0;
    }
    discardSlide();
    HBITMAP bmp = nullptr;
    if (!direction && sameSize && previousFrame) {
        bmp = previousFrame;
        previousFrame = nullptr;
    } else {
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), rc.right, -rc.bottom, 1, 32, BI_RGB};
        void *bits = nullptr;
        bmp = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!bmp) bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
    }
    auto old = SelectObject(mem, bmp);
    {
        Graphics g(mem);
        g.ScaleTransform(dpi, dpi);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        g.Clear(Color(0xff16034e));
        auto ribbons = g.Save();
        g.TranslateTransform(-scroll * .08f, 0);
        g.ScaleTransform(W / 1440, H / 810);
        const float curves[][8] = {{638, 686, 784, 937, 720, 751, 775, 938},
                                   {734, 698, 768, 977, 793, 724, 826, 936},
                                   {791, 737, 755, 942, 862, 768, 802, 942},
                                   {875, 777, 803, 954, 915, 812, 785, 911},
                                   {925, 808, 821, 936, 960, 869, 806, 937}};
        int ribbonNumber = 0;
        for (auto &v : curves) {
            GraphicsPath ribbon;
            ribbon.AddBezier(v[0], -6.f, v[1], 235.f, v[2], 285.f, v[3], 345.f);
            ribbon.AddBezier(v[3], 345.f, v[7], 311.f, v[6], 244.f, 1010.f, 378.f);
            ribbon.AddBezier(1010.f, 378.f, v[6], 203.f, v[5], 123.f, v[4], -6.f);
            ribbon.CloseFigure();
            LinearGradientBrush silk(PointF(v[0], 0), PointF(950, 380),
                                     Color(ribbonNumber++ == 0 ? 0x473f2590 : 0x206745aa),
                                     Color(0x0c9262bc));
            g.FillPath(&silk, &ribbon);
        }
        g.Restore(ribbons);
        float x = leftEdge();
        label(g, all ? tr(L"Apps", L"アプリ") : tr(L"Start", L"スタート"), {x - 7, 36, 305, 89}, 52, 0, tr(L"Segoe UI Light", L"Yu Gothic UI Light"));
        float avatar = W - 183;
        label(g, user, {avatar - 255, 57, 246, 47}, 23, 2);
        fill(g, {avatar, 61, 42, 42}, 0xff464646);
        SolidBrush person{Color(white)};
        g.FillEllipse(&person, RectF(avatar + 13, 66, 16, 18));
        g.FillEllipse(&person, RectF(avatar + 6, 83, 30, 25));
        fill(g, {avatar, 103, 42, 7}, 0xff16034e);
        label(g, L"\uE721", {W - 78, 55, 55, 55}, 22, 1, L"Segoe MDL2 Assets");
        if (all) {
            label(g, byType ? tr(L"by type ⌄", L"種類順 ⌄") : tr(L"by name ⌄", L"名前順 ⌄"), {x + 185, 50, 155, 50}, 18);
            if (query.size())
                label(g, query, {x + 332, 45, max(90.f, W - 2 * x - 705), 55}, 22);
        }
        layout();
        float age = float(GetTickCount64() - opened);

        auto st = g.Save();

        for (auto &b : heads)
            label(g, all ? b.title : edit == b.i ? editing + L"│" : groups[b.i], b.r, 21);
        for (int k = 0; k < (int)boxes.size(); k++) {
            auto b = boxes[k];
            if (b.r.GetRight() > 0 && b.r.X < W) {
                if (!direction && !reduced && age < 460 && !all) {
                    float step = 1 - clamp((age - 95 * max(0.f, b.r.X / W)) / 350.f, 0.f, 1.f);
                    step = step * step * step;
                    b.r.X += step * (95 + b.r.X * .13f);
                    b.r.Inflate(-step * b.r.Width * .04f, -step * b.r.Height * .04f);
                }
                drawTile(g, b, keyboard && k == focusIndex);
            }
        }
        if (all && boxes.empty())
            label(g, tr(L"No matching apps", L"一致するアプリがありません"), {x, 160, 400, 60}, 20);
        g.Restore(st);
        if (drag && down >= 0) {
            for (auto b : boxes)
                if (b.i == down) {
                    b.r.X = mouse.X - b.r.Width / 2;
                    b.r.Y = mouse.Y - b.r.Height / 2;
                    drawTile(g, b, true);
                }
        }
        Pen p(Color(white), 2);
        g.DrawEllipse(&p, x, H - 70, 29.f, 29.f);
        label(g, all ? L"\uE74A" : L"\uE74B", {x, H - 70, 29, 29}, 17, 1, L"Segoe MDL2 Assets");
        if (limit)
            fill(g, {W * scroll / (W + limit), H - 6, W * W / (W + limit), 6}, 0x85ffffff);
        Power::draw(g);
        motion.render(g);
    }

    if (direction && firstTransitionFrame) {
        opened = GetTickCount64();
        firstTransitionFrame = false;
        SetTimer(win, 2, 16, nullptr);
    }
    float progress = ease((GetTickCount64() - opened) / 370.f);
    bool transitioning = direction && previousFrame && progress < 1 && frameWidth == rc.right &&
                         frameHeight == rc.bottom;
    if (transitioning && !captureFrame) {
        SelectObject(mem, old);
        slideFrame = bmp;
        auto original = SelectObject(mem, previousFrame);
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, original);
        DeleteDC(mem);
        EndPaint(win, &ps);
        return;
    }
    if (transitioning) {
        HDC source = CreateCompatibleDC(dc);
        auto prev = SelectObject(source, previousFrame);
        int dy = int(rc.bottom * progress) * direction;
        BitBlt(mem, 0, direction * rc.bottom - dy, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        BitBlt(mem, 0, -dy, rc.right, rc.bottom, source, 0, 0, SRCCOPY);
        SelectObject(source, prev);
        DeleteDC(source);
    }
    if (captureFrame) {
        snapshot(mem);
        captureFrame = false;
    }
    BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    if (transitioning)
        DeleteObject(bmp);
    else {
        direction = 0;
        discardFrame();
        previousFrame = bmp;
        frameWidth = rc.right;
        frameHeight = rc.bottom;
    }
    DeleteDC(mem);
    EndPaint(win, &ps);
}

void refresh() { InvalidateRect(win, nullptr, FALSE); }
void view(bool list) {
    discardSlide();
    direction =
        (!reduced && IsWindowVisible(win) && list != all && previousFrame) ? (list ? 1 : -1) : 0;
    firstTransitionFrame = direction != 0;
    all = list;
    query.clear();
    scroll = 0;
    focusIndex = 0;
    edit = hover = down = -1;
    drag = pan = keyboard = false;
    opened = GetTickCount64();
    SetTimer(win, 2, 16, nullptr);
    refresh();
}
int raiseAttempts = 0;
void report(const char *);
bool metroRaised(HWND h) {
    return GetForegroundWindow() == h && GetFocus() == h && !IsIconic(h) &&
           (GetWindowLongPtr(h, GWL_EXSTYLE) & WS_EX_TOPMOST);
}
void raiseMetro(HWND h) {
    if (IsIconic(h))
        ShowWindow(h, SW_RESTORE);
    if (!SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0,
                      SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW | SWP_NOACTIVATE))
        report("raise-position-failed");
    if (!SetForegroundWindow(h))
        report("raise-foreground-denied");
    if (GetForegroundWindow() == h)
        SetFocus(h);
}
void show(bool returning = false) {
    POINT pt;
    if (returning) {
        RECT app{};
        GetWindowRect(GetForegroundWindow(), &app);
        pt = {(app.left + app.right) / 2, (app.top + app.bottom) / 2};
    } else
        GetCursorPos(&pt);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfo(MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY), &mi);
    RECT r = mi.rcMonitor;
    view(false);
    direction = 0;
    nextSlide = GetTickCount64() + 7500;
    if (IsIconic(win))
        ShowWindow(win, SW_RESTORE);
    if (!SetWindowPos(win, HWND_TOPMOST, r.left, r.top, r.right - r.left, r.bottom - r.top,
                      SWP_SHOWWINDOW | SWP_NOACTIVATE))
        report("show-position-failed");
    if (!SetForegroundWindow(win))
        report("show-foreground-denied");
    if (!(GetWindowLongPtr(win, GWL_EXSTYLE) & WS_EX_TOPMOST)) {
        report("show-topmost-missing");
        // Show Desktop may undo the z-order change during activation.
        SetWindowPos(win, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE);
    }
    if (GetForegroundWindow() == win)
        SetFocus(win);
    raiseAttempts = 0;
    if (!test)
        SetTimer(win, 9, 65, nullptr);
    summaries();
    update();
    SetTimer(win, 1, 1000, nullptr);
}
#include "Integration.inl"
#include "NativeProbe.inl"
void notifyStart(WPARAM source) { PostMessage(win, toggle, source, 0); }
#include "ShellInput.inl"
constexpr wchar_t inputRequest[] = L"MetroStart81.InputRequested";
InputLease lease;
void releaseLocal() {
    if (kb)
        UnhookWindowsHookEx(kb);
    if (mh)
        UnhookWindowsHookEx(mh);
    kb = mh = nullptr;
    gesture = {};
    clicked = false;
    KillTimer(win, 3);
}
bool installedInput(DWORD pid) {
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process)
        return false;
    wchar_t path[32768]{}, base[32768]{};
    DWORD size = 32768;
    DWORD len = GetEnvironmentVariable(L"ProgramFiles", base, 32768);
    bool match =
        len && len < 32768 && QueryFullProcessImageName(process, 0, path, &size) &&
        !_wcsicmp(path, (filesystem::path(base) / L"MetroStart81" / L"MetroInput.exe").c_str());
    CloseHandle(process);
    return match;
}
void hooks(bool on) {
    releaseLocal();
    integrated = false;
    lease = {};
    KillTimer(win, 13);
    RemoveProp(win, inputRequest);
    if (on) {
        locate();
        kb = SetWindowsHookEx(WH_KEYBOARD_LL, keyhook, GetModuleHandle(nullptr), 0);
        mh = SetWindowsHookEx(WH_MOUSE_LL, mousehook, GetModuleHandle(nullptr), 0);
        if (!kb || !mh) {
            hooks(false);
            MessageBox(win, tr(L"Could not register input hooks.", L"入力フックを登録できません。"), L"MetroStart", MB_ICONWARNING);
        } else {
            integrated = true;
            if (!test)
                SetProp(win, inputRequest, reinterpret_cast<HANDLE>(1));
            SetTimer(win, 3, 2500, nullptr);
        }
    }
}
void menu(PointF p) {
    if (catalogPending)
        return;
    layout();
    int i = hit(boxes, p), j = hit(heads, p);
    HMENU m = CreatePopupMenu();
    auto add = [&](int id, S title, bool check = false) {
        AppendMenu(m, MF_STRING | (check ? MF_CHECKED : 0), id, title.c_str());
    };
    if (i >= 0) {
        if (all)
            add(1, tr(L"Pin to Start", L"スタート画面にピン留め"));
        else {
            add(2, tr(L"Unpin from Start", L"スタート画面からピン留めを外す"));
            for (int k = 0; k < 4; k++) {
                const wchar_t *names[] = {tr(L"Small", L"小"), tr(L"Medium", L"中"), tr(L"Wide", L"横長"), tr(L"Large", L"大")};
                add(3 + k, names[k], tiles[i].size == k);
            }
            if (tiles[i].app <= 2 || tiles[i].app == 6 || tiles[i].app == 7 || tiles[i].app == 8 ||
                apps[tiles[i].app].id.find(L"Photos_") != S::npos)
                add(7, tr(L"Live tile", L"ライブ タイル"), tiles[i].live);
            for (int k = 0; k < (int)groups.size(); k++)
                add(100 + k, tr(L"Move to ", L"移動先　") + (groups[k].empty() ? to_wstring(k + 1) : groups[k]),
                    tiles[i].group == k);
        }
    }
    if (j >= 0) {
        add(8, tr(L"Name group", L"グループ名の変更"));
        if (groups.size() > 1 &&
            none_of(tiles.begin(), tiles.end(), [&](auto &t) { return t.group == j; }))
            add(13, tr(L"Delete empty group", L"空のグループを削除"));
    }
    if (all)
        add(14, tr(L"Use original icons in Apps", L"一覧に元のアプリアイコンを使用"), nativeList);
    add(9, tr(L"New group", L"新しいグループ"));
    add(10, all ? tr(L"Start", L"スタート") : tr(L"All apps", L"すべてのアプリ"));
    add(11,
        lease.owner ? tr(L"Use Windows key and Start button (helper connected)", L"Windows キーとスタート ボタンを統合（補助 EXE 接続中）")
                    : tr(L"Use Windows key and Start button", L"Windows キーとスタート ボタンを統合"),
        integrated);
    HMENU languages = CreatePopupMenu();
    AppendMenu(languages, MF_STRING, 30, tr(L"Use Windows language", L"Windows の表示言語"));
    AppendMenu(languages, MF_STRING, 31, L"English");
    AppendMenu(languages, MF_STRING, 32, L"日本語");
    CheckMenuRadioItem(languages, 30, 32, 30 + language, MF_BYCOMMAND);
    AppendMenu(m, MF_POPUP, reinterpret_cast<UINT_PTR>(languages), L"Language / 言語");
    add(12, tr(L"Exit MetroStart", L"MetroStart を終了"));
    POINT pt;
    GetCursorPos(&pt);
    int a = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, win, nullptr);
    DestroyMenu(m);
    if (!a)
        return;
    if (a >= 30 && a <= 32) {
        DWORD choice = a - 30;
        if (RegSetKeyValueW(HKEY_CURRENT_USER, languageKey, L"Language", REG_DWORD,
                            &choice, sizeof(choice)) != ERROR_SUCCESS) {
            MessageBox(win, tr(L"Could not save language.", L"言語を保存できませんでした。"), L"MetroStart", MB_ICONWARNING);
            return;
        }
        language = choice;
        auto local = builtins();
        for (size_t index = 0; index < local.size(); ++index)
            apps[index].name = local[index].name;
        sortCatalog();
        view(all);
        return;
    }
    if (a == 14)
        nativeList = !nativeList;
    if (a == 1) {
        auto it = find_if(tiles.begin(), tiles.end(), [&](auto &t) { return t.app == i; });
        if (it == tiles.end())
            tiles.push_back({i, 1, (int)groups.size() - 1, true});
        view(false);
        layout();
        for (auto &b : boxes)
            if (tiles[b.i].app == i)
                scroll = clamp(b.r.X - leftEdge(), 0.f, limit);
    }
    if (a == 2)
        tiles.erase(tiles.begin() + i);
    if (a >= 3 && a <= 6)
        tiles[i].size = a - 3;
    if (a == 7) {
        checkedAt = 0;
        tiles[i].live = !tiles[i].live;
        if (tiles[i].app == 6) {
            summaries();
            refreshProviders();
        }
        if (!tiles[i].app && tiles[i].live)
            updateWallpaper();
    }
    if (a >= 100)
        tiles[i].group = a - 100;
    if (a == 8) {
        edit = j;
        editing.clear();
    }
    if (a == 9) {
        view(false);
        edit = (int)groups.size();
        groups.push_back(tr(L"New group", L"新しいグループ"));
        editing.clear();
        layout();
        scroll = limit;
    }
    if (a == 13) {
        groups.erase(groups.begin() + j);
        for (auto &t : tiles)
            if (t.group > j)
                --t.group;
    }
    if (a == 10)
        view(!all);
    if (a == 11)
        hooks(!integrated);
    if (a == 12) {
        DestroyWindow(win);
        return;
    }
    save();
    refresh();
}
void moveScroll(float dx) {
    scroll = clamp(scroll + dx, 0.f, limit);
    refresh();
}
void dimensions() {
    RECT r;
    GetClientRect(win, &r);
    dpi = clamp(r.bottom / 810.f, 0.8f, 1.4f) * max(1.f, GetDpiForWindow(win) / 144.f);
    W = r.right / dpi;
    H = r.bottom / dpi;
    if (H < 540) {
        dpi = r.bottom / 540.f;
        H = 540;
        W = r.right / dpi;
    }
}
// Workers own their results until the UI thread consumes the future.
future<vector<App>> appJob;
future<decltype(photos)> photoJob;
ULONGLONG entryTick, inputTick, helperTick, catalogTick, photoTick;
atomic<ULONGLONG> enumMs{}, photoMs{};
void startCatalog() {
    appJob = async(std::launch::async, [] {
#ifdef METRO_START_CHECK
        Sleep(1500); // Simulate a slow shell in the isolated test.
#endif
        auto list = builtins();
        auto begin = GetTickCount64();
        if (SUCCEEDED(OleInitialize(nullptr))) {
            bool ok = enumerateApps(list);
            OleUninitialize();
            if (!ok)
                list.clear();
        } else
            list.clear();
        enumMs = GetTickCount64() - begin;
        return list;
    });
}
void pollStartup(HWND h) {
    if (photoJob.valid() && photoJob.wait_for(0ms) == future_status::ready) {
        photos = photoJob.get();
        photoTick = GetTickCount64();
        refresh();
    }
    if (appJob.valid() && appJob.wait_for(0ms) == future_status::ready &&
        GetCapture() != h && motion.id < 0 && !readyEvent && edit < 0) {
        auto list = appJob.get();
        if (list.empty()) {
            KillTimer(h, 14);
            SetTimer(h, 15, 5000, nullptr);
            return;
        }
        apps.swap(list);
        sortCatalog();
        groups.clear();
        tiles.clear();
        load();
        catalogPending = false;
        hover = down = -1;
        layout();
        refresh();
        catalogTick = GetTickCount64();
    }
    if (!appJob.valid() && !photoJob.valid()) {
        if (integrated && !helperTick && GetTickCount64() - entryTick < 5000)
            return;
        KillTimer(h, 14);
        auto relative = [](ULONGLONG tick) { return tick ? LONGLONG(tick - entryTick) : -1LL; };
#ifdef METRO_START_CHECK
        ofstream log(file.parent_path() / L"startup-test.log", ios::app);
#else
        ofstream log(file.parent_path() / L"startup-times.log", ios::app);
#endif
        log << "pid=" << GetCurrentProcessId() << " entry-uptime-ms=" << entryTick
            << " input-ms=" << relative(inputTick) << " helper-ms=" << relative(helperTick)
            << " enum-duration-ms=" << enumMs.load() << " catalog-ready-ms=" << relative(catalogTick)
            << " apps=" << apps.size() << " photo-duration-ms=" << photoMs.load()
            << " photos-ready-ms=" << relative(photoTick) << endl;
    }
}
void beginStartup(HWND h) {
    startCatalog();
    photoJob = async(std::launch::async, [] {
        decltype(photos) result;
        auto begin = GetTickCount64();
        loadPhotos(result);
        photoMs = GetTickCount64() - begin;
        return result;
    });
    SetTimer(h, 14, 80, nullptr);
}
LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    PointF p(GET_X_LPARAM(l) / dpi, GET_Y_LPARAM(l) / dpi);
    if ((motion.id >= 0 || readyEvent) && (msg == WM_LBUTTONDOWN || msg == WM_RBUTTONUP ||
                                           msg == WM_CHAR || (msg == WM_KEYDOWN && w != VK_ESCAPE)))
        return 0;
    if (msg == WM_SYSKEYDOWN && w == VK_F10 && !(l & (1LL << 29)))
        msg = WM_KEYDOWN;
    if (slideFrame && (msg == WM_CHAR || msg == WM_KEYDOWN || msg == WM_LBUTTONDOWN ||
                       msg == WM_RBUTTONUP || msg == WM_MOUSEWHEEL || msg == WM_MOUSEHWHEEL)) {
        discardSlide();
        direction = 0;
        refresh();
    }
    if (Power::input(h, msg, w, l, p))
        return 0;
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_SIZE:
        if (win && w != SIZE_MINIMIZED)
            dimensions();
        return 0;
    case WM_DPICHANGED:
    case WM_DISPLAYCHANGE:
        if (IsWindowVisible(h))
            PostMessage(h, WM_APP + 2, 0, 0);
        return 0;
    case WM_APP + 2:
        show();
        return 0;
    case WM_PAINT:
        if (win)
            paint();
        return 0;
    case WM_SHOWWINDOW:
        if (!w)
            Power::close();
        report(w ? "shown" : "hidden");
        if (!w) {
            KillTimer(h, 9);
            SetWindowPos(h, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
        if (!w) {
            finishSwitch();
            discardFrame();
            direction = 0;
            motion.id = -1;
            motion.reverse = false;
            KillTimer(h, 1);
            KillTimer(h, 2);
        }
        break;
    case WM_ACTIVATEAPP:
        if (!w && !test && !readyEvent)
            ShowWindow(h, SW_HIDE);
        break;
    case WM_APP + 5:
        finishSwitch();
        show(true);
        motion.returnToTile(int(w));
        refresh();
        UpdateWindow(win);
        DwmFlush();
        report("return-frame-painted");
        report(GetForegroundWindow() == win ? "focus-ok" : "focus-denied");
        backPainted = true;
        if (roundtrip)
            SetTimer(h, 6, 700, nullptr);
        return 1;
    case WM_APP + 3:
        if (!integrated)
            hooks(true);
        if (!w)
            show();
        return 0;
    case WM_APP + 9:
        return lease.owner ? 1 : integrated ? 2 : 3;
    case WM_APP + 8:
        if (!integrated)
            return 0;
        if (!w) {
            if (lease.owner) {
                report("input-helper-offline");
                hooks(true);
            }
        } else {
            const bool first = !lease.owner;
            if (first && !installedInput(DWORD(w)))
                return 0;
            if (!lease.accept(DWORD(w), GetTickCount64()))
                return 0;
            if (first) {
                helperTick = GetTickCount64();
                releaseLocal();
                report("input-helper-active");
            }
            if (!SetTimer(h, 13, InputLease::timeout, nullptr))
                hooks(true);
        }
        return 0;
    case WM_APP + 7:
        if ((w == 3 || w == 0) && !integrated && diagnostic.is_open())
            hooks(true);
        report(w == 1   ? "input-helper-elevated"
               : w == 2 ? "input-helper-normal"
               : w == 3 ? "input-helper-exit"
                        : "input-helper-error");
        return 0;
    case WM_APP + 6:
        report(w == 1   ? "stale-win-reset"
               : w == 2 ? "win-up-unpaired"
               : w == 3 ? "win-up-chord"
               : w == 4 ? "win-up-modified"
               : w == 5 ? "win-up-alone"
                        : "mask-send-failed");
        return 0;
    case WM_APP + 4:
        if (w == 68 && diagnostic.is_open())
            SetTimer(h, 12, 650, nullptr);
        report(w == 69 ? "win-e" : w == 82 ? "win-r" : w == 68 ? "win-d" : "win-down");
        return 0;
    case toggle: {
        HWND prior = GetForegroundWindow();
        if (diagnostic.is_open() && (w == 1 || w == 2)) {
            wchar_t cls[64]{};
            GetClassName(prior, cls, 64);
            report(!prior || prior == win || !wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW") ||
                           !wcscmp(cls, L"Shell_TrayWnd")
                       ? "from-shell-or-start"
                       : "from-other-window");
            if (!IsWindowVisible(h) || prior != h) {
                SetTimer(h, 10, 120, nullptr);
                SetTimer(h, 11, 900, nullptr);
            } else {
                KillTimer(h, 10);
                KillTimer(h, 11);
                report("toggle-close");
            }
        }
        report(w == 1 ? "win-single" : w == 2 ? "start-button" : "toggle");
        if (IsWindowVisible(h) && GetForegroundWindow() == h && !IsIconic(h))
            ShowWindow(h, SW_HIDE);
        else {
            if (IsWindowVisible(h) && !readyEvent)
                ShowWindow(h, SW_HIDE);
            show();
        }
        return 0;
    }
    case WM_TIMER:
        if (w == 22) { pumpIcons(); return 0; }
        if (w == 15) {
            KillTimer(h, 15);
            startCatalog();
            SetTimer(h, 14, 80, nullptr);
            return 0;
        }
        if (w == 14) {
            pollStartup(h);
            return 0;
        }
        if (w == 13) {
            if (integrated && lease.expired(GetTickCount64())) {
                report("input-helper-timeout");
                hooks(true);
            }
            return 0;
        }
        if (w == 12) {
            KillTimer(h, 12);
            diagnoseWindow(GetForegroundWindow(), "after-D");
            return 0;
        }
        if (w == 10 || w == 11) {
            KillTimer(h, w);
            bool top = (GetWindowLongPtr(h, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
            RECT r{};
            GetWindowRect(h, &r);
            POINT center{(r.left + r.right) / 2, (r.top + r.bottom) / 2};
            bool surface = GetAncestor(WindowFromPoint(center), GA_ROOT) == h;
            bool active = GetForegroundWindow() == h;
            if (!active)
                diagnoseWindow(GetForegroundWindow(), "actual-focus");
            if (!surface)
                diagnoseWindow(GetAncestor(WindowFromPoint(center), GA_ROOT), "cover");
            bool focus = GetFocus() == h;
            bool visible = IsWindowVisible(h) && !IsIconic(h);
            if (diagnostic.is_open())
                diagnostic << GetTickCount64() << " check-" << (w == 10 ? 120 : 900)
                           << " visible=" << visible << " foreground=" << active
                           << " focus=" << focus << " topmost=" << top << " center=" << surface
                           << endl;
            report(visible && active && focus && top && surface ? "foreground-focus-topmost-ok"
                                                                : "foreground-not-confirmed");
            return 0;
        }
        if (w == 9) {
            KillTimer(h, 9);
            if (IsWindowVisible(h) && !readyEvent && !metroRaised(h) &&
                GetTickCount64() - opened < 750) {
                report("retry-raise");
                raiseMetro(h);
                if (!metroRaised(h) && ++raiseAttempts < 3)
                    SetTimer(h, 9, 90, nullptr);
            }
            return 0;
        }
        if (roundtrip && w == 5) {
            KillTimer(h, 5);
            layout();
            for (auto &b : boxes)
                if (tiles[b.i].app == roundApp) {
                    report(roundApp == 1   ? "calendar-start"
                           : roundApp == 6 ? "mail-start"
                           : roundApp == 8 ? "news-start"
                                           : "weather-start");
                    report(GetForegroundWindow() == win ? "focus-ok" : "focus-denied");
                    probe.start(win);
                    motion.begin(b.i);
                    break;
                }
        }
        if (roundtrip && (w == 6 || w == 7)) {
            probe.stop();
            DestroyWindow(h);
            return 0;
        }
        if (w == 4 && readyEvent) {
            bool ready = WaitForSingleObject(readyEvent, 0) == WAIT_OBJECT_0;
            bool failed = childProcess && WaitForSingleObject(childProcess, 0) == WAIT_OBJECT_0;
            if (ready || failed || GetTickCount64() - waitStarted > 12000) {
                if (ready) {
                    report(IsWindowVisible(win) ? "app-rendered-start-still-visible"
                                                : "early-hide");
                    firstReady = IsWindowVisible(win);
                }
                finishSwitch();
                motion.id = -1;
                if (ready)
                    ShowWindow(h, SW_HIDE);
                else
                    refresh();
            }
            return 0;
        }
        if (w == 1) {
            update();
            if (!all && !drag && GetTickCount64() >= nextSlide &&
                any_of(tiles.begin(), tiles.end(), [](const Tile &t) {
                    return t.live && ((t.app == 6 && letters.size() > 1) || t.app == 8 ||
                                      apps[t.app].id.find(L"Photos_") != S::npos);
                })) {
                ++slide;
                rotated = GetTickCount64();
                nextSlide = rotated + 8000;
                SetTimer(h, 2, 16, nullptr);
                refresh();
            }
            if (checkedAt && GetTickCount64() - checkedAt < 30000) {
                auto oldLetters = letters;
                S oldWeather = summary[7], oldNews = summary[8];
                auto count = articleImages.size();
                summaries();
                if (oldLetters != letters || oldWeather != summary[7] || oldNews != summary[8] ||
                    count != articleImages.size())
                    refresh();
            }
        }
        if (w == 2) {
            if (motion.reverse && GetTickCount64() - motion.start >= motion.closeMs) {
                motion.id = -1;
                motion.reverse = false;
                if (roundtrip)
                    report("return-animation-complete");
            }
            if (!motion.reverse && motion.id >= 0 && !readyEvent &&
                GetTickCount64() - motion.start >= motion.openMs) {
                int id = motion.id;
                launchApp(id);
                if (readyEvent)
                    KillTimer(h, 2);
                else
                    motion.id = -1;
            }
            refresh();
            if (motion.id < 0 && GetTickCount64() - max(max(opened, flip), rotated) > 520)
                KillTimer(h, 2);
        }
        if (w == 3)
            locate();
        return 0;
    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL:
        moveScroll(GET_WHEEL_DELTA_WPARAM(w) * (msg == WM_MOUSEWHEEL ? -1.5f : 1.5f));
        return 0;
    case WM_RBUTTONUP:
        menu(p);
        return 0;
    case WM_LBUTTONDOWN: {
        layout();
        edit = -1;
        keyboard = false;
        origin = mouse = p;
        if (p.Y > H - 90 && abs(p.X - leftEdge() - 20) < 37) {
            view(!all);
            return 0;
        }
        if (p.Y < 116 && p.X > W - 80) {
            view(true);
            return 0;
        }
        if (all && p.Y < 116 && p.X > leftEdge() + 160) {
            byType = !byType;
            scroll = 0;
            refresh();
            return 0;
        }
        int j = hit(heads, p);
        if (j >= 0 && !catalogPending) {
            edit = j;
            editing.clear();
            refresh();
            return 0;
        }
        pressedAt = GetTickCount64();
        down = hit(boxes, p);
        SetCapture(h);
        refresh();
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (GetCapture() == h) {
            if (!pan && !drag && abs(p.X - origin.X) + abs(p.Y - origin.Y) > 9) {
                if (!catalogPending && down >= 0 && !all &&
                    ((GetMessageExtraInfo() & 0xffffff00) != 0xff515700 ||
                     GetTickCount64() - pressedAt > 400))
                    drag = true;
                else
                    pan = true;
            }
            if (pan)
                moveScroll(mouse.X - p.X);
            if (drag && p.X < 45)
                moveScroll(-18);
            if (drag && p.X > W - 45)
                moveScroll(18);
            mouse = p;
            refresh();
        } else {
            int k = hit(boxes, p);
            if (k != hover) {
                hover = k;
                refresh();
            }
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        if (GetCapture() != h)
            return 0;
        int i = down, k = hit(boxes, p);
        bool moving = drag, skip = pan;
        ReleaseCapture();
        down = -1;
        drag = pan = false;
        if (i >= 0 && !skip) {
            if (moving && !all) {
                if (k >= 0 && i != k) {
                    Tile t = tiles[i];
                    t.group = tiles[k].group;
                    tiles.erase(tiles.begin() + i);
                    tiles.insert(tiles.begin() + k, t);
                } else
                    for (auto &b : heads)
                        if (p.X >= b.r.X && p.X <= b.r.GetRight())
                            tiles[i].group = b.i;
                save();
            } else if (i == k)
                motion.begin(i);
        }
        refresh();
        return 0;
    }
    case WM_CAPTURECHANGED:
        down = -1;
        drag = pan = false;
        refresh();
        return 0;
    case WM_KEYDOWN:
        if (w == VK_ESCAPE) {
            if (edit >= 0) {
                edit = -1;
                refresh();
            } else
                ShowWindow(h, SW_HIDE);
            return 0;
        }
        if (w == VK_RETURN) {
            layout();
            if (edit >= 0) {
                if (editing.size())
                    groups[edit] = editing;
                edit = -1;
                save();
                refresh();
            } else if (!boxes.empty()) {
                int i = boxes[focusIndex].i;
                motion.begin(i);
            }
            return 0;
        }
        if (w == VK_TAB) {
            view(!all);
            return 0;
        }
        if (w >= VK_LEFT && w <= VK_DOWN && !boxes.empty()) {
            keyboard = true;
            focusIndex = clamp(focusIndex + ((w == VK_LEFT || w == VK_UP) ? -1 : 1), 0,
                               (int)boxes.size() - 1);
            auto r = boxes[focusIndex].r;
            moveScroll(r.X < 0 ? r.X - leftEdge() : max(0.f, r.GetRight() - W + 50));
            return 0;
        }
        break;
    case WM_CHAR:
        if (w == 8 || w >= 32) {
            if (edit < 0 && !all)
                view(true);
            auto &s = edit >= 0 ? editing : query;
            if (w == 8) {
                if (!s.empty())
                    s.pop_back();
            } else if (s.size() < 80)
                s += (wchar_t)w;
            if (edit < 0) {
                focusIndex = 0;
                scroll = 0;
                keyboard = true;
            }
            layout();
            refresh();
        }
        return 0;
    case WM_DESTROY:
        probe.stop();
        finishSwitch();
        discardFrame();
        UnregisterHotKey(h, 1);
        hooks(false);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(h, msg, w, l);
}

int visualTest() {
    ofstream log("visual-test.log");
    layout();
    for (auto &a : boxes)
        for (auto &b : boxes)
            if (a.i != b.i && a.r.IntersectsWith(b.r))
                return 11;
    log << "grid OK; photos " << photos.size() << "; headlines " << headlines.size() << endl;
    auto render = []() {
        refresh();
        UpdateWindow(win);
    };
    opened = flip = GetTickCount64() - 1000;
    render();
    for (bool target : {true, false}) {
        view(target);
        render();
        if (!reduced && direction != (target ? 1 : -1))
            return 12;
        for (int ms : {60, 175, 280, 420}) {
            opened = GetTickCount64() - ms;
            render();
        }
        if (direction || !previousFrame || boxes.empty())
            return 13;
        log << (all ? "apps" : "start") << " transition OK" << endl;
    }
    auto initial = slide;
    nextSlide = GetTickCount64();
    SendMessage(win, WM_TIMER, 1, 0);
    if (slide == initial)
        return 14;
    rotated = GetTickCount64() - 250;
    render();
    rotated = GetTickCount64() - 650;
    render();
    log << "live rotation OK" << endl;
    ShowWindow(win, SW_HIDE);
    if (previousFrame || IsWindowVisible(win))
        return 15;
    log << "hide and release OK" << endl;
    return 0;
}
int smoke(bool desktopTest) {
    ofstream log("test.log");
    log << "catalog " << apps.size() << " start button " << startRect.right - startRect.left
        << " screen " << W << "x" << H << endl;
    POINT center{(startRect.left + startRect.right) / 2, (startRect.top + startRect.bottom) / 2};
    wchar_t actual[128]{};
    GetClassName(WindowFromPoint(center), actual, 128);
    log << "covered by metro " << (WindowFromPoint(center) == win) << endl;
    hooks(true);
    log << "hooks registered " << (kb != nullptr && mh != nullptr) << endl;
    hooks(false);
    log << "hooks cleared " << (!kb && !mh) << endl;
    layout();
    for (auto &a : boxes)
        for (auto &b : boxes)
            if (a.i != b.i && a.r.IntersectsWith(b.r))
                return 7;
    log << "grid OK" << endl;
    int savedMinute = now.wMinute;
    now.wMinute = 99;
    update();
    if (now.wMinute > 59)
        return 8;
    log << "clock refresh " << savedMinute << " -> " << now.wMinute << endl;
    captureFrame = true;
    opened = flip = GetTickCount64() - 1000;
    refresh();
    UpdateWindow(win);
    auto count = tiles.size();
    groups.push_back(L"Unicode test");
    tiles[0].live = true;
    save();
    groups.clear();
    tiles.clear();
    load();
    if (tiles.size() != count || groups.back() != L"Unicode test" || !tiles[0].live)
        return 5;
    log << "layout OK" << endl;
    view(true);
    layout();
    refresh();
    UpdateWindow(win);
    log << "list " << boxes.size() << endl;
    for (auto c : S(L"WindowsCalculator"))
        SendMessage(win, WM_CHAR, c, 0);
    layout();
    log << "matches " << boxes.size() << endl;
    if (boxes.empty())
        return 2;
    int target = desktopTest ? 5 : boxes.front().i;
    view(false);
    layout();
    for (auto b : boxes)
        if (tiles[b.i].app == target) {
            LPARAM xy = MAKELPARAM(int((b.r.X + 25) * dpi), int((b.r.Y + 25) * dpi));
            SendMessage(win, WM_LBUTTONDOWN, MK_LBUTTON, xy);
            SendMessage(win, WM_LBUTTONUP, 0, xy);
            log << "hidden " << !IsWindowVisible(win) << endl;
            return IsWindowVisible(win) ? 3 : 0;
        }
    return 4;
}
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR args, int) {
    entryTick = GetTickCount64();
    DWORD bytes = sizeof(language);
    RegGetValueW(HKEY_CURRENT_USER, languageKey, L"Language", RRF_RT_REG_DWORD, nullptr, &language, &bytes);
    if (language > 2) language = 0;
    if (S(args) == L"/unit")
        return verifyGestures() && verifyLease() ? 0 : 9;
    S back = S(args).rfind(L"/back MetroBack", 0) == 0 ? S(args).substr(6) : L"";
    roundtrip = S(args).rfind(L"/handofftest", 0) == 0;
    if (roundtrip)
        roundApp = S(args) == L"/handofftest mail"       ? 6
                   : S(args) == L"/handofftest calendar" ? 1
                   : S(args) == L"/handofftest news"     ? 8
                                                         : 7;
    bool benchmark = S(args) == L"/bench";
    bool preview = benchmark || S(args) == L"/preview" || S(args) == L"/preview-ja" || S(args) == L"/preview-en";
    if (S(args) == L"/preview-ja") language = 2;
    if (S(args) == L"/preview-en") language = 1;
    deferIcons = !preview || benchmark;
    bool bridgeTest = S(args) == L"/verify-input";
    bool diagnose = bridgeTest || S(args) == L"/verify";
    test = S(args) == L"/visualtest" || preview || S(args) == L"/test" || S(args) == L"/testwin32";
    StartupGuard startup;
#ifdef METRO_START_CHECK
    constexpr auto cls = L"MetroStart81.StartupTest";
    constexpr auto gate = L"Local\\MetroStart81.StartupTest";
    if (S(args) != L"/resident" && S(args) != L"/exit" && S(args) != L"/input-status")
        return 20;
#else
    const wchar_t *cls = test ? L"MetroStart81.Preview" : L"MetroStart81.Native";
    constexpr auto gate = L"Local\\MetroStart81.StartupGate";
#endif
    if (!test && !startup.enter(gate))
        return 21;
    if (S(args) == L"/input-status") {
        HWND previous = FindWindow(cls, nullptr);
        startup.leave();
        DWORD_PTR state = 0;
        if (!previous ||
            !SendMessageTimeout(previous, WM_APP + 9, 0, 0, SMTO_ABORTIFHUNG, 1500, &state))
            return 4;
        return state == 1 ? 0 : int(state);
    }
    if (!test) {
        if (HWND previous = FindWindow(cls, nullptr)) {
            startup.leave();
#ifdef METRO_START_CHECK
            if (S(args) == L"/resident")
                return 22;
#endif
            if (diagnose || roundtrip)
                return 6;
            DWORD owner = 0;
            GetWindowThreadProcessId(previous, &owner);
            if (owner)
                AllowSetForegroundWindow(owner);
            if (!back.empty()) {
                DWORD_PTR result = 0;
                if (SendMessageTimeout(previous, WM_APP + 5, back.back() - L'0', 0,
                                       SMTO_ABORTIFHUNG, 6000, &result) &&
                    result)
                    signalBack(back);
                return result ? 0 : 10;
            }
            bool enable = S(args) == L"/integrate" || S(args) == L"/resident";
            if (!PostMessage(previous,
                             enable                ? WM_APP + 3
                             : S(args) == L"/exit" ? WM_CLOSE
                                                   : toggle,
                             S(args) == L"/resident", 0))
                return GetLastError();
            return 0;
        }
    }
    if (S(args) == L"/exit")
        return 0;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    OleInitialize(nullptr);
    GdiplusStartupInput input;
    ULONG_PTR token;
    GdiplusStartup(&token, &input, nullptr);
    wchar_t buf[32768]{};
    DWORD len = 256;
    GetUserName(buf, &len);
    user = buf;
    GetEnvironmentVariable(L"LOCALAPPDATA", buf, 32768);
    file = filesystem::path(buf) / L"MetroStart";
    error_code ec;
    filesystem::create_directories(file, ec);
    file /= L"layout.txt";
    catalogPending = S(args) == L"/resident";
    apps = builtins();
    if (!catalogPending)
        enumerateApps(apps);
    sortCatalog();
    if (roundtrip) {
        groups.clear();
        tiles.clear();
    }
    if (test && !preview)
        file = L"test-layout.txt";
    load(test || roundtrip);
    BOOL animationsEnabled = TRUE;
    SystemParametersInfo(SPI_GETCLIENTAREAANIMATION, 0, &animationsEnabled, 0);
    reduced = !animationsEnabled && !roundtrip;
    if (!catalogPending)
        loadPhotos(photos);
    WNDCLASS wc{};
    wc.lpfnWndProc = proc;
    wc.lpszClassName = cls;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClass(&wc);
    win = CreateWindowEx(WS_EX_TOOLWINDOW, cls, L"MetroStart", WS_POPUP, 0, 0, 800, 600, nullptr,
                         nullptr, inst, nullptr);
    if (!win)
        return 1;
    startup.leave();
#ifdef METRO_START_CHECK
    // Test the real startup path but never install hooks or open a screen.
    dimensions();
    beginStartup(win);
    SetTimer(win, 91, 25000, nullptr);
    MSG checkMsg;
    while (GetMessage(&checkMsg, nullptr, 0, 0) > 0) {
        if (checkMsg.message == WM_TIMER && checkMsg.wParam == 91)
            DestroyWindow(win);
        else
            DispatchMessage(&checkMsg);
    }
    return 0;
#endif
    BOOL noNativeAnimation = TRUE;
    DwmSetWindowAttribute(win, DWMWA_TRANSITIONS_FORCEDISABLED, &noNativeAnimation,
                          sizeof(noNativeAnimation));
    locate();
    dimensions();
    if (preview) {
        if (benchmark) {
            SetWindowPos(win, nullptr, 0, 0, 2880, 1920, SWP_NOACTIVATE | SWP_NOZORDER);
            dimensions();
            reduced = false;
            opened = flip = GetTickCount64() - 1000;
            auto frame = [] { refresh(); paint(); GdiFlush(); };
            frame();
            ofstream log("bench.log");
            for (bool list : {false, true}) {
                all = list;
                direction = list ? 1 : 0;
                auto start = chrono::steady_clock::now();
                for (int i = 0; i < 24; ++i) {
                    opened = GetTickCount64() - (i * 12 + 1);
                    frame();
                }
                log << (list ? "apps" : "start") << " ms/frame "
                    << chrono::duration<double, milli>(chrono::steady_clock::now()-start).count()/24 << endl;
            }
            auto start = GetTickCount64();
            auto queued = pendingIcons.size();
            while (iconJob.valid() || !pendingIcons.empty()) {
                pumpIcons();
                if (iconJob.valid()) Sleep(48);
            }
            log << "icons requested=" << queued << " background-ms=" << GetTickCount64() - start
                << " decoded=" << count_if(apps.begin(), apps.end(), [](const App &a) { return !!a.image; }) << endl;
            direction = 0;
            opened = GetTickCount64() - 1000;
            frame();
            DestroyWindow(win);
            pendingIcons.clear();
            apps.clear();
            photos.clear();
            GdiplusShutdown(token);
            OleUninitialize();
            return 0;
        }
        SetWindowPos(win, nullptr, 0, 0, 1152, 648, SWP_NOACTIVATE | SWP_NOZORDER);
        dimensions();
        update();
        layout();
        opened = flip = GetTickCount64() - 1000;
        captureFrame = true;
        InvalidateRect(win, nullptr, FALSE);
        paint();
        auto saveFrame = [](const wchar_t *name) {
            outputPath = name;
            captureFrame = true;
            InvalidateRect(win, nullptr, FALSE);
            paint();
        };
        auto powerClick = [](RectF r) {
            LPARAM pos =
                MAKELPARAM(int((r.X + r.Width / 2) * dpi), int((r.Y + r.Height / 2) * dpi));
            SendMessage(win, WM_LBUTTONDOWN, MK_LBUTTON, pos);
            SendMessage(win, WM_LBUTTONUP, 0, pos);
        };
        for (bool profile : {false, true}) {
            auto target = profile ? Power::profile() : Power::button();
            if (profile) {
                powerClick(Power::button());
                powerClick(target);
                if (Power::items != vector<Power::Action>{Power::LockPC, Power::SignOut, Power::SwitchUser})
                    return 36;
                powerClick(target);
            }
            powerClick(target);
            if (!Power::visible || Power::account != profile)
                return 31;
            saveFrame(profile ? L"profile.png" : L"power.png");
            auto actions = Power::items;
            SendMessage(win, WM_KEYDOWN, VK_ESCAPE, 0);
            if (Power::visible)
                return 32;
            for (int i = 0; i < int(actions.size()); ++i) {
                Power::simulated = Power::Cancel;
                powerClick(target);
                powerClick(Power::row(i));
                if (Power::pending != actions[i] || Power::simulated != Power::Cancel)
                    return 33;
                if (actions[i] == Power::SignOut)
                    saveFrame(L"signout.png");
                if (actions[i] == Power::Restart)
                    saveFrame(L"power-confirm.png");
                SendMessage(win, WM_KEYDOWN, VK_RETURN, 0);
                if (Power::visible || Power::simulated != Power::Cancel)
                    return 34;
                SendMessage(win, WM_KEYDOWN, profile ? VK_F9 : VK_F10, 0);
                for (int n = 0; n < i; n++)
                    SendMessage(win, WM_KEYDOWN, VK_DOWN, 0);
                SendMessage(win, WM_KEYDOWN, VK_RETURN, 0);
                SendMessage(win, WM_KEYDOWN, VK_UP, 0);
                SendMessage(win, WM_KEYDOWN, VK_RETURN, 0);
                if (Power::visible || Power::simulated != actions[i])
                    return 35;
            }
        }
        readLetters(L"mail-sample.bin");
        if (!letters.empty())
            saveFrame(L"mail-tile.png");
        letters.clear();
        slide = 1;
        rotated = GetTickCount64() - 800;
        saveFrame(L"next.png");
        all = true;
        direction = 1;
        opened = GetTickCount64() - 155;
        saveFrame(L"transition.png");
        opened = GetTickCount64() - 1000;
        saveFrame(L"apps.png");
        all = false;
        layout();
        motion.id = 6;
        motion.origin = boxes.front().r;
        motion.start = GetTickCount64() - 228;
        saveFrame(L"launch.png");
        DestroyWindow(win);
        wallpaper.reset();
        apps.clear();
        articleImages.clear();
        photos.clear();
        GdiplusShutdown(token);
        OleUninitialize();
        return captureFrame ? 1 : 0;
    }
    HWINEVENTHOOK observer = nullptr;
    if (diagnose || roundtrip) {
        diagnostic.open(roundtrip ? "handoff.log" : "verify.log");
        report("begin");
        observer = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
                                   foreground, 0, 0, WINEVENT_OUTOFCONTEXT);
    }
    if ((diagnose && !bridgeTest) || S(args) == L"/integrate" || S(args) == L"/resident")
        hooks(true);
    if (catalogPending) {
        if (integrated)
            inputTick = GetTickCount64();
        beginStartup(win);
    }
    if (diagnose) {
        NativeProbe::start();
        report(bridgeTest ? "awaiting-input-helper" : integrated ? "hooks-ok" : "hooks-failed");
        report(IsRectEmpty(&startRect) ? "button-missing" : "button-found");
    }
    if (!RegisterHotKey(win, 1, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'M'))
        report("fallback-hotkey-unavailable");
    if ((!diagnose && S(args) != L"/resident") || (!integrated && !bridgeTest)) {
        show();
        dimensions();
        UpdateWindow(win);
    }
    if (roundtrip) {
        SetTimer(win, 5, 1100, nullptr);
        SetTimer(win, 7, 17000, nullptr);
    }
    if (!back.empty())
        signalBack(back);
    int result = 0;
    if (test) {
        result = S(args) == L"/visualtest" ? visualTest() : smoke(S(args) == L"/testwin32");
        DestroyWindow(win);
    }
    MSG msg;
    while (GetMessage(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_HOTKEY)
            SendMessage(win, toggle, 0, 0);
        else {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }
    if (roundtrip) {
        probe.stop();
        diagnostic << "samples " << probe.total << " gaps " << probe.gaps << " desktop "
                   << probe.desktop << endl;
        if (!(firstReady && backPainted && probe.total) || probe.gaps || probe.desktop)
            result = 16;
    }
    if (diagnose)
        NativeProbe::stop();
    if (observer)
        UnhookWinEvent(observer);
    report("end");
    iconJob = {};
    pendingIcons.clear();
    appJob = {};
    photoJob = {};
    wallpaper.reset();
    apps.clear();
    articleImages.clear();
    photos.clear();
    GdiplusShutdown(token);
    OleUninitialize();
    return result;
}
