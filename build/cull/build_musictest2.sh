#!/bin/bash
# round 3 of the XMB music tests: K (30 s, SM64's header relationships) and M (19 s, our header relationships): do-nothing EBOOTs like build_musictest.sh
set -e
cd "$(dirname "$0")/../.."
R="$(pwd)"
export PSPDEV="$HOME/pspdev"; export PATH="$PSPDEV/bin:/usr/bin:/bin"
build_one() {   # letter title sndfile
  local L="$1" T="$2" S="$3" W="$HOME/dwpsp/musictest_$1"
  rm -rf "$W"; mkdir -p "$W"; cp -r psp/musictest/. "$W/"; cd "$W"; mkdir build; cd build
  psp-cmake -DTEST_TITLE="$T" -DTEST_SND0="$R/$S" -DTEST_ICON="$R/build/musictest/icons/$L.png" -DTEST_NAME="$L" .. > cmake.log 2>&1 || { cat cmake.log; exit 1; }
  make 2>&1 | grep -E "error|warning" || true
  test -f EBOOT.PBP
  mkdir -p "$R/build/musictest/DWMUSIC_$L"; cp EBOOT.PBP "$R/build/musictest/DWMUSIC_$L/EBOOT.PBP"
  cd "$R"
}
build_one K "DW MUSIC K" build/musictest/snd/K_full30s_sm64hdr.AT3
build_one M "DW MUSIC M" build/musictest/snd/M_19s_ourhdr.AT3
ls -la build/musictest/DWMUSIC_K/EBOOT.PBP build/musictest/DWMUSIC_M/EBOOT.PBP
md5sum build/musictest/DWMUSIC_K/EBOOT.PBP build/musictest/DWMUSIC_M/EBOOT.PBP
