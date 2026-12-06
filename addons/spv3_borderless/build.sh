#!/bin/sh
# Builds spv3_borderless.dll with clang + lld-link (LLVM 18). No Windows SDK needed.
set -e
cd "$(dirname "$0")"
D=${LLVM:-/usr/lib/llvm-18/bin}
clang --target=i686-pc-windows-msvc -O2 -fno-builtin -fno-stack-protector -mno-stack-arg-probe -Wall -c spv3_borderless.c -o spv3_borderless.obj
printf 'LIBRARY kernel32.dll\nEXPORTS\nVirtualProtect@16\nFlushInstructionCache@12\nGetCurrentProcess@0\nGetModuleHandleA@4\nGetModuleFileNameA@12\nGetEnvironmentVariableA@12\nDisableThreadLibraryCalls@4\nCreateFileA@28\nWriteFile@20\nCloseHandle@4\n' > kernel32.def
printf 'LIBRARY user32.dll\nEXPORTS\nSetProcessDPIAware@0\n' > user32.def
$D/llvm-dlltool -m i386 -d kernel32.def -l kernel32.lib -k
$D/llvm-dlltool -m i386 -d user32.def -l user32.lib -k
lld-link /dll /entry:DllMain@12 /nodefaultlib /machine:x86 /subsystem:windows /safeseh:no /Brepro spv3_borderless.obj kernel32.lib user32.lib /out:spv3_borderless.dll
echo built spv3_borderless.dll
