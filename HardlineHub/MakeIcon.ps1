# Draw the Hub mark directly at each Windows shell size using WPF.
$ErrorActionPreference='Stop'
Add-Type -AssemblyName PresentationCore,WindowsBase,PresentationFramework
$frames=@()
foreach ($side in 16,20,24,32,40,48,64,96,128,256) {
    $visual=[Windows.Media.DrawingVisual]::new()
    $dc=$visual.RenderOpen()
    $dc.PushTransform([Windows.Media.ScaleTransform]::new($side/64.0,$side/64.0))
    $bg=[Windows.Media.LinearGradientBrush]::new([Windows.Media.Color]::FromRgb(47,57,70),[Windows.Media.Color]::FromRgb(13,16,22),80)
    $dc.DrawRoundedRectangle($bg,[Windows.Media.Pen]::new([Windows.Media.SolidColorBrush]::new([Windows.Media.Color]::FromRgb(69,80,92)),1),[Windows.Rect]::new(1,1,62,62),13,13)
    $ink=[Windows.Media.LinearGradientBrush]::new([Windows.Media.Color]::FromRgb(255,183,98),[Windows.Media.Color]::FromRgb(255,121,42),90)
    $mark=[Windows.Media.Geometry]::Parse('M8,48 L19,16 H28 L17,48 Z M22,48 L33,16 H42 L31,48 Z M36,48 L47,16 H56 L45,48 Z')
    $dc.DrawGeometry($ink,$null,$mark)
    $dc.Pop();$dc.Close()
    $raster=[Windows.Media.Imaging.RenderTargetBitmap]::new($side,$side,96,96,[Windows.Media.PixelFormats]::Pbgra32)
    $raster.Render($visual)
    $png=[Windows.Media.Imaging.PngBitmapEncoder]::new()
    $png.Frames.Add([Windows.Media.Imaging.BitmapFrame]::Create($raster))
    $mem=[IO.MemoryStream]::new()
    $png.Save($mem)
    $frames+=@{side=($side%256);bytes=$mem.ToArray()}
    $mem.Dispose()
}
$writer=[IO.BinaryWriter]::new([IO.File]::Create("$PSScriptRoot\HardlineHub.ico"))
try {
    $writer.Write([uint16]0); $writer.Write([uint16]1); $writer.Write([uint16]$frames.Count)
    $offset=6+16*$frames.Count
    foreach ($frame in $frames) {
        $writer.Write([byte]$frame.side); $writer.Write([byte]$frame.side)
        $writer.Write([uint16]0); $writer.Write([uint16]1); $writer.Write([uint16]32)
        $writer.Write([uint32]$frame.bytes.Length);$writer.Write([uint32]$offset)
        $offset+=$frame.bytes.Length
    }
    foreach ($frame in $frames) { $writer.Write([byte[]]$frame.bytes) }
} finally { $writer.Dispose() }
