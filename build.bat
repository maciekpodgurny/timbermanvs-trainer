@echo off
setlocal

set "VS=C:\Program Files\Microsoft Visual Studio\18\Community\VC\Tools\MSVC\14.52.37025"
set "SDK=C:\Program Files (x86)\Windows Kits\10"
set "SDKVER=10.0.28000.0"

set "INCLUDE=%VS%\include;%SDK%\Include\%SDKVER%\um;%SDK%\Include\%SDKVER%\shared;%SDK%\Include\%SDKVER%\ucrt;%SDK%\Include\%SDKVER%\winrt"
set "LIB=%VS%\lib\x64;%SDK%\Lib\%SDKVER%\um\x64;%SDK%\Lib\%SDKVER%\ucrt\x64"
set "PATH=%VS%\bin\Hostx64\x64;%PATH%"

cd /d "%~dp0"
if not exist out mkdir out

echo [*] compiling unlock.dll
cl /nologo /LD /O2 /EHsc /W3 /DUNICODE /D_UNICODE ^
   /Fe:out\unlock.dll src\unlock.cpp /link /SUBSYSTEM:WINDOWS /MACHINE:X64

echo [*] compiling injector.exe
cl /nologo /O2 /EHsc /W3 /DUNICODE /D_UNICODE ^
   /Fe:out\injector.exe src\injector.cpp ^
   /link /SUBSYSTEM:CONSOLE /MACHINE:X64 advapi32.lib shell32.lib user32.lib

echo.
echo [+] gotowe: out\injector.exe + out\unlock.dll
endlocal
