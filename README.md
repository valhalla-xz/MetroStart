# MetroStart

[日本語](README.ja.md) · [Download for Windows x64](https://github.com/valhalla-xz/MetroStart/releases/latest)

MetroStart brings a Windows 8.1-style full-screen Start screen to Windows 11. Pin desktop and packaged apps, arrange four tile sizes in groups, and type to search. Explorer and the Windows taskbar stay in place.

## Try it

1. Download **MetroStart-v0.1.3-win-x64-en-us.msi** from Releases and double-click it. The unsigned app installs for the current user in `%LOCALAPPDATA%\Programs\MetroStart`. Windows 11 x64 and .NET Framework 4.8.1 are required.
2. Open **MetroStart** from Start. Exit any portable copy first. Disable any previous startup registration from its original folder before switching.
3. Click the down arrow for Apps. Right-click a tile to pin, resize or change live updates. Drag tiles to rearrange them. Click a group heading to rename it.
4. Press **Esc** to hide Start or **Ctrl+Alt+M** to toggle it. Right-click and choose **Exit MetroStart** to quit.

## Account menu

Click your name or picture in the top right, or press **F9**. Choose **Lock**, **Sign out** or **Switch user**, then confirm. Cancel is selected by default. Press Esc to dismiss. Save your work before signing out. Switch user disconnects the local session without signing out, so you can choose another user in Windows. The option is hidden on remote sessions and when fast user switching is hidden by policy.

## Updating for StartAllBack

Version 0.1.3 fixes clicks on the center of the Start button with StartAllBack 3.9.30. Exit MetroStart and run the new MSI. If you use the input helper, select **Enable startup with input helper** on the Finish page and approve UAC to update the separate copy in Program Files. If you skipped this step, run the same option from the MetroStart folder in the Start menu. Without it, the old helper can continue handling clicks.

## Optional Windows integration

On the last setup page, select **Enable startup with input helper** before clicking Finish if you want integration over elevated windows. This is off by default. Approve UAC using the same account. Leaving it unchecked does not remove an existing registration. Choose only one installer language. Both packages include both app languages.

Exit the previous version before upgrading. The same installation path preserves layout and startup settings.

Right-click Start and enable **Use Windows key and Start button** to try integration for this session. Win+E, Win+R and Win+D should continue to work. Windows updates and taskbar changes can affect button detection.

Under **Start → All apps → MetroStart**, choose **MetroStart - Enable startup** for normal integration or **MetroStart - Enable startup with input helper** for elevated windows. Approve UAC using the same account. **MetroStart - Enable Windows key** enables integration for this session only.

Before uninstalling, choose **MetroStart - Disable startup** if enabled, then **MetroStart - Exit**. Remove MetroStart under **Settings → Apps → Installed apps**. MSI removal alone does not unregister optional tasks or the elevated helper.

Alternatively, use PowerShell in the installation folder (normal or elevated, same account):

- `.\Startup.ps1 Enable` registers a per-user logon task for the normal UI.
- `.\Startup.ps1 Enable -WithInput` also installs MetroInput in Program Files and registers a separate elevated logon task for input while elevated windows have focus. This option requires UAC approval from the same administrator account. The helper uses low-level keyboard and mouse hooks. The UI and launched apps stay at normal privileges by default.

Sign out and back in to test startup. Use `.\CheckStartup.ps1` to check the two-task installation. To uninstall, run `.\Startup.ps1 Disable` and then `.\MetroStart.exe /exit` before uninstalling. Removing the helper requires UAC. Disable startup before moving the folder.

## Data and limitations

- The UI follows the Windows display language (Japanese or English, with English fallback). Right-click Start → **Language / 言語** to override it. Reopen companion apps after switching languages. Windows supplies installed app names. Weather uses Open-Meteo for six Japanese cities in Celsius and JST. Yahoo! News Japan supplies Japanese articles and images. Live updates make network requests.
- Mail supports manual IMAP/SMTP settings. Google and Microsoft OAuth registrations are not bundled. Mail tiles can expose senders and subjects on Start.
- Local settings, drafts, caches and startup timings remain in `%LOCALAPPDATA%\MetroStart`. Back up this folder before removing it. To reset only pins, exit and move layout.txt aside.
- Input starts before the app catalog finishes loading. Editing is temporarily unavailable during this step. Integration does not cover the secure desktop.

## Build and test

Install Visual Studio with Desktop development with C++, the Windows SDK, a .NET SDK and the .NET Framework 4.8.1 targeting pack. Run `build.cmd` from a clean checkout. NuGet restores locked dependencies. The launcher uses C++17, Win32 and GDI+. Companion apps use C# and WPF.

Run `build-ui-check.cmd` followed by `.\CheckCandidate.ps1` for isolated input and startup checks. Run `.\MetroApps.exe weather-test` and `.\MetroApps.exe mail-test` for cache and local mail tests.

[MIT](LICENSE). Third-party libraries retain their own licenses. This independent project is unaffiliated with Microsoft.

## Rendering diagnostics

Run `MetroStart.exe /bench` in a writable working directory to create bench.log. It times 24 hidden 2880 × 1920 frames per view, then records background icon loading separately. This does not measure display refresh, screen composition or touch latency.

## Rebuild the MSI

Use Python 3 and run `python package-msi.py MetroStart-v0.1.0-win-x64.zip wix314-binaries.zip` with the [original runtime](https://github.com/valhalla-xz/MetroStart/releases/tag/v0.1.0) and [WiX 3.14.1](https://github.com/wixtoolset/wix3/releases/tag/wix3141rtm). Run build.cmd first. Both hashes are checked. Only dependency notices and the manifest come from the original archive. The installer uses the newly built binaries. Both MSI files are under bin.
