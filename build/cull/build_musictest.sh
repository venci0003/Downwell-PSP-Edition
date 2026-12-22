#!/bin/bash
# builds one do-nothing EBOOT per SND0 variant into build/musictest/<folder>/EBOOT.PBP (icons come from build/musictest/icons/<letter>.png)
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
build_one A "DW MUSIC A" build/musictest/snd/A_lp4_skip2048.AT3
build_one B "DW MUSIC B" build/musictest/snd/B_lp2_skip2048.AT3
build_one C "DW MUSIC C" build/musictest/snd/C_current.AT3
build_one D "DW MUSIC D" build/musictest/snd/D_lp4_15s_skip2048.AT3
build_one E "DW MUSIC E" build/musictest/snd/E_sm64_control.AT3     # control: the exact SND0 of the Super Mario 64 port on the stick (known to play), in the same do-nothing EBOOT
build_one G "DW MUSIC G" build/musictest/snd/G_ourdata_in_sm64_container.AT3     # round 2 (see mk_music_variants2.sh)
build_one H "DW MUSIC H" build/musictest/snd/H_lp4_notonal_nogain.AT3
build_one I "DW MUSIC I" build/musictest/snd/I_lp4_notonal.AT3
build_one J "DW MUSIC J" build/musictest/snd/J_lp4_nogain.AT3
ls -la build/musictest/DWMUSIC_*/EBOOT.PBP
