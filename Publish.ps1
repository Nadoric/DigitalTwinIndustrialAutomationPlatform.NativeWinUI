#requires -Version 5.1
[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release',
    [string]$OpenCvRoot = 'D:\opencv\5.0.0\opencv'
)
$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot 'Build.ps1') -Configuration $Configuration -OpenCvRoot $OpenCvRoot -Verify
$source = Join-Path $PSScriptRoot "artifacts\bin\$Configuration"
$destination = Join-Path $PSScriptRoot "artifacts\publish\Cpp_${Configuration}_$(Get-Date -Format 'yyyyMMdd_HHmmss')"
New-Item -ItemType Directory -Path $destination -Force | Out-Null
foreach ($item in Get-ChildItem -LiteralPath $source -Force)
{
    if ($item.Name -match '^DigitalTwin\.Verify\.' -or $item.Extension -in @('.lib', '.exp', '.ilk'))
    {
        continue
    }
    Copy-Item -LiteralPath $item.FullName -Destination $destination -Recurse -Force
}
$licenses = Join-Path $destination 'licenses'
New-Item -ItemType Directory -Path $licenses -Force | Out-Null
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'ThirdParty\json.LICENSE.MIT') -Destination (Join-Path $licenses 'nlohmann-json-MIT.txt')
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'Native\third_party\ultralytics\LICENSE') -Destination (Join-Path $licenses 'Ultralytics-AGPL-3.0.txt')
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'Native\third_party\ultralytics\SOURCE.json') -Destination (Join-Path $licenses 'Ultralytics-SOURCE.json')
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'packages\Microsoft.WindowsAppSDK.1.7.250909003\license.txt') -Destination (Join-Path $licenses 'WindowsAppSDK.txt')
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'packages\Microsoft.Windows.CppWinRT.2.0.250303.1\LICENSE') -Destination (Join-Path $licenses 'CppWinRT.txt')
foreach ($name in @('LICENSE.txt', 'LICENSE_FFMPEG.txt'))
{
    Copy-Item -LiteralPath (Join-Path $OpenCvRoot $name) -Destination (Join-Path $licenses "OpenCV-$name")
}
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'README.md') -Destination $destination
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'ROBOT_PROTOCOL.md') -Destination $destination
foreach ($name in @('docs', 'samples'))
{
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot $name) -Destination $destination -Recurse -Force
}
& (Join-Path $PSScriptRoot 'VerifyUi.ps1') -Configuration $Configuration -ExecutablePath (Join-Path $destination 'DigitalTwinIndustrialAutomationPlatform.NativeWinUI.exe')
Write-Host "Published C++ WinUI app: $destination"
