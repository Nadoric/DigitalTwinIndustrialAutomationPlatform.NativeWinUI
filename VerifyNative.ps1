#requires -Version 5.1
[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release'
)
$ErrorActionPreference = 'Stop'
$managedSources = @(
    foreach ($directory in @('WinUI', 'Core', 'Native', 'tests'))
    {
        Get-ChildItem -LiteralPath (Join-Path $PSScriptRoot $directory) -File -Recurse |
            Where-Object { $_.Extension -in @('.cs', '.csproj') }
    }
)
if ($managedSources.Count -ne 0)
{
    throw "Managed source files remain in the application: $($managedSources.FullName -join ', ')"
}
$directory = Join-Path $PSScriptRoot "artifacts\bin\$Configuration"
$results = @(
    foreach ($name in @('DigitalTwinIndustrialAutomationPlatform.NativeWinUI.exe', 'DigitalTwin.Verify.exe'))
    {
        $path = Join-Path $directory $name
        $reader = [System.IO.BinaryReader]::new([System.IO.File]::OpenRead($path))
        try
        {
            $reader.BaseStream.Position = 0x3C
            $peOffset = $reader.ReadUInt32()
            $reader.BaseStream.Position = $peOffset
            if ($reader.ReadUInt32() -ne 0x4550)
            {
                throw "Invalid PE image: $name"
            }
            $machine = $reader.ReadUInt16()
            $reader.BaseStream.Position = $peOffset + 24
            if ($machine -ne 0x8664 -or $reader.ReadUInt16() -ne 0x20B)
            {
                throw "Expected native x64 PE32+ image: $name"
            }
            $reader.BaseStream.Position = $peOffset + 24 + 112 + 14 * 8
            $clrAddress = $reader.ReadUInt32()
            $clrSize = $reader.ReadUInt32()
            if ($clrAddress -ne 0 -or $clrSize -ne 0)
            {
                throw "Unexpected CLR header: $name"
            }
            [PSCustomObject]@{ File = $name; Architecture = 'x64'; ClrHeader = $false }
        }
        finally
        {
            $reader.Dispose()
        }
    }
)
$reportDirectory = Join-Path $PSScriptRoot 'artifacts\verification-cpp'
New-Item -ItemType Directory -Path $reportDirectory -Force | Out-Null
@{ passed = $true; configuration = $Configuration; managedSourceCount = $managedSources.Count; binaries = $results } |
    ConvertTo-Json -Depth 5 |
    Set-Content -LiteralPath (Join-Path $reportDirectory 'native-audit-report.json') -Encoding UTF8
$results | Format-Table -AutoSize
Write-Host 'Native audit passed: no application C# sources and no CLR headers.'
