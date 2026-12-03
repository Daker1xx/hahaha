@echo off
setlocal
where clang-cl >nul 2>&1
if errorlevel 1 (
    echo clang-cl introuvable - installe LLVM ou ouvre un x64 Native Tools prompt.
    pause & exit /b
)

set N=win%RANDOM%%RANDOM%

clang-cl /O2 /MT /GR- /GS- /EHsc fn_esp.cpp /Fe:%N%.exe ^
    /link user32.lib gdi32.lib /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup /OPT:REF /OPT:ICF

if errorlevel 1 ( pause & exit /b )

del /q *.obj *.pdb *.ilk >nul 2>&1
echo.
echo Build OK : %N%.exe
pause