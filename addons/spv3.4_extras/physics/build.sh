#!/bin/sh
# Builds spv3_physics.dll: needs Box3D (github.com/erincatto/box3d at commit 1bec63c) in ./box3d, mingw-w64 crt headers in ./inc, and src/ = spv3_physics.c, b3_platform.c, minicrt.c, msvcrt.def, rigs.inc. Run with EXCLUDE="timer".
set -e
D=/usr/lib/llvm-18/bin
cd "$(dirname "$0")"
[ -d box3d ] || { git clone https://github.com/erincatto/box3d box3d && git -C box3d checkout 1bec63c; }
mkdir -p obj out
CF="--target=i686-w64-windows-gnu -O2 -msse2 -mfpmath=sse -fno-stack-protector -mno-stack-arg-probe -DNDEBUG -D_CRT_SECURE_NO_WARNINGS -Ibox3d/include -Ibox3d/src -Isrc -w -isystem inc -D__USE_MINGW_ANSI_STDIO=0"
rm -f obj/*.obj
for f in box3d/src/*.c; do
  b=$(basename $f .c)
  case " $EXCLUDE " in *" $b "*) continue;; esac
  clang $CF -c $f -o obj/b3_$b.obj
done
clang $CF -c src/b3_platform.c -o obj/b3_platform.obj
clang $CF -c src/minicrt.c -o obj/minicrt.obj
clang $CF -c src/spv3_physics.c -o obj/spv3_physics.obj
$D/llvm-dlltool -m i386 -d src/msvcrt.def -l obj/msvcrt.lib
( echo LIBRARY kernel32.dll; echo EXPORTS; $D/llvm-nm obj/*.obj | awk '/ U __imp__/{print $2}' | sed 's/^__imp__//' | grep '@' | sort -u ) > obj/k32.def
$D/llvm-dlltool -m i386 -d obj/k32.def -l obj/k32.lib -k
lld-link /lldmingw /dll /noentry /nodefaultlib /machine:x86 /safeseh:no obj/*.obj obj/msvcrt.lib obj/k32.lib /out:${1:-out/spv3_physics.dll}
ls -l ${1:-out/spv3_physics.dll}
