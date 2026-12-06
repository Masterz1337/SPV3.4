#!/bin/sh
# Builds spv3_discord.dll with clang + lld-link (LLVM 18). No Windows SDK needed.
set -e
cd "$(dirname "$0")"
D=${LLVM:-/usr/lib/llvm-18/bin}
clang --target=i686-pc-windows-msvc -O2 -fno-builtin -fno-stack-protector -mno-stack-arg-probe -Wall -c spv3_discord.c -o spv3_discord.obj
{ echo "LIBRARY kernel32.dll"; echo EXPORTS; $D/llvm-nm spv3_discord.obj | awk '/ U __imp__/{print $2}' | sed 's/^__imp__//'; } > kernel32.def
$D/llvm-dlltool -m i386 -d kernel32.def -l kernel32.lib -k
lld-link /dll /entry:DllMain@12 /nodefaultlib /machine:x86 /subsystem:windows /safeseh:no /Brepro spv3_discord.obj kernel32.lib /out:spv3_discord.dll
echo built spv3_discord.dll
