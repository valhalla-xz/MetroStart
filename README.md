# MetroStart

[日本語](README.ja.md) · [Download for Windows x64](https://github.com/valhalla-xz/MetroStart/releases/latest)

MetroStart brings a Windows 8.1-style full-screen Start screen to Windows 11. Pin desktop and packaged apps, arrange four tile sizes in groups, and type to search. Explorer and the Windows taskbar stay in place.

## Try it

1. Download the **win-x64 ZIP** from Releases and extract the entire archive to a permanent folder.
2. Run **MetroStart.exe** as a normal user. The binaries are unsigned. This build targets Windows 11 x64 with .NET Framework 4.8.1.
3. Click the down arrow for Apps. Right-click a tile to pin, resize or change live updates. Drag tiles to rearrange them. Click a group heading to rename it.
4. Press **Esc** to hide Start or **Ctrl+Alt+M** to toggle it. Right-click and choose **Exit MetroStart** to quit.

## Optional Windows integration

Right-click Start and enable **Use Windows key and Start button** to try integration for this session. Win+E, Win+R and Win+D should continue to work. Windows updates and taskbar changes can affect button detection.

From a normal PowerShell window in the extracted folder, choose one setup:

- `.\Startup.ps1 Enable` registers a per-user logon task for the normal UI.
- `.\Startup.ps1 Enable -WithInput` also installs MetroInput in Program Files and registers a separate elevated logon task for input while elevated windows have focus. Start MetroStart first. This option requires UAC approval from the same administrator account. The helper uses low-level keyboard and mouse hooks. The UI and launched apps stay at normal privileges by default.

Sign out and back in to test startup. Use `.\CheckStartup.ps1` to check the two-task installation. To uninstall, run `.\Startup.ps1 Disable` and then `.\MetroStart.exe /exit` before deleting the extracted folder. Removing the helper requires UAC. Disable startup before moving the folder.

## Data and limitations

- The UI is English. Windows supplies installed app names. Weather uses Open-Meteo for six Japanese cities in Celsius and JST. Yahoo! News Japan supplies Japanese articles and images. Live updates make network requests.
- Mail supports manual IMAP/SMTP settings. Google and Microsoft OAuth registrations are not bundled. Mail tiles can expose senders and subjects on Start.
- Local settings, drafts, caches and startup timings remain in `%LOCALAPPDATA%\MetroStart`. Back up this folder before removing it. To reset only pins, exit and move layout.txt aside.
- Input starts before the app catalog finishes loading. Editing is temporarily unavailable during this step. Integration does not cover the secure desktop.

## Build and test

Install Visual Studio with Desktop development with C++, the Windows SDK, a .NET SDK and the .NET Framework 4.8.1 targeting pack. Run `build.cmd` from a clean checkout. NuGet restores locked dependencies. The launcher uses C++17, Win32 and GDI+. Companion apps use C# and WPF.

Run `build-ui-check.cmd` followed by `.\CheckCandidate.ps1` for isolated input and startup checks. Run `.\MetroApps.exe weather-test` and `.\MetroApps.exe mail-test` for cache and local mail tests.

[MIT](LICENSE). Third-party libraries retain their own licenses. This independent project is unaffiliated with Microsoft.
