@echo off
setlocal
cd /d "%~dp0"
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%i\VC\Auxiliary\Build\vcvars64.bat"
if not exist bin\candidate mkdir bin\candidate
if errorlevel 1 exit /b 1
cl /Fe:bin\candidate\MetroStart.exe /Fo:bin\candidate\MetroStart.obj /nologo /std:c++17 /O2 /MT /EHsc /utf-8 /DUNICODE /D_UNICODE /W4 MetroStart.cpp user32.lib gdi32.lib gdiplus.lib shell32.lib ole32.lib uuid.lib advapi32.lib /link /subsystem:windows
if errorlevel 1 exit /b 1
cl /Fe:bin\candidate\StartupTest.exe /Fo:bin\candidate\StartupTest.obj /nologo /std:c++17 /O2 /MT /EHsc /utf-8 /DMETRO_START_CHECK /DUNICODE /D_UNICODE /W4 MetroStart.cpp user32.lib gdi32.lib gdiplus.lib shell32.lib ole32.lib uuid.lib advapi32.lib /link /subsystem:windows
