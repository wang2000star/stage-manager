$ErrorActionPreference='Stop'
Set-Location "$PSScriptRoot/.."
Add-Type -AssemblyName System.Drawing
$outDir=New-Item -ItemType Directory -Force -Path '发布/Store'
$version=(Get-Item -LiteralPath 'build/PanePlume-Store.exe').VersionInfo.FileVersionRaw.ToString(4)

function Write-StoreLabel([string]$text,[int]$x,[int]$y,[int]$width,[int]$pixels,[string]$color,[bool]$bold=$false) {
    $font=[Drawing.Font]::new($typeface,[float]$pixels,([Drawing.FontStyle]$(if($bold){'Bold'}else{'Regular'})),[Drawing.GraphicsUnit]::Pixel)
    $ink=[Drawing.SolidBrush]::new([Drawing.ColorTranslator]::FromHtml($color))
    try {
        if ($g.MeasureString($text,$font).Width -gt $width) {throw "Text does not fit $text"}
        $g.DrawString($text,$font,$ink,[float]$x,[float]$y)
    } finally { $ink.Dispose(); $font.Dispose() }
}

foreach($locale in @('en-US','zh-CN')){
    $cn=$locale -eq 'zh-CN'
    $typeface=if($cn){'Microsoft YaHei UI'}else{'Segoe UI'}
    $shot=if($cn){'store-settings.png'}else{'store-settings.en.png'}
    $screen=[Drawing.Bitmap]::FromFile("$PWD/build/$shot")
    $icon=[Drawing.Bitmap]::FromFile("$PWD/assets/PanePlume.png")
    $canvas=[Drawing.Bitmap]::new(2304,1296)
    $g=[Drawing.Graphics]::FromImage($canvas)
    $g.SmoothingMode=[Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.InterpolationMode=[Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $g.TextRenderingHint=[Drawing.Text.TextRenderingHint]::AntiAliasGridFit
    $background=[Drawing.Drawing2D.LinearGradientBrush]::new([Drawing.Rectangle]::new(0,0,2304,1296),[Drawing.Color]::FromArgb(20,24,58),[Drawing.Color]::FromArgb(86,69,172),31.0)
    $border=[Drawing.Pen]::new([Drawing.Color]::FromArgb(70,213,219,255),2)
    $path=[Drawing.Drawing2D.GraphicsPath]::new()
    try {
        if($screen.Width -ne 726 -or $screen.Height -ne 1046){throw 'Unexpected settings view size'}
        $g.FillRectangle($background,0,0,2304,1296)
        $g.DrawImage($icon,[Drawing.Rectangle]::new(153,153,134,134))
        $g.DrawLine($border,166,805,1130,805)
        if($cn){
            Write-StoreLabel '窗翎' 312 172 760 66 '#FFFFFF' $true
            Write-StoreLabel '轻点侧栏预览，' 144 418 1140 112 '#FFFFFF' $true
            Write-StoreLabel '整组窗口一起回来。' 144 566 1160 112 '#A0F4E8' $true
            Write-StoreLabel '向内拖动预览，或按住 Shift 单击加入当前组。' 153 867 1190 46 '#E5E7FF'
            Write-StoreLabel '按 Ctrl + Alt + 空格，切回上一组。' 153 955 1190 46 '#E5E7FF'
        } else {
            Write-StoreLabel 'PanePlume' 312 168 800 70 '#FFFFFF' $true
            Write-StoreLabel 'Click a preview.' 145 399 1150 109 '#FFFFFF' $true
            Write-StoreLabel 'Bring back a group.' 145 544 1190 109 '#A0F4E8' $true
            Write-StoreLabel 'Drag inward or Shift-click to group windows.' 153 863 1190 46 '#E5E7FF'
            Write-StoreLabel 'Press Ctrl + Alt + Space to switch back.' 153 948 1190 46 '#E5E7FF'
        }
        $path.AddArc(1407,125,36,36,180,90)
        $path.AddArc(2097,125,36,36,270,90)
        $path.AddArc(2097,1135,36,36,0,90)
        $path.AddArc(1407,1135,36,36,90,90)
        $path.CloseFigure()
        $g.SetClip($path)
        $g.DrawImageUnscaled($screen,1407,125)
        $g.ResetClip()
        $file=Join-Path $outDir.FullName "PanePlume-$version-$locale.png"
        $canvas.Save($file,[Drawing.Imaging.ImageFormat]::Png)
        Get-Item -LiteralPath $file | Select-Object Name,Length
    } finally {
        $path.Dispose();$border.Dispose();$background.Dispose();$g.Dispose();$canvas.Dispose()
        $icon.Dispose();$screen.Dispose()
    }
}
