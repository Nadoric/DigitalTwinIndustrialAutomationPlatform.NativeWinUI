#requires -Version 5.1
[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release',
    [string]$ExecutablePath = ''
)
$ErrorActionPreference = 'Stop'
$executable = $ExecutablePath
if ([string]::IsNullOrEmpty($executable))
{
    $executable = Join-Path $PSScriptRoot "artifacts\bin\$Configuration\DigitalTwinIndustrialAutomationPlatform.NativeWinUI.exe"
}
$output = Join-Path $PSScriptRoot 'artifacts\verification-cpp'
$reportPath = Join-Path $output 'winui-smoke-report-cpp.json'
if (Test-Path -LiteralPath $reportPath)
{
    Remove-Item -LiteralPath $reportPath -Force
}
$process = Start-Process -FilePath $executable -ArgumentList @('--smoke', '--verification-dir', "`"$output`"") -WorkingDirectory $PSScriptRoot -WindowStyle Hidden -PassThru
if (-not $process.WaitForExit(120000))
{
    Stop-Process -Id $process.Id -Force
    throw 'Native WinUI smoke test timed out.'
}
if ($process.ExitCode -ne 0 -or -not (Test-Path -LiteralPath $reportPath))
{
    throw "Native WinUI smoke process failed. Exit code: $($process.ExitCode)"
}
$report = Get-Content -LiteralPath $reportPath -Raw -Encoding UTF8 | ConvertFrom-Json
if (-not $report.passed)
{
    throw "Native WinUI smoke test failed: $($report.error)"
}
Write-Host "C++ WinUI smoke passed: $($report.checks.Count) checks."
Write-Host "Screenshots and report: $output"
