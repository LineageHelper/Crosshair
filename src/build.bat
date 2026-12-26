@echo off
windres app.rc -O coff -o app.res
g++ crosshair.cpp app.res -o ..\Crosshair.exe -Os -s -static -mwindows -ffunction-sections -fdata-sections -Wl,--gc-sections -lgdi32 -luser32 -lshell32 -lcomdlg32 -lgdiplus -ldwmapi -lmsimg32 -ladvapi32 -lwinhttp
pause
