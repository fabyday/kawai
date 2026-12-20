#Requires -Version 5.1
# This package contains only the non-desktop suite. Run it from a writable directory.
[CmdletBinding()]
param([string]$Directory = $PSScriptRoot)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$results = Join-Path $Directory 'Results'
$null = New-Item -ItemType Directory -Path $results
$report = Join-Path $results 'Tests.xml'
$log = Join-Path $results 'CTest.log'
$ctest = Join-Path $Directory 'ctest.exe'
if (!(Test-Path -LiteralPath $ctest -PathType Leaf)) { throw "Missing CTest executable: $ctest" }
& $ctest --test-dir $Directory --timeout 30 --no-tests=error --output-on-failure --output-junit $report --output-log $log
$code = $LASTEXITCODE
$details = Join-Path $Directory 'Testing\Temporary\LastTest.log'
if (Test-Path -LiteralPath $details) { Copy-Item -LiteralPath $details -Destination $results }
if ($code -ne 0) { throw "CTest failed with exit code $code." }
[xml]$summary = Get-Content -LiteralPath $report -Raw
if ([int]$summary.testsuite.tests -lt 1 -or [int]$summary.testsuite.failures -ne 0) {
    throw 'Missing or unsuccessful test results.'
}
