#!/bin/bash
# counts calls to soft-double helpers and libm in the PSP code generated for each engine file
export PSPDEV="$HOME/pspdev"; export PATH="$PSPDEV/bin:/usr/bin:/bin"
cd "$(dirname "$0")/../.."
W="$HOME/dwscan"; rm -rf "$W"; mkdir -p "$W"
for f in vm world builtins draw collide fast value gfx_psp shade audio save ds input pack; do
  psp-gcc -O2 -G0 -fsingle-precision-constant -Wno-unused-function -Ipsp/engine -I"$PSPDEV/psp/sdk/include" -S -o "$W/$f.s" psp/engine/$f.c 2>/dev/null || { echo "$f: compile failed"; continue; }
  n=$(grep -cE "jal\s+__(add|sub|mul|div|lt|gt|le|ge|eq|ne|cmp|float|fix|extend|trunc)[a-z]*df" "$W/$f.s")
  m=$(grep -cE "jal\s+(floor|ceil|fabs|sin|cos|sqrt|pow|atan2|fmod|round|atan|tan|log|exp)\s*$" "$W/$f.s")
  d=$(grep -cE "jal\s+(floorf|ceilf|sinf|cosf|sqrtf|powf|atan2f|fmodf|roundf)\s*$" "$W/$f.s")
  echo "$f: soft-double helper calls $n, double libm calls $m, float libm calls $d"
done
echo "--- which soft-double helpers, in which functions (vm.c, builtins.c, draw.c)"
for f in vm builtins draw collide world; do awk -v F=$f '/^[A-Za-z_0-9]+:$/ {fn=$1} /jal\s+__[a-z]*df/ {c[fn" "$2]++} END {for (k in c) print F": "k" x"c[k]}' "$W/$f.s"; done | sort | head -40
