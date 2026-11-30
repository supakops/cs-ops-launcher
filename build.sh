#!/bin/sh
# Builds CSOPS.exe (64-bit Windows) with MinGW-w64.
# Debian/Ubuntu: sudo apt-get install gcc-mingw-w64-x86-64 binutils-mingw-w64-x86-64
set -e
cd "$(dirname "$0")/src"
x86_64-w64-mingw32-windres launcher.rc -O coff -o launcher.res
mkdir -p ../out
x86_64-w64-mingw32-gcc -O2 -municode -mwindows -static -o ../out/CSOPS.exe launcher.c launcher.res \
	-lwinhttp -lshell32 -lole32 -lgdi32 -lcomctl32 -lmsimg32
x86_64-w64-mingw32-strip ../out/CSOPS.exe
sha256sum ../out/CSOPS.exe
