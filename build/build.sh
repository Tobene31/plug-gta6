#!/usr/bin/env bash
# Build Plug.asi (Linux / WSL / MSYS2, using the mingw-w64 cross compiler).
# Requires the ViceHook SDK headers in ./include/vise (see README "Build from source").
set -e
cd "$(dirname "$0")/.."
x86_64-w64-mingw32-g++ -O2 -shared -o release/Plug.asi src/plug_asi.cpp \
  -I include/vise \
  -static -static-libgcc -static-libstdc++ \
  -lkernel32 -luser32 -lwinmm -lole32
x86_64-w64-mingw32-strip release/Plug.asi
echo "built release/Plug.asi"
