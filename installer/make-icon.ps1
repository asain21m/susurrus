# Draws the app icon (the logo's leaf on a rounded panel-coloured tile) and writes installer\Susurrus.ico
# with PNG-compressed images from 16 to 256 px. Same leaf geometry as VibeFXEditor::buildLogo().
# Run again only if the logo changes: the .ico is committed next to this script.
param([string]$Out = (Join-Path $PSScriptRoot "Susurrus.ico"))
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing

function New-Quad([System.Drawing.Drawing2D.GraphicsPath]$p, [System.Drawing.PointF]$a, [System.Drawing.PointF]$q, [System.Drawing.PointF]$b) {
    # quadratic -> cubic
    $c1 = New-Object System.Drawing.PointF ($a.X + 2 / 3 * ($q.X - $a.X)), ($a.Y + 2 / 3 * ($q.Y - $a.Y))
    $c2 = New-Object System.Drawing.PointF ($b.X + 2 / 3 * ($q.X - $b.X)), ($b.Y + 2 / 3 * ($q.Y - $b.Y))
    $p.AddBezier($a, $c1, $c2, $b)
}
function P([float]$x, [float]$y) { New-Object System.Drawing.PointF $x, $y }

function New-IconPng([int]$size) {
    $bmp = New-Object System.Drawing.Bitmap $size, $size, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = "AntiAlias"; $g.PixelOffsetMode = "HighQuality"; $g.Clear([System.Drawing.Color]::Transparent)

    # tile: panel colour, thin outline, rounded corners
    $r = [Math]::Max(2.0, $size * 0.2); $inset = [Math]::Max(0.5, $size / 64.0)
    $w = $size - 2 * $inset
    $tile = New-Object System.Drawing.Drawing2D.GraphicsPath
    $tile.AddArc($inset, $inset, 2 * $r, 2 * $r, 180, 90)
    $tile.AddArc($inset + $w - 2 * $r, $inset, 2 * $r, 2 * $r, 270, 90)
    $tile.AddArc($inset + $w - 2 * $r, $inset + $w - 2 * $r, 2 * $r, 2 * $r, 0, 90)
    $tile.AddArc($inset, $inset + $w - 2 * $r, 2 * $r, 2 * $r, 90, 90)
    $tile.CloseFigure()
    $panel = [System.Drawing.Color]::FromArgb(255, 0x34, 0x27, 0x1f)
    $g.FillPath((New-Object System.Drawing.SolidBrush $panel), $tile)
    $g.DrawPath((New-Object System.Drawing.Pen ([System.Drawing.Color]::FromArgb(255, 0x5c, 0x46, 0x38)), ([Math]::Max(1.0, $size / 64.0))), $tile)

    # leaf in logo units (x 13..33, y 19..44), centred and scaled to ~66% of the tile
    $s = $size * 0.66 / 25.0
    $ox = $size / 2 - 22.5 * $s; $oy = $size / 2 - 31.5 * $s
    $T = { param($x, $y) P ($ox + $x * $s) ($oy + $y * $s) }
    $leaf = New-Object System.Drawing.Drawing2D.GraphicsPath
    New-Quad $leaf (& $T 13 44) (& $T 13 23) (& $T 31 19)
    New-Quad $leaf (& $T 31 19) (& $T 33 40) (& $T 13 44)
    $leaf.CloseFigure()
    $g.FillPath((New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(255, 0x7d, 0x9b, 0x74))), $leaf)

    if ($size -ge 24) {
        $vein = New-Object System.Drawing.Drawing2D.GraphicsPath
        New-Quad $vein (& $T 14 42.5) (& $T 21 32) (& $T 28.5 22)
        $pen = New-Object System.Drawing.Pen $panel, ([float]([Math]::Max(1.0, 1.1 * $s)))
        $pen.StartCap = "Round"; $pen.EndCap = "Round"
        $g.DrawPath($pen, $vein)
    }
    $g.Dispose()
    $ms = New-Object System.IO.MemoryStream
    $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()
    , $ms.ToArray()
}

$sizes = 16, 24, 32, 48, 64, 128, 256
$images = foreach ($sz in $sizes) { , (New-IconPng $sz) }

$fs = [System.IO.File]::Create($Out)
$bw = New-Object System.IO.BinaryWriter $fs
$bw.Write([UInt16]0); $bw.Write([UInt16]1); $bw.Write([UInt16]$sizes.Count)
$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
    $d = if ($sizes[$i] -ge 256) { 0 } else { $sizes[$i] }
    $bw.Write([byte]$d); $bw.Write([byte]$d); $bw.Write([byte]0); $bw.Write([byte]0)
    $bw.Write([UInt16]1); $bw.Write([UInt16]32)
    $bw.Write([UInt32]$images[$i].Length); $bw.Write([UInt32]$offset)
    $offset += $images[$i].Length
}
foreach ($img in $images) { $bw.Write($img) }
$bw.Close()
Write-Host "Wrote $Out"
