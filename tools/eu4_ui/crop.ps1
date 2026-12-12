<#
.SYNOPSIS
  Crops and/or scales a capture (PNG or BMP) for inspection or side-by-side comparison.
.EXAMPLE
  powershell -File tools\eu4_ui\crop.ps1 -In a.png -Out top.png -X 0 -Y 0 -W 1200 -H 120
  powershell -File tools\eu4_ui\crop.ps1 -In a.png -Out small.png -Scale 0.5
#>
param([Parameter(Mandatory)][string]$In, [Parameter(Mandatory)][string]$Out, [int]$X = 0, [int]$Y = 0, [int]$W = 0, [int]$H = 0,
	[double]$Scale = 1.0)
Add-Type -AssemblyName System.Drawing
$src = [System.Drawing.Bitmap]::FromFile($In)
try {
	if($W -le 0) { $W = $src.Width - $X }
	if($H -le 0) { $H = $src.Height - $Y }
	$ow = [int]($W * $Scale); $oh = [int]($H * $Scale)
	$dst = New-Object System.Drawing.Bitmap($ow, $oh)
	$g = [System.Drawing.Graphics]::FromImage($dst)
	$g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
	$g.DrawImage($src, (New-Object System.Drawing.Rectangle(0, 0, $ow, $oh)), (New-Object System.Drawing.Rectangle($X, $Y, $W, $H)), [System.Drawing.GraphicsUnit]::Pixel)
	$g.Dispose()
	$dst.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
	$dst.Dispose()
} finally { $src.Dispose() }
