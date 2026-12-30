@echo off
cd /d "%~dp0"
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%i\VC\Auxiliary\Build\vcvars64.bat"
if not exist bin mkdir bin
call apps.cmd
if errorlevel 1 exit /b 1
cl /Fe:bin\MetroInput.exe /Fo:bin\MetroInput.obj /nologo /std:c++17 /O2 /MT /EHsc /utf-8 /DUNICODE /D_UNICODE /W4 MetroInput.cpp user32.lib advapi32.lib /link /subsystem:windows /DYNAMICBASE /NXCOMPAT /GUARD:CF
if errorlevel 1 exit /b 1
cl /Fe:bin\MetroStart.exe /Fo:bin\MetroStart.obj /nologo /std:c++17 /O2 /MT /EHsc /utf-8 /DUNICODE /D_UNICODE /W4 MetroStart.cpp user32.lib gdi32.lib gdiplus.lib shell32.lib ole32.lib uuid.lib advapi32.lib /link /subsystem:windows


if errorlevel 1 exit /b 1
for %%f in (bin\*.dll bin\MetroApps.exe.config bin\MetroApps.exe) do copy /y "%%f" . >nul
if errorlevel 1 exit /b 1
copy /y bin\MetroStart.exe MetroStart.exe >nul


