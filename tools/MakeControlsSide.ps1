# NOTE: no longer used for the shipped picture. psp/assets/controls_side.png is now the user's own finished 1024x1536 drawing, packed directly:
#   powershell -ExecutionPolicy Bypass -File tools\PackControls.ps1 -Png psp\assets\controls_side.png -OutW 272 -OutH 480 -OutName controls_side.bin
# This script made the earlier version (kept as psp/assets/controls_side_old.png); run it with -Out to regenerate that one.
# MakeControlsSide.ps1 - builds the sideways-play controls picture (psp/assets/controls_side.png, 544x960) from the hand-drawn
# sketch psp/assets/controls_side_source.png: crops the console drawing, removes the yellow annotation marks, tints the L tab red
# (the buttons the game uses are red, like on the normal controls picture) and writes the labels. PackControls.ps1 then turns the result
# into pack/controls_side.bin (272x480, palette indices).
# Usage (repo root):  powershell -ExecutionPolicy Bypass -File tools\MakeControlsSide.ps1
param(
    [string]$Src = "psp\assets\controls_side_source.png",
    [string]$Out = "psp\assets\controls_side_old.png",
    [int]$CropX = 420, [int]$CropY = 0, [int]$W = 544, [int]$H = 960
)
Add-Type -AssemblyName System.Drawing

$srcBmp = New-Object System.Drawing.Bitmap (Resolve-Path $Src).Path
$bmp = New-Object System.Drawing.Bitmap $W, $H, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.Clear([System.Drawing.Color]::Black)
$g.DrawImage($srcBmp, (New-Object System.Drawing.Rectangle 0, 0, $W, $H), (New-Object System.Drawing.Rectangle $CropX, $CropY, $W, $H), [System.Drawing.GraphicsUnit]::Pixel)
$g.Dispose(); $srcBmp.Dispose()

# 1. remove the yellow marks (yellow = strong red and green, weak blue; the real art is white or red)
$rect = New-Object System.Drawing.Rectangle 0, 0, $W, $H
$data = $bmp.LockBits($rect, 'ReadWrite', 'Format32bppArgb')
$st = $data.Stride
$buf = New-Object byte[] ($st * $H)
[System.Runtime.InteropServices.Marshal]::Copy($data.Scan0, $buf, 0, $buf.Length)
$removed = 0
for ($y = 0; $y -lt $H; $y++) {
    $o = $y * $st
    for ($x = 0; $x -lt $W; $x++) {
        $b = $buf[$o]; $gg = $buf[$o + 1]; $r = $buf[$o + 2]
        if (($r - $b) -gt 40 -and ($gg - $b) -gt 40 -and [math]::Abs($r - $gg) -lt 70) { $buf[$o] = 0; $buf[$o + 1] = 0; $buf[$o + 2] = 0; $removed++ }
        $o += 4
    }
}
# 2. the L tab (the menu button) in red: every light pixel inside its box becomes red of the same brightness
$lx0 = 0; $lx1 = 64; $ly0 = 704; $ly1 = 828        # box in picture pixels, measured on the cropped drawing
for ($y = $ly0; $y -lt $ly1; $y++) {
    for ($x = $lx0; $x -lt $lx1; $x++) {
        $o = $y * $st + $x * 4
        $b = $buf[$o]; $gg = $buf[$o + 1]; $r = $buf[$o + 2]
        $L = [int][math]::Min(255, (($r + $gg + $b) / 3) * 1.25)
        if ($L -ge 45 -and ($r - $gg) -le 40) { $buf[$o] = 0; $buf[$o + 1] = 0; $buf[$o + 2] = [byte]$L }
    }
}
[System.Runtime.InteropServices.Marshal]::Copy($buf, 0, $data.Scan0, $buf.Length)
$bmp.UnlockBits($data)

# 3. labels, inside the empty "screen" of the drawing
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::SingleBitPerPixel
$fBig = New-Object System.Drawing.Font "Consolas", 34, ([System.Drawing.FontStyle]::Bold), ([System.Drawing.GraphicsUnit]::Pixel)
$fKey = New-Object System.Drawing.Font "Consolas", 40, ([System.Drawing.FontStyle]::Bold), ([System.Drawing.GraphicsUnit]::Pixel)
$fTxt = New-Object System.Drawing.Font "Consolas", 26, ([System.Drawing.FontStyle]::Bold), ([System.Drawing.GraphicsUnit]::Pixel)
$white = [System.Drawing.Brushes]::White
$red = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(255, 0, 0))
$x0 = 104
$g.DrawString("CONTROLS", $fBig, $white, $x0, 60)
$g.FillRectangle($white, $x0, 108, 330, 3)
$y = 175
foreach ($e in @(
        @("NUB", "MOVE LEFT / RIGHT", "ALSO MOVES IN MENUS"),
        @("D-PAD", "JUMP / SHOOT / OK", "ANY DIRECTION"),
        @("L", "PAUSE MENU", ""))) {
    $g.DrawString($e[0], $fKey, $red, $x0, $y)
    $g.DrawString($e[1], $fTxt, $white, $x0, $y + 50)
    if ($e[2] -ne "") { $g.DrawString($e[2], $fTxt, $white, $x0, $y + 82) }
    $y += 170
}
$g.DrawString("PRESS ANY BUTTON", $fTxt, $red, $x0, 640)         # blinks: main.c covers packed rect x 48..184, y 316..340 with black on the "off" frames
$g.Dispose()
$bmp.Save((Join-Path (Get-Location) $Out), [System.Drawing.Imaging.ImageFormat]::Png)
$bmp.Dispose()
"wrote ${Out}: ${W}x${H} (removed $removed yellow pixels)"
