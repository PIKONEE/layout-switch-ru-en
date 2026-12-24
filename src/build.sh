#!/bin/bash
# Сборка: bash src/build.sh  (нужен только clang из Android NDK)
set -e
cd "$(dirname "$0")"
B=${NDK:-/d/Android/sdk/ndk/28.2.13676358}/toolchains/llvm/prebuilt/windows-x86_64/bin
mkdir -p obj
libs=()
imp() { # библиотека импорта из списка функций, встречающихся в win.h
  { echo "LIBRARY $1.dll"; echo EXPORTS; shift_from=$2; sed -n "/^\/\/ $2/,/^\/\/ $3/p" win.h | grep -oE '[A-Za-z_0-9]+\(' | tr -d '(' | grep -E "$4" | sort -u; } > obj/$1.def
  "$B/llvm-dlltool" -m i386:x86-64 -d obj/$1.def -l obj/lib$1.a; libs+=(obj/lib$1.a)
}
imp kernel32 kernel32 user32 .
imp user32 user32 прочие .
imp gdi32 прочие ZZZ 'CreateFont|DeleteObject'
imp shell32 прочие ZZZ Shell_
imp advapi32 прочие ZZZ '^Reg'
"$B/llvm-rc" //C 65001 //FO obj/app.res app.rc
"$B/clang" --target=x86_64-w64-windows-gnu -Oz $DEF -Wall -Wno-incompatible-pointer-types -Wno-unused-function -ffreestanding -fno-builtin -fno-stack-protector \
  -fno-asynchronous-unwind-tables -fno-ident -mno-stack-arg-probe -c main.c -o obj/main.o
"$B/ld.lld" -m i386pep --subsystem windows -e start -s --gc-sections --dynamicbase --high-entropy-va --nxcompat -o "${OUT:-../Raskladka.exe}" obj/main.o obj/app.res "${libs[@]}"
rm -rf obj
ls -l "${OUT:-../Raskladka.exe}"
