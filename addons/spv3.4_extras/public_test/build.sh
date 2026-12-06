#!/bin/sh
set -e
cd "$(dirname "$0")"
D=/usr/lib/llvm-18/bin
printf 'LIBRARY kernel32.dll\nEXPORTS\nGetModuleHandleA@4\nLoadLibraryA@4\nGetProcAddress@8\nGetModuleFileNameA@12\nVirtualProtect@16\nCreateFileA@28\nWriteFile@20\nCloseHandle@4\nSetFilePointer@16\nCreateDirectoryA@8\nGetProcessHeap@0\nHeapAlloc@12\nHeapFree@12\nGetPrivateProfileIntA@16\nDisableThreadLibraryCalls@4\nIsBadReadPtr@8\nGetCurrentProcessId@0\nCreateThread@24\nSleep@4\nGetTickCount@0\nGetLocalTime@4\n' > kernel32.def
printf 'LIBRARY user32.dll\nEXPORTS\nGetAsyncKeyState@4\nGetForegroundWindow@0\nGetWindowThreadProcessId@8\nMessageBeep@4\n' > user32.def
for l in kernel32 user32; do $D/llvm-dlltool -m i386 -d $l.def -l $l.lib -k; done
clang --target=i686-pc-windows-msvc -O2 -fno-builtin -fno-stack-protector -mno-stack-arg-probe -Wall -c spv3_public_test.c -o spv3_public_test.obj
lld-link /dll /entry:DllMain /nodefaultlib /machine:x86 /subsystem:windows /safeseh:no spv3_public_test.obj kernel32.lib user32.lib /out:spv3_public_test.dll
