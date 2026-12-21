@echo off
setlocal
if not exist build mkdir build
set CGO_ENABLED=0
set GOOS=windows
set GOARCH=amd64
pushd cloud\client
go build -trimpath -ldflags="-s -w" -o ..\..\build\pulse-cloud.exe .
if errorlevel 1 exit /b 1
popd
zig c++ -target x86_64-windows-gnu -std=c++17 -fno-rtti -fno-exceptions -nostdlib++ -O2 -s -Wall -municode -Wl,--subsystem,windows Pulse.cpp Scene.cpp Sensors.cpp Cloud.rc -o Pulse-3.3.exe -lgdi32 -luser32 -ld3d11 -ldxgi -lcomdlg32 -ladvapi32 -lshell32 -lole32 -luuid -loleaut32 -lwbemuuid
