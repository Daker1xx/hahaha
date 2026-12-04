@echo off
setlocal
cd /d "%~dp0"
title Daker ESP - build

set "GXX="
echo [*] Recherche du compilateur g++...

if defined VENICE_GXX if exist "%VENICE_GXX%" set "GXX=%VENICE_GXX%"
if not defined GXX if exist "%~dp0gxx.txt" (
  set /p GXX=<"%~dp0gxx.txt"
)
if defined GXX if not exist "%GXX%" set "GXX="

if not defined GXX for %%X in (g++.exe) do if not "%%~$PATH:X"=="" set "GXX=%%~$PATH:X"

if not defined GXX for %%P in (
  "C:\mingw64\bin\g++.exe"
  "C:\msys64\mingw64\bin\g++.exe"
  "C:\msys64\ucrt64\bin\g++.exe"
  "%LOCALAPPDATA%\Programs\mingw64\bin\g++.exe"
) do if not defined GXX if exist "%%~P" set "GXX=%%~P"

if not defined GXX call :scan "%USERPROFILE%\Downloads"
if not defined GXX call :scan "%USERPROFILE%\Desktop"

if not defined GXX goto :nope

echo [+] Trouve : %GXX%
for %%I in ("%GXX%") do set "GXXDIR=%%~dpI"
set "PATH=%GXXDIR%;%PATH%"

set "GMAJ=0"
for /f "tokens=1 delims=." %%V in ('"%GXX%" -dumpversion 2^>nul') do set "GMAJ=%%V"
if %GMAJ% LSS 9 (
  echo [!] g++ version %GMAJ% : trop ancien.
  pause
  exit /b 1
)

>"%~dp0gxx.txt" echo %GXX%

echo.
echo [*] Compilation de fn_esp.exe ...
"%GXX%" -O2 -std=c++17 -static -mwindows -D_WIN32_WINNT=0x0601 -DWINVER=0x0601 ^
  -o fn_esp.exe fn_esp.cpp ^
  -lgdiplus -luser32 -lgdi32 -lversion -lshell32 -ladvapi32 -lpsapi -lole32 -luuid
if errorlevel 1 ( echo [!] ECHEC fn_esp & pause & exit /b 1 )

echo [*] Compilation de keygen.exe ...
"%GXX%" -O2 -std=c++17 -static -o keygen.exe keygen.cpp
if errorlevel 1 ( echo [!] ECHEC keygen & pause & exit /b 1 )

echo.
echo [+] OK : fn_esp.exe et keygen.exe generes.
pause
exit /b 0

:scan
if defined GXX goto :eof
if not exist "%~1" goto :eof
for /f "delims=" %%F in ('dir /s /b "%~1\g++.exe" 2^>nul') do (
  if not defined GXX set "GXX=%%F"
)
goto :eof

:nope
echo.
echo [!] Aucun g++ trouve.
echo     Extrais le zip WinLibs dans C:\mingw64 puis relance.
echo.
pause
exit /b 1