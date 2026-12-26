param([string]$Identity='build/store-identity.json')
$ErrorActionPreference='Stop'
Set-Location "$PSScriptRoot/.."
$id=Get-Content -Raw -LiteralPath $Identity | ConvertFrom-Json
$make=Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\*\x64\makeappx.exe" | Sort-Object {[version]$_.Directory.Parent.Name} -Descending | Select-Object -First 1
if(!$make){throw "Install the Windows SDK"}
& ./build.ps1 -Store
$v=(Get-Item build/PanePlume-Store.exe).VersionInfo.FileVersionRaw.ToString(4)
$stage=(New-Item -ItemType Directory -Path "build/store-$([Guid]::NewGuid())").FullName
$root="$stage\package"
New-Item -ItemType Directory -Force "$root/Assets",发布/Store |Out-Null
$msix=Join-Path $PWD "发布\Store\PanePlume-$v-x64.msix"
Copy-Item build/PanePlume-Store.exe "$root/PanePlume.exe"
Copy-Item LICENSE "$root/LICENSE.txt"
Copy-Item PRIVACY.md "$root/Privacy.txt"
Add-Type -AssemblyName System.Drawing
$image=[Drawing.Image]::FromFile("$PWD/assets/PanePlume.png")
try {
 foreach($size in 44,50,150) {
    $bitmap=[Drawing.Bitmap]::new($size,$size)
    $g=[Drawing.Graphics]::FromImage($bitmap)
    try {
        $g.InterpolationMode=[Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
        $g.DrawImage($image,0,0,$size,$size)
        $bitmap.Save("$root/Assets/Logo$size.png",[Drawing.Imaging.ImageFormat]::Png)
    } finally {$g.Dispose();$bitmap.Dispose()}
 }
} finally {$image.Dispose()}
[xml]$manifest=@"
<Package xmlns="http://schemas.microsoft.com/appx/manifest/foundation/windows10"
 xmlns:uap="http://schemas.microsoft.com/appx/manifest/uap/windows10"
 xmlns:desktop="http://schemas.microsoft.com/appx/manifest/desktop/windows10"
 xmlns:rescap="http://schemas.microsoft.com/appx/manifest/foundation/windows10/restrictedcapabilities"
 IgnorableNamespaces="uap desktop rescap">
 <Identity Name="placeholder" Publisher="placeholder" Version="$v" ProcessorArchitecture="x64"/>
 <Properties><DisplayName>窗翎 PanePlume</DisplayName><PublisherDisplayName>placeholder</PublisherDisplayName><Logo>Assets\Logo50.png</Logo></Properties>
 <Dependencies><TargetDeviceFamily Name="Windows.Desktop" MinVersion="10.0.22000.0" MaxVersionTested="10.0.26100.0"/></Dependencies>
 <Resources><Resource Language="zh-CN"/></Resources>
 <Applications>
  <Application Id="PanePlume" Executable="PanePlume.exe" EntryPoint="Windows.FullTrustApplication">
   <uap:VisualElements DisplayName="窗翎 PanePlume" Description="在屏幕边缘预览、分组和切换窗口" BackgroundColor="transparent" Square150x150Logo="Assets\Logo150.png" Square44x44Logo="Assets\Logo44.png"/>
   <Extensions>
    <desktop:Extension Category="windows.startupTask" Executable="PanePlume.exe" EntryPoint="Windows.FullTrustApplication">
     <desktop:StartupTask TaskId="PanePlumeStartup" Enabled="false" DisplayName="窗翎 PanePlume"/>
    </desktop:Extension>
   </Extensions>
  </Application>
 </Applications>
 <Capabilities><rescap:Capability Name="runFullTrust"/></Capabilities>
</Package>
"@
$manifest.Package.Identity.Name = $id.Name
$manifest.Package.Identity.Publisher = $id.Publisher
$manifest.Package.Properties.PublisherDisplayName = $id.PublisherDisplayName
$manifest.Save("$root/AppxManifest.xml")
& $make.FullName pack /d $root /p $msix /o
if($LASTEXITCODE){throw 'Pack failed'}
& $make.FullName unpack /p $msix /d "$stage\check" /o
if($LASTEXITCODE){throw 'Unpack failed'}
[xml]$a=Get-Content "$stage\check/AppxManifest.xml" -Raw
if($a.Package.Identity.Version -ne $v -or $a.Package.Identity.Name -ne $id.Name -or $a.Package.Identity.Publisher -ne $id.Publisher -or
    ($a.Package.Capabilities.Capability.Name -join ',') -ne 'runFullTrust' -or
    (Get-FileHash "$stage\check/PanePlume.exe").Hash -ne (Get-FileHash build/PanePlume-Store.exe).Hash) {throw 'Store package mismatch'}
Get-FileHash $msix
