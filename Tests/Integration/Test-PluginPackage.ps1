#Requires -Version 5.1
# Exercise the shipped host, DLLs and compiler without a message loop or desktop calls.
[CmdletBinding()]
param([string]$Bin = (Join-Path $PSScriptRoot '..\..\build\VS2022\Debug'))

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$root = Join-Path $PSScriptRoot ('..\..\build\PluginChecks\' + [guid]::NewGuid().ToString('N'))
$root = (New-Item -ItemType Directory -Path $root).FullName
foreach ($item in @('Kawai.exe','Services','Plugins')) {
    Copy-Item -LiteralPath (Join-Path $Bin $item) -Destination $root -Recurse
}
$compiler = Join-Path $root 'esbuild.exe'
$services = Join-Path $root 'Services\FocusBorder.services'
$policy = Join-Path $root 'Plugins\FocusBorder\index.js'
$settings = Join-Path $root 'Plugins\FocusBorder\settings.json'
$log = Join-Path $root 'Kawai\Logs\Kawai.log'
$cache = Join-Path $root 'Kawai\Cache\FocusBorder.js'

function Invoke-PluginCheck {
    param([int]$Expected, [string]$Plugin = 'FocusBorder')
    $process = Start-Process -FilePath (Join-Path $root 'Kawai.exe') -WindowStyle Hidden -PassThru -Wait -ArgumentList '--check','--plugin',$Plugin
    if ($process.ExitCode -ne $Expected) {
        throw "Expected $Expected, got $($process.ExitCode). Check $log"
    }
}

$previous = $env:LOCALAPPDATA
try {
    $env:LOCALAPPDATA = $root
    $null = New-Item -ItemType Directory -Path "$root\Kawai"
    Set-Content -LiteralPath "$root\Kawai\LogLevel.txt" -Encoding Ascii -Value 'VERBOSE'
    Copy-Item -LiteralPath (Join-Path $Bin 'esbuild.exe') -Destination $compiler
    Invoke-PluginCheck 0 'Tiling'
    Invoke-PluginCheck 0
    $first = (Get-FileHash -LiteralPath $cache).Hash
    Invoke-PluginCheck 0
    $messages = Get-Content -LiteralPath $log -Raw
    foreach ($message in @('[DEBUG] FocusBorder initialized', '[DEBUG] Plugin cache hit',
                           '[VERBOSE] Service ready: Window', '[VERBOSE] Service ready: Display',
                           '[VERBOSE] Service ready: Overlay')) {
        if (!$messages.Contains($message)) { throw "Missing log entry $message" }
    }
    Set-Content -LiteralPath $cache -Value 'invalid cache' -Encoding Ascii
    Invoke-PluginCheck 0
    if ((Get-FileHash -LiteralPath $cache).Hash -ne $first) { throw 'Cache repair failed.' }
    Set-Content -LiteralPath $settings -Encoding Ascii -Value '{"radius":-1}'
    Invoke-PluginCheck 1
    Set-Content -LiteralPath $settings -Encoding Ascii -Value '{"radius":0}'
    Invoke-PluginCheck 0
    Copy-Item -LiteralPath (Join-Path $Bin 'Plugins\FocusBorder\settings.json') -Destination $settings -Force
    Add-Content -LiteralPath $policy -Value 'kawai.log.info("Changed policy");' -Encoding Ascii
    Invoke-PluginCheck 0
    if ((Get-FileHash -LiteralPath $cache).Hash -eq $first -or
        !(Select-String -LiteralPath $log -SimpleMatch 'Changed policy' -Quiet)) {
        throw 'Imported JS change was ignored.'
    }
    Add-Content -LiteralPath $policy -Value 'invalid syntax !' -Encoding Ascii
    Invoke-PluginCheck 1
    Copy-Item -LiteralPath (Join-Path $Bin 'Plugins\FocusBorder\index.js') -Destination $policy -Force
    Set-Content -LiteralPath $services -Encoding Ascii -Value 'Window 2 0','Display 1 0','Overlay 1 0'
    Invoke-PluginCheck 1
    Set-Content -LiteralPath $services -Encoding Ascii -Value 'Window 1 0','Display 1 0'
    Invoke-PluginCheck 1
    Set-Content -LiteralPath $services -Encoding Ascii -Value '..\Window 1 0'
    Invoke-PluginCheck 1
    Invoke-PluginCheck 2 '..\FocusBorder'
    $null = New-Item -ItemType Directory -Path "$root\Plugins\Sample"
    Set-Content -LiteralPath "$root\Services\Sample.services" -Value '' -NoNewline -Encoding Ascii
    Set-Content -LiteralPath "$root\Plugins\Sample\Sample.ts" -Encoding Ascii -Value @'
if (Object.keys(kawai.services).length || typeof std !== "undefined" || typeof os !== "undefined") {
    throw new Error("Undeclared services or native modules");
}
export function update(): void {}
'@
    Invoke-PluginCheck 0 Sample
    Write-Output 'Plugin package checks passed.'
} finally {
    $env:LOCALAPPDATA = $previous
}
