#!/bin/sh
# Builds TalesOfInnocenceR-Setup.exe with llvm-mingw (Linux or Windows' MSYS shell): LLVM_MINGW=<llvm-mingw folder> sh build_setup.sh
set -e
cd "$(dirname "$0")"
B="${LLVM_MINGW:?set LLVM_MINGW}/bin"
"$B/x86_64-w64-mingw32-windres" setup.rc -O coff -o setup.res
"$B/x86_64-w64-mingw32-clang" -O2 -Wall -municode -mwindows setup.c setup.res -o ../../TalesOfInnocenceR-Setup.exe \
  -lcomctl32 -lcomdlg32 -lshell32 -lole32 -luuid -static
rm -f setup.res
echo built TalesOfInnocenceR-Setup.exe
