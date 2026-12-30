$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName PresentationCore
$root = Split-Path $PSScriptRoot
$out = Join-Path $root 'assets'
[void][IO.Directory]::CreateDirectory($out)
$source = [Windows.Media.Imaging.BitmapFrame]::Create([Uri](Join-Path $root 'mimizc.png'))
if ($source.PixelWidth -ne $source.PixelHeight) { throw 'Expected a square PNG' }

# Windows Vista and later support PNG frames in ICO files.
$sizes = 16,20,24,28,32,40,48,64,96,128,256
$stream = [IO.MemoryStream]::new()
$writer = [IO.BinaryWriter]::new($stream)
$writer.Write([uint16]0)
$writer.Write([uint16]1)
$writer.Write([uint16]$sizes.Count)
$offset = 6 + 16 * $sizes.Count
foreach ($size in $sizes) {
    $scale = $size / $source.PixelWidth
    $transform = [Windows.Media.ScaleTransform]::new($scale, $scale)
    $bitmap = [Windows.Media.Imaging.TransformedBitmap]::new($source, $transform)
    $encoder = [Windows.Media.Imaging.PngBitmapEncoder]::new()
    $encoder.Frames.Add([Windows.Media.Imaging.BitmapFrame]::Create($bitmap))
    $png = [IO.MemoryStream]::new()
    $encoder.Save($png)
    if ($size -in 32,128) {
        [IO.File]::WriteAllBytes((Join-Path $out "mimizc-$size.png"), $png.ToArray())
    }
    $writer.Write([byte]($size % 256))
    $writer.Write([byte]($size % 256))
    $writer.Write([uint16]0)
    $writer.Write([uint16]1)
    $writer.Write([uint16]32)
    $writer.Write([uint32]$png.Length)
    $writer.Write([uint32]$offset)
    $next = $stream.Position
    $stream.Position = $offset
    $writer.Write($png.ToArray())
    $offset = $stream.Position
    $stream.Position = $next
    $png.Dispose()
}
[IO.File]::WriteAllBytes((Join-Path $out 'mimizc.ico'), $stream.ToArray())
$writer.Dispose()
