param([switch]$Test,[switch]$Store,[switch]$CheckLanguages,[switch]$BuildLifetimeTest,[switch]$CheckMotion)
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
$vswhere = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$clang = Join-Path $vs 'VC\Tools\Llvm\x64\bin\clang-cl.exe'
if (!(Test-Path $clang)) { $clang = (Get-Command clang-cl.exe).Source }
& "$vs\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Null
New-Item -Type Directory -Force build | Out-Null
& "$PSScriptRoot\tools\icon.ps1"
& rc.exe /nologo /fo build\app.res src\app.rc
if ($LASTEXITCODE) { throw 'Resource build failed' }
$flags = @('/nologo','/std:c++20','/utf-8','/EHsc','/W4','/WX','/O2','/MT','/DNDEBUG','/DUNICODE','/D_UNICODE','/DNOMINMAX','/D_WIN32_WINNT=0x0A00','/DWINVER=0x0A00','/Fobuild\')
$libs = @('user32.lib','gdi32.lib','gdiplus.lib','dwmapi.lib','shell32.lib','advapi32.lib','ole32.lib','comctl32.lib','imm32.lib','dcomp.lib')
$exe='build\PanePlume.exe'
if ($CheckLanguages -or $Test) {
    $fixedChinese=Select-String -Path src\main.cpp,src\paint.cpp -Pattern '[\u4e00-\u9fff]' |
        Where-Object { $_.Line -notmatch 'pick\(|L"简体中文"' }
    if ($fixedChinese) { throw "Unlocalized UI string at $($fixedChinese[0].Filename) line $($fixedChinese[0].LineNumber)" }
}
if ($Store) {
    if ($Test) {throw 'Run desktop tests in the portable build first'}
    $flags+='/DPANEPLUME_STORE'
    $exe='build\PanePlume-Store.exe'
}
& $clang @flags src\main.cpp src\paint.cpp src\motion.cpp build\app.res @libs "/Fe$exe" /link /SUBSYSTEM:WINDOWS /OPT:REF /OPT:ICF /MANIFEST:EMBED /MANIFESTINPUT:src\app.manifest
if ($LASTEXITCODE) { throw 'PanePlume build failed' }
if ($CheckMotion) {
    & $clang @flags tests\clock.cpp src\motion.cpp user32.lib dwmapi.lib dcomp.lib '/Febuild\motion-check.exe' /link /SUBSYSTEM:CONSOLE
    if ($LASTEXITCODE) { throw 'Motion test build failed' }
    & .\build\motion-check.exe
    if ($LASTEXITCODE) { throw "Motion checks failed ($LASTEXITCODE)" }
}
if ($BuildLifetimeTest) {
    & $clang @flags tests\lifetime.cpp user32.lib psapi.lib /Febuild\lifetime.exe /link /SUBSYSTEM:CONSOLE
    if ($LASTEXITCODE) { throw 'Lifetime test build failed' }
}
if ($CheckLanguages -or $Test) {
    & $clang @flags '/DPANEPLUME_LAYOUT_TEST' tests\locales.cpp src\paint.cpp build\app.res @libs /Febuild\locales.exe /link /SUBSYSTEM:CONSOLE
    if ($LASTEXITCODE) { throw 'Language test build failed' }
    & .\build\locales.exe
    if ($LASTEXITCODE) { throw "Language checks failed ($LASTEXITCODE)" }
}
if ($Test) {
    & $clang @flags tests\desktop.cpp @libs /Febuild\desktop.exe /link /SUBSYSTEM:CONSOLE
    if ($LASTEXITCODE) { throw 'Test build failed' }
    & .\build\desktop.exe
    if ($LASTEXITCODE) { throw "Desktop tests failed ($LASTEXITCODE)" }
}
Get-Item $exe | Select-Object FullName, Length
