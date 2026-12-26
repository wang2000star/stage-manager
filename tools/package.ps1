$ErrorActionPreference='Stop'
Set-Location "$PSScriptRoot/.."
$version=(Get-Item build/PanePlume.exe).VersionInfo.FileVersionRaw.ToString(3)
$name="PanePlume-$version"
$zip="发布/$name-win-x64.zip"
$dir=New-Item -Force -Type Directory "发布/$name"
if(Test-Path $zip){throw 'Archive already exists. Preserve existing releases.'}
$files=@("build/PanePlume.exe","README.md","README.zh-CN.md","LICENSE","PRIVACY.md","PRIVACY.en.md","验证记录.md","docs/Validation.md","docs/settings.png","docs/settings.en.png","docs/icon.png","docs/Store.md")
foreach($p in $files){
    $dest=Join-Path $dir ($p -replace '^build/','')
    New-Item -Type Directory -Force (Split-Path $dest) |Out-Null
    Copy-Item -LiteralPath $p -Destination $dest -Force
}
$stage=New-Item -Type Directory -Path "build/portable-$([guid]::NewGuid())/$name"
foreach($p in $files){
    $dest=Join-Path $stage ($p -replace '^build/','')
    New-Item -Type Directory -Force (Split-Path $dest) |Out-Null
    Copy-Item -LiteralPath $p -Destination $dest
}
Compress-Archive -LiteralPath $stage.FullName -DestinationPath $zip
$a=[IO.Compression.ZipFile]::OpenRead((Resolve-Path $zip))
try {
    if ($a.Entries.Count -ne $files.Count) {throw 'File count mismatch'}
    foreach($p in $files) {
        $item=$a.GetEntry("$name/"+($p -replace '^build/',''))
        $stream=$item.Open()
        try{$hash=(Get-FileHash -InputStream $stream).Hash}finally{$stream.Dispose()}
        if($hash -ne (Get-FileHash $p).Hash){throw "Mismatch: $p"}
    }
} finally {$a.Dispose()}
$sum=(Get-FileHash $zip).Hash.ToLowerInvariant()
"$sum  $(Split-Path $zip -Leaf)`n" | Set-Content "$zip.sha256" -Encoding ascii -NoNewline
Get-Item $zip |Select-Object Name,Length
Get-Content "$zip.sha256"
