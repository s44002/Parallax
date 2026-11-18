# Renders WeaveTest.fx's pattern as a side-by-side still (left half = left eye, right half = right eye, each
# squeezed to half width) so the same crosstalk test can be shown through Lenovo's 3D Media Player, which uses
# BOE's ETSP path and its own interleaving instead of the game weaver (ETDX).
#   Open it in 3D Media Player with Format = Left-Right 3D, Aspect Ratio = Half Width.
param([string] $Out = (Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) 'weave_pattern_sbs.png'))
Add-Type -AssemblyName System.Drawing
$W = 3840; $H = 2400; $aspect = $W / $H

# Pattern coordinates match the shader: y in [-0.5, 0.5], x in [-aspect/2, aspect/2]
function P([double] $x, [double] $y) { New-Object Drawing.PointF ([float](($x + $aspect / 2) * $H)), ([float](($y + 0.5) * $H)) }
function S([double] $v) { [float]($v * $H) }

function Eye([bool] $right) {
    $bmp = New-Object Drawing.Bitmap $W, $H
    $g = [Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = 'AntiAlias'
    $g.Clear([Drawing.Color]::FromArgb(8, 8, 13))
    $c = if ($right) { P 0.42 -0.05 } else { P -0.42 -0.05 }
    $r = S 0.17
    $circle = if ($right) { [Drawing.Color]::FromArgb(255, 64, 217) } else { [Drawing.Color]::FromArgb(64, 230, 255) }
    $g.FillEllipse((New-Object Drawing.SolidBrush $circle), $c.X - $r, $c.Y - $r, 2 * $r, 2 * $r)
    $white = [Drawing.Brushes]::White
    $x = P 0 -0.05
    $g.FillRectangle($white, $x.X - (S 0.004), $x.Y - (S 0.07), (S 0.008), (S 0.14))
    $g.FillRectangle($white, $x.X - (S 0.07), $x.Y - (S 0.004), (S 0.14), (S 0.008))
    $d = if ($right) { -0.0125 } else { 0.0125 }
    $q = P $d 0.30
    $g.FillRectangle((New-Object Drawing.SolidBrush ([Drawing.Color]::FromArgb(255, 209, 51))), $q.X - (S 0.07), $q.Y - (S 0.07), (S 0.14), (S 0.14))
    $g.Dispose()
    $bmp
}

$left = Eye $false; $rightImg = Eye $true
$sbs = New-Object Drawing.Bitmap $W, $H
$g = [Drawing.Graphics]::FromImage($sbs)
$g.InterpolationMode = 'HighQualityBicubic'
$g.DrawImage($left, (New-Object Drawing.Rectangle 0, 0, ($W / 2), $H))
$g.DrawImage($rightImg, (New-Object Drawing.Rectangle ($W / 2), 0, ($W / 2), $H))
$g.Dispose()
$sbs.Save($Out, [Drawing.Imaging.ImageFormat]::Png)
$left.Dispose(); $rightImg.Dispose(); $sbs.Dispose()
Get-Item $Out | Select-Object FullName, Length
