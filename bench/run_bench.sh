#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-or-later
# WhiskerWave FM1 on the FM-1's CPU: builds bench/fm1_bench.c with JieLi's pi32v2 compiler (the FPU flags the FM-1
# firmwares use) and runs it in fm1-emu. Each scenario runs twice (8 and 40 blocks); the difference is the cost of
# 32 blocks of audio. Prints instructions per sample against the budget (8,160 cycles a sample at 360 MHz).
#   JIELI_TOOLCHAIN=/path/to/toolchain EMU=/path/to/fm1-emu sh bench/run_bench.sh
set -eu
cd "$(dirname "$0")/.."
TC="$JIELI_TOOLCHAIN"; EMU="$EMU"; O=build/bench; mkdir -p "$O"
CC="$TC/pi32v2/bin/clang"; LIB="$TC/pi32v2/lib/r3"
FLAGS="-target pi32v2 -mcpu=r3 -mfprev1 -O2 -ffp-contract=off -ffreestanding -fno-builtin -Iengine -Ibuild/gen -std=c99"
SRC="engine/ww_engine.c engine/ww_build.c engine/ww_filter.c engine/ww_fx.c build/gen/ww_tables_gen.c build/gen/ww_presets_gen.c"
"$CC" -target pi32v2 -c bench/crt0.S -o "$O/crt0.o"
objs=""
for f in $SRC; do o="$O/$(basename "$f" .c).o"; "$CC" $FLAGS -c "$f" -o "$o"; objs="$objs $o"; done
# code size of the engine (without the tables)
ls "$TC/common/bin" "$TC/pi32v2/bin" > "$O/tools.txt" 2>&1 || true
( "$TC/common/bin/size" $objs 2>/dev/null || "$TC/common/bin/llvm-size" $objs 2>/dev/null || true ) | tee "$O/size.txt"
run() {   # scenario blocks -> instructions
    s=$1; b=$2; e="$O/s${s}_${b}"
    "$CC" $FLAGS -DSCEN=$s -DBLOCKS=$b -c bench/fm1_bench.c -o "$e.o"
    "$TC/pi32v2/bin/ld" -T bench/bench.ld -e _start "$O/crt0.o" "$e.o" $objs --start-group "$LIB/libc.a" "$LIB/libcompiler_rt.a" --end-group -o "$e.elf"
    "$TC/common/bin/objcopy" -O binary "$e.elf" "$e.text"
    python3 -c "import sys; b=open(sys.argv[1],'rb').read(); open(sys.argv[2],'wb').write(b'\0'*0x120+b)" "$e.text" "$e.bin"
    "$EMU" --bin "$e.bin" --entry 0x02000120 --steps 4000000000 > "$e.log" 2>&1 || true
    [ "$s$b" = "18" ] && tail -40 "$e.log" >&2
    sed -n 's/^stopped after \([0-9]*\) instructions.*/\1/p' "$e.log" | head -1
}
printf '%-44s %12s %10s\n' "scenario" "insn/sample" "of 8160" | tee "$O/report.txt"
for s in 0 1 2 3 4 5 6 7 8 10 11 12 13 14 15 16 17 18 19; do
    case $s in 0) n="idle";; 1) n="1 note, 1 voice";; 2) n="1 note, 16 unison";; 3) n="8 notes, 1 voice";; 4) n="8 notes x 8 unison";;
      5) n="4 notes x (16 A + 8 B)";; 6) n="8 notes x 8 unison, LP 24";; 7) n="all FX, 1 note";; 8) n="8 x (8 A + 4 B), Ladder, all FX";;
      10) n="FX: EQ";; 11) n="FX: drive";; 12) n="FX: chorus";; 13) n="FX: delay";; 14) n="FX: reverb";; 15) n="FX: disperser";;
      16) n="FX: opto";; 17) n="FX: OTT";; 18) n="FX: multiband";; 19) n="FX: clipper";; esac
    a=$(run $s 8); b=$(run $s 40)
    if [ -z "$a" ] || [ -z "$b" ]; then printf '%-44s %12s\n' "$n" "no result (see $O/s${s}_8.log)" | tee -a "$O/report.txt"; continue; fi
    python3 -c "import sys; a,b=int(sys.argv[1]),int(sys.argv[2]); x=(b-a)/(32*32); print('%-44s %12.0f %9.1f%%' % (sys.argv[3], x, 100*x/8160))" "$a" "$b" "$n" | tee -a "$O/report.txt"
done
for s in 20 21; do
    a=$(run $s 1); b=$(run $s 3)
    [ -n "$a" ] && [ -n "$b" ] && python3 -c "import sys; a,b=int(sys.argv[1]),int(sys.argv[2]); x=(b-a)/2; print('%-44s %12.0f insn = %.1f ms at 360 MHz' % (sys.argv[3], x, x/360e3))" "$a" "$b" "$([ $s = 20 ] && echo 'table build (32 frames, 9 levels)' || echo 'osc B frame build')" | tee -a "$O/report.txt"
done
