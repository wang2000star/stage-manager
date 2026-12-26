param([string]$Identity='build/store-identity.json')
$ErrorActionPreference='Stop'
Set-Location "$PSScriptRoot/.."
$id=Get-Content -Raw -LiteralPath $Identity | ConvertFrom-Json
$make=Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\*\x64\makeappx.exe" | Sort-Object {[version]$_.Directory.Parent.Name} -Descending | Select-Object -First 1
if(!$make){throw "Install the Windows SDK"}
$pri=Join-Path $make.DirectoryName 'makepri.exe'
if(!(Test-Path -LiteralPath $pri)) {throw 'MakePri is missing from the Windows SDK'}
& ./build.ps1 -Store -CheckLanguages
$v=(Get-Item build/PanePlume-Store.exe).VersionInfo.FileVersionRaw.ToString(4)
$stage=(New-Item -ItemType Directory -Path "build/store-$([Guid]::NewGuid())").FullName
$root="$stage\package"
New-Item -ItemType Directory -Force "$root/Assets",发布/Store |Out-Null
$msix=Join-Path $PWD "发布\Store\PanePlume-$v-x64.msix"
Copy-Item build/PanePlume-Store.exe "$root/PanePlume.exe"
Copy-Item LICENSE "$root/LICENSE.txt"
Copy-Item PRIVACY.md "$root/Privacy.zh-CN.txt"
Copy-Item PRIVACY.en.md "$root/Privacy.txt"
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
 <Properties><DisplayName>ms-resource:AppDisplayName</DisplayName><PublisherDisplayName>placeholder</PublisherDisplayName><Logo>Assets\Logo50.png</Logo></Properties>
 <Dependencies><TargetDeviceFamily Name="Windows.Desktop" MinVersion="10.0.22000.0" MaxVersionTested="10.0.26100.0"/></Dependencies>
 <Resources><Resource Language="en-US"/><Resource Language="zh-CN"/></Resources>
 <Applications>
  <Application Id="PanePlume" Executable="PanePlume.exe" EntryPoint="Windows.FullTrustApplication">
   <uap:VisualElements DisplayName="ms-resource:AppDisplayName" Description="ms-resource:AppDescription" BackgroundColor="transparent" Square150x150Logo="Assets\Logo150.png" Square44x44Logo="Assets\Logo44.png"/>
   <Extensions>
    <desktop:Extension Category="windows.startupTask" Executable="PanePlume.exe" EntryPoint="Windows.FullTrustApplication">
     <desktop:StartupTask TaskId="PanePlumeStartup" Enabled="false" DisplayName="ms-resource:AppDisplayName"/>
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
# Keep both language resources in the main MSIX, including offline installations.
$config = "$stage\pri.xml"
& $pri createconfig /cf $config /dq en-US /o | Out-Null
if($LASTEXITCODE) {throw 'Failed to create PRI configuration'}
[xml]$settings=Get-Content -Raw -LiteralPath $config
[void]$settings.resources.RemoveChild($settings.resources.packaging)
$settings.Save($config)
& $pri new /pr "$PWD\src\Strings" /cf $config /mn "$root\AppxManifest.xml" /of "$root\resources.pri" /o | Out-Null
if($LASTEXITCODE) {throw 'Failed to compile English and Chinese package names'}
& $make.FullName pack /d $root /p $msix /o
if($LASTEXITCODE){throw 'Pack failed'}
& $make.FullName unpack /p $msix /d "$stage\check" /o
if($LASTEXITCODE){throw 'Unpack failed'}
[xml]$a=Get-Content "$stage\check/AppxManifest.xml" -Raw
if($a.Package.Identity.Version -ne $v -or $a.Package.Identity.Name -ne $id.Name -or $a.Package.Identity.Publisher -ne $id.Publisher -or
    ($a.Package.Capabilities.Capability.Name -join ',') -ne 'runFullTrust' -or
    (Get-FileHash "$stage\check/PanePlume.exe").Hash -ne (Get-FileHash build/PanePlume-Store.exe).Hash) {throw 'Store package mismatch'}
& $pri dump /if "$stage\check\resources.pri" /of "$stage\resources.xml" /dt detailed /o | Out-Null
if($LASTEXITCODE) {throw 'Could not read the packaged resources.pri'}
[xml]$index=Get-Content -LiteralPath "$stage\resources.xml" -Raw
$app=$a.Package.Applications.Application
$startup=$app.Extensions.Extension.StartupTask
$labels=@($a.Package.Properties.DisplayName,$app.VisualElements.DisplayName,$startup.DisplayName)
if(($labels -cne 'ms-resource:AppDisplayName').Count -or
   $app.VisualElements.Description -cne 'ms-resource:AppDescription' -or
   ($a.Package.Resources.Resource.Language -join ',') -cne 'en-US,zh-CN' -or
   $index.SelectSingleNode('//ResourceMap[@primary="true"]').name -cne $id.Name -or
   $startup.Enabled -cne 'false') { throw 'Store display names or languages do not match' }
$names=@{'en-US'='PanePlume';'zh-CN'='窗翎'}
foreach($language in $names.Keys) {
    [xml]$source=Get-Content -LiteralPath "src/Strings/$language/Resources.resw" -Raw
    foreach($key in 'AppDisplayName','AppDescription') {
        $values=$index.SelectNodes("//NamedResource[@name='$key']/Candidate[QualifierSet/Qualifier[@name='Language' and @value='$language']]/Value")
        $expected=$source.SelectSingleNode("//data[@name='$key']/value").InnerText
        if ($values.Count -ne 1 -or !$expected -or $values[0].InnerText -cne $expected -or
            ($key -eq 'AppDisplayName' -and $expected -cne $names[$language])) {
            throw "Invalid MSIX resource $language $key"
        }
    }
}
Write-Output 'Verified two localized names and descriptions in the unpacked MSIX.'
Get-FileHash $msix
