#requires -Version 5.1
[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Debug',
    [string]$OpenCvRoot = 'D:\opencv\5.0.0\opencv',
    [switch]$Verify
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.UTF8Encoding]::new($false)
& (Join-Path $PSScriptRoot 'RestoreDependencies.ps1')
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$installation = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $installation)
{
    throw 'Install Visual Studio Desktop development with C++ and Windows SDK.'
}
$suffix = if ($Configuration -eq 'Debug') { 'd' } else { '' }
foreach ($relative in @('build\include\opencv2\core\version.hpp', "build\x64\vc16\lib\opencv_world500$suffix.lib", "build\x64\vc16\bin\opencv_world500$suffix.dll"))
{
    if (-not (Test-Path -LiteralPath (Join-Path $OpenCvRoot $relative)))
    {
        throw "Missing OpenCV dependency: $relative"
    }
}
$msbuild = Join-Path $installation 'MSBuild\Current\Bin\MSBuild.exe'
& $msbuild (Join-Path $PSScriptRoot 'DigitalTwinIndustrialAutomationPlatform.NativeWinUI.sln') /nologo /m /v:minimal /clp:Summary "/p:Configuration=$Configuration" /p:Platform=x64 "/p:OpenCvRoot=$OpenCvRoot"
if ($LASTEXITCODE -ne 0)
{
    throw 'C++ solution build failed.'
}
if ($Verify)
{
    & (Join-Path $PSScriptRoot "artifacts\bin\$Configuration\DigitalTwin.Verify.exe")
    if ($LASTEXITCODE -ne 0)
    {
        throw 'C++ integration verification failed.'
    }
}
