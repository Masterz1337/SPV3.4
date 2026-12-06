#!/bin/sh
set -e
cd "$(dirname "$0")"
D=/usr/lib/llvm-18/bin
printf 'LIBRARY kernel32.dll\nEXPORTS\nGetModuleHandleA@4\nGetModuleFileNameA@12\nVirtualProtect@16\nFlushInstructionCache@12\nGetCurrentProcess@0\nReadFile@20\nGetFileSize@8\nFindFirstFileA@8\nFindNextFileA@8\nFindClose@4\nGetPrivateProfileSectionA@16\nWritePrivateProfileStringA@16\nCreateFileA@28\nWriteFile@20\nCloseHandle@4\nSetFilePointer@16\nGetProcessHeap@0\nHeapAlloc@12\nHeapFree@12\nGetPrivateProfileIntA@16\nGetPrivateProfileStringA@24\nDisableThreadLibraryCalls@4\n' > kernel32.def
printf 'LIBRARY user32.dll\nEXPORTS\nGetAsyncKeyState@4\n' > user32.def
printf 'LIBRARY gdi32.dll\nEXPORTS\nCreateCompatibleDC@4\nDeleteDC@4\nSelectObject@8\nDeleteObject@4\nCreateFontA@56\nGetGlyphOutlineW@28\nAddFontResourceExA@12\nGetGlyphIndicesW@20\n' > gdi32.def
for l in kernel32 user32 gdi32; do $D/llvm-dlltool -m i386 -d $l.def -l $l.lib -k; done
clang --target=i686-pc-windows-msvc -O2 -msse2 -mfpmath=sse -fno-builtin -fno-stack-protector -mno-stack-arg-probe -Wall -Wno-misleading-indentation -c sharp_text.c -o sharp_text.obj
lld-link /dll /entry:DllMain /nodefaultlib /machine:x86 /subsystem:windows /safeseh:no sharp_text.obj kernel32.lib user32.lib gdi32.lib /out:spv3_sharp_text.dll
