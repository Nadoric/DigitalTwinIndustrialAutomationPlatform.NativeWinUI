#requires -Version 5.1
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$packages = Join-Path $PSScriptRoot 'packages'
New-Item -ItemType Directory -Path $packages -Force | Out-Null
foreach ($package in @(
    @{ Id = 'Microsoft.Windows.CppWinRT'; Version = '2.0.250303.1' },
    @{ Id = 'Microsoft.WindowsAppSDK'; Version = '1.7.250909003' },
    @{ Id = 'Microsoft.Web.WebView2'; Version = '1.0.2903.40' }
))
{
    $directory = Join-Path $packages "$($package.Id).$($package.Version)"
    if (Test-Path -LiteralPath (Join-Path $directory "$($package.Id).nuspec"))
    {
        continue
    }
    $id = $package.Id.ToLowerInvariant()
    $version = $package.Version
    $archive = Join-Path $packages "$id.$version.zip"
    Invoke-WebRequest -UseBasicParsing -Uri "https://api.nuget.org/v3-flatcontainer/$id/$version/$id.$version.nupkg" -OutFile $archive
    Expand-Archive -LiteralPath $archive -DestinationPath $directory -Force
    Remove-Item -LiteralPath $archive -Force
}
