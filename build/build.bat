@echo off
REM Build Plug.asi on Windows with MSYS2 mingw-w64 (g++).
REM Requires the ViceHook SDK headers in .\include\vise (see README "Build from source").
cd /d "%~dp0.."
x86_64-w64-mingw32-g++ -O2 -shared -o release\Plug.asi src\plug_asi.cpp ^
  -I include\vise ^
  -static -static-libgcc -static-libstdc++ ^
  -lkernel32 -luser32 -lwinmm -lole32
x86_64-w64-mingw32-strip release\Plug.asi
echo built release\Plug.asi
