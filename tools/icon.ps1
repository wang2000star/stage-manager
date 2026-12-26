param([switch]$Refresh)
$ErrorActionPreference='Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$icon = Join-Path $root 'assets\PanePlume.ico'
if ($Refresh -or !(Test-Path $icon)) {
    $sizes = @(16,20,24,32,40,48,64,96,128,256)
    $export = Join-Path $root 'build\icons'
    New-Item -Force -ItemType Directory $export | Out-Null
    Push-Location $export
    try {
        $actions = foreach($n in $sizes + @(512,1024)) { "export-width:$n;export-height:$n;export-filename:PanePlume-$n.png;export-do" }
        & inkscape.com "$root\assets\PanePlume.svg" "--actions=$($actions -join ';')"
        if ($LASTEXITCODE) {throw 'SVG export failed'}
        $out = [IO.BinaryWriter]::new([IO.File]::Create("$export\PanePlume.ico"))
        try {
            $out.Write([int16]0)
            $out.Write([int16]1)
            $out.Write([int16]$sizes.Count)
            $offset = 6 + 16*$sizes.Count
            foreach($n in $sizes) {
                $length=(Get-Item "$export\PanePlume-$n.png").Length
                $out.Write([byte]($n%256))
                $out.Write([byte]($n%256))
                $out.Write([int16]0)
                $out.Write([int16]1)
                $out.Write([int16]32)
                $out.Write([int]$length)
                $out.Write([int]$offset)
                $offset += $length
            }
            foreach($n in $sizes){ $out.Write([IO.File]::ReadAllBytes("$export\PanePlume-$n.png")) }
        } finally { $out.Dispose() }
        Copy-Item -Force "$export\PanePlume.ico" $icon
        Copy-Item -Force "$export\PanePlume-1024.png" "$root\assets\PanePlume.png"
    } finally { Pop-Location }
}
Copy-Item -Force -LiteralPath $icon -Destination "$root\build\app.ico"