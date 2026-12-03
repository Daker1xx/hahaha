@echo off
setlocal
set "PATH=C:\Users\kamil\Downloads\x86_64-16.2.0-release-posix-seh-ucrt-rt_v14-rev1\mingw64\bin;%PATH%"
cd /d "%~dp0"
g++ -O2 -std=c++17 -static -D_WIN32_WINNT=0x0601 -DWINVER=0x0601 -o fn_esp.exe fn_esp.cpp -luser32 -lgdi32 -lversion -lshell32 -ladvapi32 -lpsapi
if errorlevel 1 (echo ECHEC & pause & exit /b 1)
echo OK
pause