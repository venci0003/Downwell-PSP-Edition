# MakeIntro.ps1 - draws the first screen the player sees (psp/assets/intro.png, 480x272): "turn your PSP sideways".
# It is shown in the normal landscape orientation, before the game starts, because that is how the console is held at launch.
# The picture is made from plain shapes, pixel letters and text (no game art), in the same white-on-black pixel style as the controls picture.
# PackControls.ps1 turns it into pack/intro.bin:
#   powershell -ExecutionPolicy Bypass -File tools\MakeIntro.ps1
#   powershell -ExecutionPolicy Bypass -File tools\PackControls.ps1 -Png psp\assets\intro.png -OutW 480 -OutH 272 -OutName intro.bin
# The blinking "THEN PRESS ANY BUTTON" line sits in the rectangle printed at the end; main.c (boot_screens) covers it with black on the "off" frames.
# -Zoom N additionally writes a nearest-neighbour enlargement next to the PNG (intro_zoomN.png), for checking the small pixel details.
param([string]$Out = "psp\assets\intro.png", [int]$Zoom = 0)
Add-Type -AssemblyName System.Drawing

$W = 480; $H = 272
$white = [System.Drawing.Color]::White
$red = [System.Drawing.Color]::FromArgb(255, 255, 0, 0)
$black = [System.Drawing.Color]::Black
$pen2 = New-Object System.Drawing.Pen $white, 2
$pen1 = New-Object System.Drawing.Pen $white, 1
$penR1 = New-Object System.Drawing.Pen $red, 1
$penR2 = New-Object System.Drawing.Pen $red, 2
$brRed = New-Object System.Drawing.SolidBrush $red
$brWhite = New-Object System.Drawing.SolidBrush $white

function Add-RoundRect($path, [int]$x, [int]$y, [int]$w, [int]$h, [int]$r) {
    $d = 2 * $r
    $path.AddArc($x, $y, $d, $d, 180, 90); $path.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
    $path.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90); $path.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
    $path.CloseFigure()
}
function Draw-RoundRect($g, $pen, [int]$x, [int]$y, [int]$w, [int]$h, [int]$r) {
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath
    Add-RoundRect $p $x $y $w $h $r
    $g.DrawPath($pen, $p); $p.Dispose()
}

# 3x5 pixel letters for the tiny "SONY" and "PSP" marks on the console (rows top to bottom, # = lit)
$glyph = @{
    'S' = @('.##', '#..', '.#.', '..#', '##.')
    'O' = @('###', '#.#', '#.#', '#.#', '###')
    'N' = @('#.#', '###', '###', '#.#', '#.#')
    'Y' = @('#.#', '#.#', '.#.', '.#.', '.#.')
    'P' = @('###', '#.#', '###', '#..', '#..')
}
function Draw-Pixels($b, [int]$x, [int]$y, [string]$text, $color) {
    foreach ($ch in $text.ToCharArray()) {
        $rows = $glyph[[string]$ch]
        for ($r = 0; $r -lt 5; $r++) { for ($c = 0; $c -lt 3; $c++) { if ($rows[$r][$c] -eq '#') { $b.SetPixel($x + $c, $y + $r, $color) } } }
        $x += 4
    }
}
# 5x5 face-button symbols
$sym = @{
    'tri' = @('..#..', '.#.#.', '.#.#.', '#...#', '#####')
    'cir' = @('.###.', '#...#', '#...#', '#...#', '.###.')
    'crs' = @('#...#', '.#.#.', '..#..', '.#.#.', '#...#')
    'sqr' = @('#####', '#...#', '#...#', '#...#', '#####')
}
function Draw-Symbol($b, [int]$cx, [int]$cy, [string]$name, $color) {
    $rows = $sym[$name]
    for ($r = 0; $r -lt 5; $r++) { for ($c = 0; $c -lt 5; $c++) { if ($rows[$r][$c] -eq '#') { $b.SetPixel($cx - 2 + $c, $cy - 2 + $r, $color) } } }
}

# The console held normally, 172x74, drawn like the controls picture (white outlines, red where the D-pad end is):
# SONY and the D-pad (four rounded keys with red triangles) and the nub (red dots) on the left, the screen in the middle,
# the four face buttons on the right, the Home button, the PSP mark and the Select / Start pills in the strip under the screen,
# and the L / R shoulder buttons on the top edge.
function New-PspIcon {
    $b = New-Object System.Drawing.Bitmap 172, 74, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($b)
    $g.Clear($black)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::None
    $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::Half

    # shoulder buttons peeking over the top edge: L (red, the pause key) left, R right
    Draw-RoundRect $g $penR1 12 1 36 11 4
    Draw-RoundRect $g $pen1 124 1 36 11 4
    # body (filled black first so only the bumps of the shoulder buttons show above it)
    $bp = New-Object System.Drawing.Drawing2D.GraphicsPath
    Add-RoundRect $bp 1 5 169 68 17
    $g.FillPath((New-Object System.Drawing.SolidBrush $black), $bp)
    $g.DrawPath($pen2, $bp)
    # screen
    $g.DrawRectangle($pen2, 43, 11, 85, 47)
    # SONY above the D-pad
    Draw-Pixels $b 10 9 'SONY' $white
    # D-pad: four rounded keys around (22,31), each with a red triangle
    foreach ($k in @(@(22, 22, 'u'), @(22, 40, 'd'), @(13, 31, 'l'), @(31, 31, 'r'))) {
        $cx = $k[0]; $cy = $k[1]
        Draw-RoundRect $g $pen1 ($cx - 4) ($cy - 4) 8 8 2
        switch ($k[2]) {
            'u' { $pts = @((New-Object System.Drawing.Point $cx, ($cy - 2)), (New-Object System.Drawing.Point ($cx - 2), ($cy + 1)), (New-Object System.Drawing.Point ($cx + 2), ($cy + 1))) }
            'd' { $pts = @((New-Object System.Drawing.Point $cx, ($cy + 2)), (New-Object System.Drawing.Point ($cx - 2), ($cy - 1)), (New-Object System.Drawing.Point ($cx + 2), ($cy - 1))) }
            'l' { $pts = @((New-Object System.Drawing.Point ($cx - 2), $cy), (New-Object System.Drawing.Point ($cx + 1), ($cy - 2)), (New-Object System.Drawing.Point ($cx + 1), ($cy + 2))) }
            'r' { $pts = @((New-Object System.Drawing.Point ($cx + 2), $cy), (New-Object System.Drawing.Point ($cx - 1), ($cy - 2)), (New-Object System.Drawing.Point ($cx - 1), ($cy + 2))) }
        }
        $g.FillPolygon($brRed, [System.Drawing.Point[]]$pts)
    }
    # analog nub: white ring, red dotted disc
    $g.DrawEllipse($pen1, 15, 49, 14, 14)
    for ($y = -5; $y -le 5; $y++) { for ($x = -5; $x -le 5; $x++) { if (($x * $x + $y * $y) -le 22 -and ((($x + $y) % 2) -eq 0)) { $b.SetPixel(22 + $x, 56 + $y, $red) } } }
    # face buttons: diamond around (150,29)
    foreach ($k in @(@(150, 18, 'tri'), @(161, 29, 'cir'), @(150, 40, 'crs'), @(139, 29, 'sqr'))) {
        $g.DrawEllipse($pen1, $k[0] - 5, $k[1] - 5, 10, 10)
        Draw-Symbol $b $k[0] $k[1] $k[2] $white
    }
    # strip under the screen: Home button, PSP mark, Select and Start pills
    Draw-RoundRect $g $pen1 47 62 13 7 3
    Draw-Pixels $b 80 63 'PSP' $white
    Draw-RoundRect $g $pen1 104 63 11 5 2
    Draw-RoundRect $g $pen1 119 63 11 5 2
    # speaker dots at the right of the face buttons
    foreach ($y in @(48, 52)) { foreach ($x in @(146, 150, 154)) { $b.SetPixel($x, $y, $white) } }
    $g.Dispose()
    return $b
}

$bmp = New-Object System.Drawing.Bitmap $W, $H, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.Clear($black)
$g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::None
$g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::SingleBitPerPixel
$fTitle = New-Object System.Drawing.Font "Consolas", 30, ([System.Drawing.FontStyle]::Bold), ([System.Drawing.GraphicsUnit]::Pixel)
$fLab = New-Object System.Drawing.Font "Consolas", 16, ([System.Drawing.FontStyle]::Bold), ([System.Drawing.GraphicsUnit]::Pixel)
$fTxt = New-Object System.Drawing.Font "Consolas", 17, ([System.Drawing.FontStyle]::Bold), ([System.Drawing.GraphicsUnit]::Pixel)
$fPrompt = New-Object System.Drawing.Font "Consolas", 20, ([System.Drawing.FontStyle]::Bold), ([System.Drawing.GraphicsUnit]::Pixel)
$sf = New-Object System.Drawing.StringFormat; $sf.Alignment = [System.Drawing.StringAlignment]::Center; $sf.FormatFlags = [System.Drawing.StringFormatFlags]::NoWrap

# title
$g.DrawString("TURN YOUR PSP SIDEWAYS", $fTitle, $brWhite, (New-Object System.Drawing.RectangleF 0, 8, $W, 40), $sf)
$g.FillRectangle($brWhite, 30, 50, 420, 2)

# the console now, an arrow, the console turned (left side down, D-pad at the bottom)
$land = New-PspIcon
$port = $land.Clone(); $port.RotateFlip([System.Drawing.RotateFlipType]::Rotate270FlipNone)      # counter-clockwise: the left side (D-pad) goes down
$g.DrawImage($land, 14, 62)
$g.DrawImage($port, 362, 55)
$g.DrawString("NORMAL", $fLab, $brWhite, (New-Object System.Drawing.RectangleF 20, 140, 160, 22), $sf)
$arrow = New-Object System.Drawing.Pen $white, 5
$arrow.CustomEndCap = New-Object System.Drawing.Drawing2D.AdjustableArrowCap 4, 4
$g.DrawLine($arrow, 204, 100, 340, 100)
$g.DrawString("LEFT SIDE DOWN", $fLab, $brRed, (New-Object System.Drawing.RectangleF 192, 112, 160, 22), $sf)

# why
$g.DrawString("THE GAME RUNS BETTER", $fTxt, $brWhite, (New-Object System.Drawing.RectangleF 20, 176, 300, 24), $sf)
$g.DrawString("WITH THE D-PAD END DOWN", $fTxt, $brWhite, (New-Object System.Drawing.RectangleF 20, 198, 300, 24), $sf)
$g.DrawString("THEN PRESS ANY BUTTON", $fPrompt, $brRed, (New-Object System.Drawing.RectangleF 0, 236, $W, 28), $sf)
$g.Dispose()
$outPath = Join-Path (Get-Location) $Out
$bmp.Save($outPath, [System.Drawing.Imaging.ImageFormat]::Png)
if ($Zoom -gt 1) {
    $z = New-Object System.Drawing.Bitmap ($W * $Zoom), ($H * $Zoom), ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $zg = [System.Drawing.Graphics]::FromImage($z)
    $zg.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::NearestNeighbor
    $zg.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::Half
    $zg.DrawImage($bmp, 0, 0, ($W * $Zoom), ($H * $Zoom)); $zg.Dispose()
    $z.Save(($outPath -replace '\.png$', "_zoom$Zoom.png"), [System.Drawing.Imaging.ImageFormat]::Png); $z.Dispose()
}
$bmp.Dispose()
"wrote ${Out}: ${W}x${H}; blinking prompt rectangle x 100..380, y 232..264"
