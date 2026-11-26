#requires -Version 5.1
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Debug',
    [string]$OpenCvRoot = 'D:\opencv\5.0.0\opencv'
)
$ErrorActionPreference = 'Stop'
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$installation = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
& (Join-Path $installation 'MSBuild\Current\Bin\MSBuild.exe') (Join-Path $PSScriptRoot 'Native\DigitalTwin.Vision.Native.vcxproj') /nologo /m /v:minimal "/p:Configuration=$Configuration" /p:Platform=x64 "/p:OpenCvRoot=$OpenCvRoot"
if ($LASTEXITCODE -ne 0)
{
    throw 'Native C++ build failed.'
}
