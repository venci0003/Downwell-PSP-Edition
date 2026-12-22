# PackControls.ps1 - converts the PSP controls picture (psp/assets/controls_psp.png) into pack/controls.bin.
# The picture replaces the game's own gamepad/keyboard "sprControls" splash. It is stored as 8-bit indices into the
# game's global palette (pack/gfx_palette.bin) so the engine can draw it through the normal texture path.
# Output: u16 width, u16 height, then width*height palette indices (row by row). Index 0 is transparent (black).
# Usage (repo root):  powershell -ExecutionPolicy Bypass -File tools\PackControls.ps1
param(
    [string]$Png = "psp\assets\controls_psp.png",
    [string]$Pack = "pack",
    [int]$OutW = 384,
    [int]$OutH = 256,
    [string]$OutName = "controls.bin"
)
Add-Type -AssemblyName System.Drawing

$pal = [System.IO.File]::ReadAllBytes((Join-Path $Pack "gfx_palette.bin"))   # 256 x RGBA
function PalIdx([int]$r, [int]$g, [int]$b, [int]$a) {
    for ($i = 0; $i -lt 256; $i++) { if ($pal[$i*4] -eq $r -and $pal[$i*4+1] -eq $g -and $pal[$i*4+2] -eq $b -and $pal[$i*4+3] -eq $a) { return $i } }
    return -1
}
# white at every alpha level the palette offers: alphaIdx[a] = index (or -1)
$whiteIdx = New-Object 'int[]' 256
for ($a = 0; $a -lt 256; $a++) { $whiteIdx[$a] = -1 }
for ($i = 1; $i -lt 256; $i++) { if ($pal[$i*4] -eq 255 -and $pal[$i*4+1] -eq 255 -and $pal[$i*4+2] -eq 255 -and $pal[$i*4+3] -gt 0) { $whiteIdx[$pal[$i*4+3]] = $i } }
$waList = @(); for ($a = 1; $a -lt 256; $a++) { if ($whiteIdx[$a] -ge 0) { $waList += $a } }
function WhiteFor([int]$L) {      # nearest available white alpha to L
    $best = $waList[0]; $bd = 999
    foreach ($a in $waList) { $d = [math]::Abs($a - $L); if ($d -lt $bd) { $bd = $d; $best = $a } }
    return $whiteIdx[$best]
}
$redFull = PalIdx 255 0 0 255
$redDark = PalIdx 128 0 0 255
$redDim  = PalIdx 255 0 0 106
if ($redFull -lt 0 -or $redDark -lt 0 -or $redDim -lt 0) { throw "palette lacks the expected reds" }
# precompute the white lookup for every luminance
$wl = New-Object 'int[]' 256
for ($L = 0; $L -lt 256; $L++) { $wl[$L] = WhiteFor $L }

$bmp = New-Object System.Drawing.Bitmap (Resolve-Path $Png).Path
$W = $bmp.Width; $H = $bmp.Height
$rect = New-Object System.Drawing.Rectangle 0, 0, $W, $H
$data = $bmp.LockBits($rect, 'ReadOnly', 'Format32bppArgb')
$st = $data.Stride
$buf = New-Object byte[] ($st * $H)
[System.Runtime.InteropServices.Marshal]::Copy($data.Scan0, $buf, 0, $buf.Length)
$bmp.UnlockBits($data); $bmp.Dispose()

# Circle (menu back) and START (pause) are used by the game too, so they are highlighted red like the d-pad/nub/Cross.
# Coordinates are in source-picture pixels (1536x1024): Circle = disc around its centre, START = the pill with its label.
$circleX = 1343.5; $circleY = 456.5; $circleR = 47
$startX0 = 1146; $startX1 = 1272; $startY0 = 709; $startY1 = 757

$out = New-Object byte[] ($OutW * $OutH)
$sx = $W / $OutW; $sy = $H / $OutH
for ($oy = 0; $oy -lt $OutH; $oy++) {
    $y0 = [int][math]::Floor($oy * $sy); $y1 = [int][math]::Floor(($oy + 1) * $sy)
    for ($ox = 0; $ox -lt $OutW; $ox++) {
        $x0 = [int][math]::Floor($ox * $sx); $x1 = [int][math]::Floor(($ox + 1) * $sx)
        $sr = 0; $sg = 0; $sb = 0; $n = 0
        for ($y = $y0; $y -lt $y1; $y++) {
            $o = $y * $st + $x0 * 4
            for ($x = $x0; $x -lt $x1; $x++) { $sb += $buf[$o]; $sg += $buf[$o+1]; $sr += $buf[$o+2]; $n++; $o += 4 }
        }
        $r = $sr / $n; $g = $sg / $n; $b = $sb / $n
        $idx = 0
        $cx = ($x0 + $x1) / 2; $cy = ($y0 + $y1) / 2
        $extra = $false                                           # inside a button the game also uses (Circle, Start)?
        if ((($cx - $circleX) * ($cx - $circleX) + ($cy - $circleY) * ($cy - $circleY)) -le ($circleR * $circleR)) { $extra = $true }
        elseif ($cx -ge $startX0 -and $cx -le $startX1 -and $cy -ge $startY0 -and $cy -le $startY1) { $extra = $true }
        if (($r - $g) -gt 40 -and ($r - $b) -gt 40) {            # red parts (d-pad arrows, nub, Cross)
            if ($r -ge 190) { $idx = $redFull } elseif ($r -ge 100) { $idx = $redDark } elseif ($r -ge 45) { $idx = $redDim }
        } else {                                                  # white line art, anti-aliased as white with alpha over black
            $L = [int][math]::Min(255, (($r + $g + $b) / 3) * 1.25)
            if ($extra) {                                         # same art, drawn in red like the other used buttons
                if ($L -ge 190) { $idx = $redFull } elseif ($L -ge 100) { $idx = $redDark } elseif ($L -ge 45) { $idx = $redDim }
            } elseif ($L -ge 24) { $idx = $wl[$L] }
        }
        $out[$oy * $OutW + $ox] = [byte]$idx
    }
}
$fs = [System.IO.File]::Create((Join-Path $Pack $OutName))
$fs.WriteByte($OutW -band 255); $fs.WriteByte($OutW -shr 8); $fs.WriteByte($OutH -band 255); $fs.WriteByte($OutH -shr 8)
$fs.Write($out, 0, $out.Length); $fs.Close()
"wrote $(Join-Path $Pack $OutName): ${OutW}x${OutH}, $($out.Length + 4) bytes"
