#!/bin/bash
# one line per 60-pass window of a PSP dw_log.txt: time, logic/draw/vsync per pass, game steps, resulting game speed and picture rate
grep -E "^frame [0-9]+ " "$1" | sed -E 's/^frame ([0-9]+) +total ([0-9]+) ms +last60 ([0-9]+) ms +\[per frame us: logic ([0-9]+) drawcpu ([0-9]+) gpu [0-9]+ vsync ([0-9]+).* steps ([0-9]+) dry ([0-9]+) .*room=([A-Za-z0-9_]+).*/\1 \3 \4 \5 \6 \7 \8 \9/' | awk '{printf "pass %5d  %4d ms/60 passes  logic %5d draw %5d vsync %5d  steps %3d dry %3d  => game speed %.2fx  display %.1f fps  %s\n", $1, $2, $3, $4, $5, $6, $7, ($6*1000/$2)/60, 60*1000/$2, $8}'
