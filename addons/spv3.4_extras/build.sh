#!/bin/sh
# Builds spv3.4_extras.dll from spv3_extras.c with clang + lld-link (LLVM 18). No Windows SDK needed:
# the import libraries are made from the functions the code actually uses, so this list can't go out of date.
set -e
cd "$(dirname "$0")"
D=${LLVM:-/usr/lib/llvm-18/bin}
clang --target=i686-pc-windows-msvc -O2 -msse2 -mfpmath=sse -fno-builtin -fno-stack-protector -mno-stack-arg-probe -Wall -Wno-misleading-indentation -c spv3_extras.c -o spv3_extras.obj
USER32="GetAsyncKeyState GetForegroundWindow GetWindowThreadProcessId SendInput"
GDI32="AddFontResourceExA CreateCompatibleDC CreateFontA DeleteDC DeleteObject GetGlyphIndicesW GetGlyphOutlineW SelectObject"
$D/llvm-nm spv3_extras.obj | awk '/ U __imp__/{print $2}' | sed 's/^__imp__//' | sort -u > imports.txt
{ echo "LIBRARY user32.dll"; echo EXPORTS; } > user32.def; { echo "LIBRARY gdi32.dll"; echo EXPORTS; } > gdi32.def; { echo "LIBRARY kernel32.dll"; echo EXPORTS; } > kernel32.def
while read f; do n=${f%@*}
  case " $USER32 " in *" $n "*) echo "$f" >> user32.def; continue;; esac
  case " $GDI32 " in *" $n "*) echo "$f" >> gdi32.def; continue;; esac
  echo "$f" >> kernel32.def
done < imports.txt
for l in kernel32 user32 gdi32; do $D/llvm-dlltool -m i386 -d $l.def -l $l.lib -k; done
lld-link /dll /entry:DllMain /nodefaultlib /machine:x86 /subsystem:windows /safeseh:no /Brepro spv3_extras.obj kernel32.lib user32.lib gdi32.lib /out:spv3.4_extras.dll
echo "built spv3.4_extras.dll - imports:"; cat kernel32.def user32.def gdi32.def | grep -v -e LIBRARY -e EXPORTS | tr '\n' ' '; echo
