@echo off
zig c++ -target x86_64-windows-gnu -std=c++17 -fno-rtti -fno-exceptions -nostdlib++ -O2 -s -Wall -municode -Wl,--subsystem,windows Pulse.cpp Scene.cpp Sensors.cpp -o Pulse-3.2.exe -lgdi32 -luser32 -ld3d11 -ldxgi -lcomdlg32 -ladvapi32 -lshell32 -lole32 -luuid -loleaut32 -lwbemuuid
