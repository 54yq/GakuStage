#Requires -Version 5.1
[CmdletBinding()]
param(
    [string]$OutputRoot = '',
    [string]$ActorsInclude = '',
    [string]$PortableVisualStudio = 'G:\Game\Gakumas MMD\portable-msvc',
    [string]$VersionFile = (Join-Path $PSScriptRoot 'frontend/version.txt')
)
$ErrorActionPreference = 'Stop'
$repo = $PSScriptRoot
if ([string]::IsNullOrWhiteSpace($OutputRoot)) {
    $OutputRoot = Join-Path $repo 'build'
}
if (-not [IO.Path]::IsPathRooted($OutputRoot)) {
    $OutputRoot = Join-Path $repo $OutputRoot
}
$OutputRoot = [IO.Path]::GetFullPath($OutputRoot)

$msvc = Get-ChildItem -LiteralPath (Join-Path $PortableVisualStudio 'VC\Tools\MSVC') -Directory |
    Sort-Object { [version]$_.Name } -Descending | Select-Object -First 1
if (-not $msvc) { throw "MSVC toolset not found under $PortableVisualStudio" }

$sdk = (Get-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\Microsoft\Windows Kits\Installed Roots' -ErrorAction SilentlyContinue).KitsRoot10
if ([string]::IsNullOrWhiteSpace($sdk)) {
    $sdk = @(Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10'; Join-Path $env:ProgramFiles 'Windows Kits\10') |
        Where-Object { Test-Path -LiteralPath (Join-Path $_ 'Include') } | Select-Object -First 1
}
$sdkVersion = Get-ChildItem -LiteralPath (Join-Path $sdk 'Include') -Directory |
    Where-Object { $_.Name -match '^\d+\.\d+\.\d+\.\d+$' } |
    Sort-Object { [version]$_.Name } -Descending | Select-Object -First 1

$env:INCLUDE = @((Join-Path $msvc.FullName 'include'), (Join-Path $sdk "Include\$($sdkVersion.Name)\ucrt"),
    (Join-Path $sdk "Include\$($sdkVersion.Name)\um"), (Join-Path $sdk "Include\$($sdkVersion.Name)\shared"), (Join-Path $sdk "Include\$($sdkVersion.Name)\winrt"), (Join-Path $sdk "Include\$($sdkVersion.Name)\cppwinrt")) -join ';'
$env:LIB = @((Join-Path $msvc.FullName 'lib\x64'), (Join-Path $sdk "Lib\$($sdkVersion.Name)\ucrt\x64"),
    (Join-Path $sdk "Lib\$($sdkVersion.Name)\um\x64")) -join ';'
$env:PATH = (Join-Path $msvc.FullName 'bin\Hostx64\x64') + ';' + (Join-Path $sdk "bin\$($sdkVersion.Name)\x64") + ';' + $env:PATH

$nativeOut = Join-Path $OutputRoot 'native'
$objOut = Join-Path $OutputRoot 'obj'
New-Item -ItemType Directory -Force -Path $nativeOut,$objOut | Out-Null

$stageVersion = (Get-Content -LiteralPath $VersionFile -Raw).Trim()
if ($stageVersion -notmatch '^[0-9]+\.[0-9]+\.[0-9]+$') { throw "Invalid stage version: $stageVersion" }
$versionHeader = Join-Path $objOut 'StageVersion.generated.h'
[IO.File]::WriteAllText($versionHeader, ('#define GAKUSTAGE_VERSION "' + $stageVersion + '"'))
$panelOut = Join-Path $OutputRoot 'GakuStage.UI'
New-Item -ItemType Directory -Force -Path $panelOut | Out-Null
[IO.File]::WriteAllText((Join-Path $panelOut 'version.txt'), $stageVersion)

$compiler = Join-Path $msvc.FullName 'bin\Hostx64\x64\cl.exe'
$args = @(
    '/nologo', '/bigobj', '/LD', '/std:c++20', '/utf-8', '/O2', '/EHsc', '/MT', '/W3',
    '/DWIN32', '/DNOMINMAX', '/DNDEBUG', '/D_WINDOWS', '/D_USRDLL',
    "/d1trimfile:$repo\", "/I$objOut", "/I$(Join-Path $repo 'include')",
    "/Fo$objOut\\",
    (Join-Path $repo 'src\GakuStagePlugin.cpp'),
    'shell32.lib', 'user32.lib', 'xaudio2.lib', 'ole32.lib', 'bcrypt.lib',
    '/link',
    "/OUT:$(Join-Path $nativeOut 'GakuStage.dll')",
    "/IMPLIB:$(Join-Path $objOut 'GakuStage.lib')",
    '/SUBSYSTEM:WINDOWS', '/OPT:REF', '/OPT:ICF'
)
& $compiler @args
if ($LASTEXITCODE -ne 0) { throw "GakuStage.dll build failed with exit code $LASTEXITCODE" }
$image = [IO.File]::ReadAllBytes((Join-Path $nativeOut 'GakuStage.dll'))
if ([Text.Encoding]::ASCII.GetString($image).Replace([string][char]0,'') -match 'GakuBurstBridge') {
    throw 'Unexpected GakuBurstBridge dependency in GakuStage.dll'
}
Write-Host "Built $(Join-Path $nativeOut 'GakuStage.dll')" -ForegroundColor Green

$assetOut = Join-Path $OutputRoot 'GakuStage.Assets'
New-Item -ItemType Directory -Force -Path $assetOut | Out-Null
Copy-Item -LiteralPath (Join-Path $repo 'data/fonts/gkamsZHFontMIX.otf') -Destination $assetOut -Force
