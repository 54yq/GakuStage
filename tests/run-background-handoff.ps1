#Requires -Version 5.1
# SPDX-License-Identifier: MIT
[CmdletBinding()]
param(
    [string]$ActorsInclude = '',
    [string]$VisualStudioPath = '',
    [string]$PortableVisualStudio = 'G:\Game\Gakumas MMD\portable-msvc',
    [string]$WindowsSdkRoot = '',
    [string]$OutputRoot = ''
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
if (!$OutputRoot) { $OutputRoot = Join-Path $repo 'build/tests' }
$OutputRoot = [IO.Path]::GetFullPath($OutputRoot)
if (!$VisualStudioPath) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    if (Test-Path -LiteralPath $vswhere) {
        $VisualStudioPath = & $vswhere -latest -prerelease -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    }
    if (!$VisualStudioPath -and (Test-Path -LiteralPath (Join-Path $PortableVisualStudio 'VC\Tools\MSVC'))) {
        $VisualStudioPath = $PortableVisualStudio
    }
}
if (!$WindowsSdkRoot) {
    $WindowsSdkRoot = (Get-ItemProperty 'HKLM:/SOFTWARE/Microsoft/Windows Kits/Installed Roots' -ErrorAction SilentlyContinue).KitsRoot10
    if ([string]::IsNullOrWhiteSpace($WindowsSdkRoot)) {
        $WindowsSdkRoot = @(Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10'; Join-Path $env:ProgramFiles 'Windows Kits\10') |
            Where-Object { Test-Path -LiteralPath (Join-Path $_ 'Include') } | Select-Object -First 1
    }
}
$msvc = Get-ChildItem -Directory -LiteralPath (Join-Path $VisualStudioPath 'VC/Tools/MSVC') |
    Sort-Object { [version]$_.Name } -Descending | Select-Object -First 1 -ExpandProperty FullName
$sdk = Get-ChildItem -Directory -LiteralPath (Join-Path $WindowsSdkRoot 'Include') |
    Where-Object Name -Match '^\d+\.\d+\.\d+\.\d+$' |
    Sort-Object { [version]$_.Name } -Descending | Select-Object -First 1 -ExpandProperty Name
if (!$msvc -or !$sdk) { throw 'MSVC or Windows SDK not found.' }

$env:INCLUDE = @("$msvc/include", "$WindowsSdkRoot/Include/$sdk/ucrt", "$WindowsSdkRoot/Include/$sdk/um",
    "$WindowsSdkRoot/Include/$sdk/shared", "$WindowsSdkRoot/Include/$sdk/winrt") -join ';'
$env:LIB = @("$msvc/lib/x64", "$WindowsSdkRoot/Lib/$sdk/ucrt/x64", "$WindowsSdkRoot/Lib/$sdk/um/x64") -join ';'
$env:PATH = "$msvc/bin/Hostx64/x64;$WindowsSdkRoot/bin/$sdk/x64;$env:PATH"
$compiler = Join-Path $msvc 'bin/Hostx64/x64/cl.exe'
New-Item -ItemType Directory -Path $OutputRoot -Force | Out-Null

$stageVersion = (Get-Content -LiteralPath (Join-Path $repo 'frontend/version.txt') -Raw).Trim()
if ($stageVersion -notmatch '^[0-9]+\.[0-9]+\.[0-9]+$') { throw "Invalid stage version: $stageVersion" }
$versionHeader = Join-Path $OutputRoot 'StageVersion.generated.h'
[IO.File]::WriteAllText($versionHeader, ('#define GAKUSTAGE_VERSION "' + $stageVersion + '"'))

Push-Location -LiteralPath $OutputRoot
try {
    $compilerArgs = @('/nologo', '/utf-8', '/EHsc', '/std:c++20', '/MT', '/DNOMINMAX',
        "/I$OutputRoot", "/I$repo/src", "/I$repo/include")
    if ($ActorsInclude) {
        $ActorsInclude = (Resolve-Path -LiteralPath $ActorsInclude).ProviderPath
        $compilerArgs += "/I$ActorsInclude"
    }
    $compilerArgs += @(
        '/Fe:stage_background_handoff.exe', '/Fo:stage_background_handoff.obj',
        (Join-Path $PSScriptRoot 'stage_background_handoff.cpp'),
        'shell32.lib', 'xaudio2.lib', 'ole32.lib', 'bcrypt.lib', 'user32.lib')
    & $compiler @compilerArgs
    if ($LASTEXITCODE -ne 0) { throw "Background handoff test compilation failed: $LASTEXITCODE." }
    & './stage_background_handoff.exe'
    if ($LASTEXITCODE -ne 0) { throw "Background handoff test failed: $LASTEXITCODE." }
} finally { Pop-Location }
