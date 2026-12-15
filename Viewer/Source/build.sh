#!/bin/bash
# GBC24Viewer.exe をビルドする (Linux 上の mingw-w64 でクロスコンパイル)
set -e
cd "$(dirname "$0")/src"
x86_64-w64-mingw32-windres res.rc -O coff -o res.o
x86_64-w64-mingw32-g++ -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Wno-cast-function-type \
  -municode -mwindows -static main.cpp comm.cpp labels.cpp text.cpp res.o -o ../GBC24Viewer.exe \
  -lgdiplus -lhid -lsetupapi -lgdi32 -luser32 -lwinmm -lshell32 -lcfgmgr32 -lws2_32 -lole32 -lcomctl32
x86_64-w64-mingw32-strip ../GBC24Viewer.exe
ls -la ../GBC24Viewer.exe
