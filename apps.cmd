@echo off
cd /d "%~dp0"
if not exist bin mkdir bin
if not exist obj\project.assets.json dotnet restore MetroApps.csproj --locked-mode
if errorlevel 1 exit /b 1
dotnet build MetroApps.csproj -c Release --no-restore -o bin -v:q
