#!/bin/bash
# usage: selftest.sh [cull,ds]   - normal build, then an AddressSanitizer+UBSan build of the same tests
cd "$(dirname "$0")/../.."
REPO="$(pwd)"
export DW_SELFTEST="${1:-cull,ds}"
[ "$DW_SELFTEST" = "trophy" ] || export DW_NOTROPHY=1      # (the achievements suite runs on its own: objTrophy would sit inside the other suites' regions)
bash tools/build_linux.sh 10 0 2>&1 | grep -E "BUILD|error|selftest|FAIL|checks|deactivated|ds "
echo "---- ASan/UBSan build"
cd "$HOME/dwlinux" && gcc -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -std=gnu99 -o dwtest_asan pack.c value.c vm.c world.c builtins.c draw.c collide.c input.c save.c audio.c ds.c shade.c fast.c trophy.c selftest.c gfx_soft.c pngw.c test_linux.c -lm 2>asan_build.log || { grep error asan_build.log | head; exit 1; }
ASAN_OPTIONS=detect_leaks=0 ./dwtest_asan "$REPO/pack" 10 0 2>&1 | grep -E "selftest|FAIL|checks|deactivated|ERROR|runtime error|SUMMARY" | head -30
