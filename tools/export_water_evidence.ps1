param(
    [Parameter(Mandatory)][string]$CaptureDirectory,
    [Parameter(Mandatory)][string]$Destination,
    [string]$View = 'pacific-close'
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName PresentationCore,WindowsBase
$rows = @(Import-Csv -LiteralPath (Join-Path $CaptureDirectory 'water.tsv') -Delimiter "`t" | Where-Object view -eq $View)
if ($rows.Count -lt 2) { throw "The $View capture has fewer than two frames" }
$encoder = [Windows.Media.Imaging.GifBitmapEncoder]::new()
$delays = [System.Collections.Generic.List[ushort]]::new()
for ($i = 0; $i -lt $rows.Count; ++$i) {
    $row = $rows[$i]
    $number = [int]$row.frame
    if ($number -ne $i) { throw "The $View sequence is missing frame $i" }
    $path = Join-Path $CaptureDirectory "$View-$number.bmp"
    $frame = [Windows.Media.Imaging.BitmapFrame]::Create([Uri]$path,
        [Windows.Media.Imaging.BitmapCreateOptions]::IgnoreImageCache, [Windows.Media.Imaging.BitmapCacheOption]::OnLoad)
    $width = [int]$row.roi_width
    $height = [int]$row.roi_height
    $crop = [Windows.Media.Imaging.CroppedBitmap]::new($frame,
        [Windows.Int32Rect]::new([int]([Math]::Floor(($frame.PixelWidth - $width) / 2)),
            [int]([Math]::Floor(($frame.PixelHeight - $height) / 2)), $width, $height))
    $earlier = if ($i + 1 -lt $rows.Count) { $row } else { $rows[$i - 1] }
    $later = if ($i + 1 -lt $rows.Count) { $rows[$i + 1] } else { $row }
    $elapsed = [double]::Parse($later.elapsed_ms, [Globalization.CultureInfo]::InvariantCulture) -
        [double]::Parse($earlier.elapsed_ms, [Globalization.CultureInfo]::InvariantCulture)
    $delays.Add([ushort]([Math]::Clamp([Math]::Round($elapsed / 10), 1, 65535)))
    $encoder.Frames.Add([Windows.Media.Imaging.BitmapFrame]::Create($crop))
}
$stream = [IO.MemoryStream]::new()
try {
    $encoder.Save($stream)
    $gif = $stream.ToArray()
} finally { $stream.Dispose() }

# Add the standard repeat extension after the global palette, if present.
$palette = if ($gif[10] -band 0x80) { 3 * (2 -shl ($gif[10] -band 7)) } else { 0 }
$start = 13 + $palette
$loop = [byte[]](@(0x21, 0xff, 0x0b) + [Text.Encoding]::ASCII.GetBytes('NETSCAPE2.0') + @(3, 1, 0, 0, 0))
function Get-GifSubBlockEnd([int]$Offset) {
    while ($Offset -lt $gif.Length) {
        $length = $gif[$Offset]
        $Offset += 1 + $length
        if ($length -eq 0) { return $Offset }
    }
    throw 'Truncated GIF data blocks'
}

# The WPF encoder can drop per-frame delays. Write a Graphic Control Extension
# for each opaque image block using the recorded interval.
[Text.Encoding]::ASCII.GetBytes('GIF89a').CopyTo($gif, 0)
$stream = [IO.File]::Create($Destination)
try {
    $stream.Write($gif, 0, $start)
    $stream.Write($loop, 0, $loop.Length)
    $offset = $start
    $frameNumber = 0
    while ($offset -lt $gif.Length) {
        if ($gif[$offset] -eq 0x3b) {
            $stream.WriteByte(0x3b)
            break
        }
        if ($gif[$offset] -eq 0x21) {
            $next = Get-GifSubBlockEnd ($offset + 2)
            if ($gif[$offset + 1] -ne 0xf9) { $stream.Write($gif, $offset, $next - $offset) }
        } elseif ($gif[$offset] -eq 0x2c) {
            $packed = $gif[$offset + 9]
            $localPalette = if ($packed -band 0x80) { 3 * (2 -shl ($packed -band 7)) } else { 0 }
            $next = Get-GifSubBlockEnd ($offset + 11 + $localPalette)
            $delay = $delays[$frameNumber]
            $gce = [byte[]]@(0x21, 0xf9, 4, 0x04, ($delay -band 255), ($delay -shr 8), 0, 0)
            $stream.Write($gce, 0, $gce.Length)
            $stream.Write($gif, $offset, $next - $offset)
            ++$frameNumber
        } else {
            throw "Unexpected GIF block at offset $offset"
        }
        $offset = $next
    }
    if ($frameNumber -ne $rows.Count) { throw 'GIF image-block count differs from the capture' }
} finally { $stream.Dispose() }
$check = [Windows.Media.Imaging.GifBitmapDecoder]::new([Uri]$Destination,
    [Windows.Media.Imaging.BitmapCreateOptions]::IgnoreImageCache, [Windows.Media.Imaging.BitmapCacheOption]::OnLoad)
if ($check.Frames.Count -ne $rows.Count) { throw 'GIF frame count differs from the capture' }
Write-Output "$($check.Frames.Count) frames in $Destination"
