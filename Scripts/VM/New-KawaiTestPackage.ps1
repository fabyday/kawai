#Requires -Version 5.1
[CmdletBinding()]
param([switch]$FocusBorder, [ValidateSet('Tiling','FocusBorder')][string]$DemoPlugin = 'FocusBorder')

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..')).Path
$build = Join-Path $root 'build\VM'

# Keep the normal build untouched. A static Release CRT avoids a guest installer.
cmake -S $root -B $build -G 'Visual Studio 17 2022' -A x64 -DBUILD_TESTING=ON -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded | Out-Host
if ($LASTEXITCODE -ne 0) { throw 'VM configuration failed.' }
cmake --build $build --config Release | Out-Host
if ($LASTEXITCODE -ne 0) { throw 'VM build failed.' }

$cache = Get-Content -LiteralPath (Join-Path $build 'CMakeCache.txt')
$ctest = ($cache -match '^CMAKE_CTEST_COMMAND:INTERNAL=')[0].Split('=', 2)[1]
$json = & $ctest --test-dir $build -C Release --show-only=json-v1
if ($LASTEXITCODE -ne 0) { throw 'CTest discovery failed.' }
$tests = ($json -join [Environment]::NewLine | ConvertFrom-Json).tests
if (!$tests.Count) { throw 'No tests found.' }

# Only translate the existing non-desktop test format. Fail closed on new
# commands and properties instead of silently changing their CTest semantics.
$files = @{}
$manifest = foreach ($test in $tests) {
    $name = $test.name
    $exe = Split-Path -Leaf $test.command[0]
    $arg = $test.command[1]
    if ($test.command.Count -ne 2 -or $name -notmatch '^(Service|Host)\.[a-zA-Z0-9]+$' -or
        $arg -notmatch '^[a-zA-Z0-9-]+$' -or
        $exe -notin @('KawaiServiceTests.exe','KawaiHostTests.exe','Kawai.exe') -or
        ($exe -eq 'Kawai.exe' -and $arg -ne '--check')) {
        throw "Unsupported VM test command for $name."
    }
    $source = (Resolve-Path -LiteralPath $test.command[0]).Path
    if (!$source.StartsWith("$build\", [StringComparison]::OrdinalIgnoreCase) -or
        ($files.ContainsKey($exe) -and $files[$exe] -ne $source)) {
        throw "Unexpected test binary for $name."
    }
    $files[$exe] = $source
    'add_test({0} "./{1}" "{2}")' -f $name, $exe, $arg
    foreach ($property in $test.properties) {
        if ($property.name -eq 'WORKING_DIRECTORY') { continue }
        if ($property.name -ne 'TIMEOUT' -or [string]$property.value -notmatch '^\d+(\.0+)?$') {
            throw "Unsupported CTest property $($property.name) on $name."
        }
        'set_tests_properties({0} PROPERTIES TIMEOUT {1})' -f $name, [int]$property.value
    }
}

$package = Join-Path $build ('Packages\' + [guid]::NewGuid().ToString('N'))
$null = New-Item -ItemType Directory -Path $package
Copy-Item -LiteralPath $ctest -Destination $package
foreach ($file in $files.Values) { Copy-Item -LiteralPath $file -Destination $package }
Copy-Item -LiteralPath (Join-Path $build 'Tests\FocusBorder.test.js') -Destination $package
Copy-Item -LiteralPath (Join-Path $build 'Release\ThirdPartyNotices.txt') -Destination $package
if ($FocusBorder) {
    $release = Join-Path $build 'Release'
    foreach ($file in @('esbuild.exe', 'Services\FocusBorder.services', 'Services\Window.dll',
                         'Services\Display.dll', 'Services\Overlay.dll',
                         'Plugins\FocusBorder\FocusBorder.ts', 'Plugins\FocusBorder\index.js',
                         'Plugins\FocusBorder\settings.json', 'Services\Tiling.services',
                         'Plugins\Tiling\Tiling.ts','Plugins\Tiling\Layout.ts','Plugins\Tiling\settings.json')) {
        $target = Join-Path $package $file
        $null = New-Item -ItemType Directory -Path (Split-Path -Parent $target) -Force
        Copy-Item -LiteralPath (Join-Path $release $file) -Destination $target
    }
    $settings = Join-Path $root "build\Settings\$DemoPlugin.json"
    if (Test-Path -LiteralPath $settings -PathType Leaf) {
        if ((Get-Item -LiteralPath $settings).Length -gt 1MB) { throw "Settings exceed 1 MiB: $settings" }
        Copy-Item -LiteralPath $settings -Destination (Join-Path $package "Plugins\$DemoPlugin\settings.json") -Force
        Write-Host "VM test settings: $settings"
    }
    # Keep demo bundles and diagnostics separate from the developer's normal Kawai cache.
    $originalData = $env:LOCALAPPDATA
    try {
        $env:LOCALAPPDATA = Join-Path $build 'PackageChecks'
        $check = Start-Process -FilePath (Join-Path $package 'Kawai.exe') -WindowStyle Hidden -Wait -PassThru `
            -ArgumentList '--check','--plugin',$DemoPlugin
        if ($check.ExitCode -ne 0) {
            throw "$DemoPlugin package check failed. See $env:LOCALAPPDATA\Kawai\Logs\Kawai.log."
        }
    } finally {
        $env:LOCALAPPDATA = $originalData
    }
}
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'Invoke-GuestTests.ps1') -Destination $package
Set-Content -LiteralPath (Join-Path $package 'CTestTestfile.cmake') -Value $manifest -Encoding Ascii
Write-Output $package
