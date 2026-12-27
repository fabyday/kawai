#Requires -Version 5.1
# One host-side writer per interactive demo. Never copy native binaries during a reload.
[CmdletBinding()]
param([Parameter(Mandatory)]$Session,
      [Parameter(Mandatory)][ValidatePattern('^[a-f0-9]{32}$')][string]$RunId,
      [Parameter(Mandatory)][hashtable]$Manifest,
      [Parameter(Mandatory)][string]$Log,
      [ValidateSet('FocusBorder','Tiling')][string]$Plugin = 'FocusBorder')

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$source = Join-Path $PSScriptRoot "..\..\Plugins\$Plugin"
$settings = Join-Path $PSScriptRoot "..\..\build\Settings\$Plugin.json"
$files = if ($Plugin -eq 'Tiling') { @('Tiling.ts','Layout.ts','settings.json') }
         else { @('FocusBorder.ts','index.js','settings.json') }
$last = ($files | ForEach-Object { $Manifest["Plugins\$Plugin\$_"] }) -join ':'

$publish = {
    param([string]$Run, [string]$Revision, [hashtable]$Sources)
    $ErrorActionPreference = 'Stop'
    if (!(Get-Variable PSSenderInfo -ValueOnly -ErrorAction SilentlyContinue) -or
        $Run -notmatch '^[a-f0-9]{32}$') { throw 'Expected a PowerShell Direct demo.' }
    $root = Join-Path $env:LOCALAPPDATA "Kawai\TestRuns\$Run"
    $appId = [int](Get-Content -LiteralPath (Join-Path $root 'Ready.txt') -Raw)
    $process = Get-Process -Id $appId -ErrorAction SilentlyContinue
    if (!$process -or $process.Path -ne (Join-Path $root 'Kawai.exe')) { return 'stopped' }
    if (!$Revision) { return 'alive' }
    $config = Get-Content -LiteralPath (Join-Path $root 'Scenario.json') -Raw | ConvertFrom-Json
    if (!$config.Watch -or $Revision -notmatch '^[a-f0-9]{32}$') { throw 'Not a live demo.' }

    $isDesktop = $config.Name -eq 'Desktop'
    $folder = if ($isDesktop) { 'Plugins\Tiling' } else { 'Plugins\FocusBorder' }
    $names = if ($isDesktop) { @('Tiling.ts','Layout.ts','settings.json') }
             else { @('FocusBorder.ts','index.js','settings.json') }
    $directory = Join-Path $root $folder
    # Publish the token last. Kawai keeps executing the previous context while compiling.
    foreach ($name in $names) {
        $bytes = [Convert]::FromBase64String($Sources[$name])
        [IO.File]::WriteAllBytes((Join-Path $directory $name), $bytes)
    }
    [IO.File]::WriteAllText((Join-Path $root 'Reload.request'), $Revision, [Text.Encoding]::ASCII)
    $status = Join-Path $root 'Reload.status'
    for ($attempt = 0; $attempt -lt 200; ++$attempt) {
        Start-Sleep -Milliseconds 100
        if ($process.HasExited) { return 'stopped' }
        if (Test-Path -LiteralPath $status -PathType Leaf) {
            # Allow the host to atomically replace the previous result while we read it.
            $share = [IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete
            $stream = [IO.File]::Open($status, [IO.FileMode]::Open, [IO.FileAccess]::Read, $share)
            try {
                $reader = [IO.StreamReader]::new($stream)
                try { $reply = $reader.ReadToEnd() } finally { $reader.Dispose() }
            } finally { $stream.Dispose() }
            if ($reply.StartsWith("$Revision ")) { return $reply.Substring(33) }
        }
    }
    throw 'No reload acknowledgement within 20 seconds. Check the guest Kawai log and restart Watch.'
}

Write-Host "Watching $source and $settings. Ctrl+C detaches. Enter in the guest stops Kawai."
$pending = ''
$heartbeat = [datetime]::UtcNow
$reported = $false
while ($true) {
    Start-Sleep -Milliseconds 300
    try {
        $payload = @{}
        $hashes = foreach ($name in $files) {
            $path = (Join-Path $source $name)
            if ($name -eq 'settings.json' -and (Test-Path -LiteralPath $settings -PathType Leaf)) {
                $path = $settings
            }
            $bytes = [IO.File]::ReadAllBytes($path)
            if ($bytes.Length -gt 1MB) { throw "Live source exceeds 1 MiB: $name" }
            $payload[$name] = [Convert]::ToBase64String($bytes)
            $stream = [IO.MemoryStream]::new($bytes, $false)
            try { (Get-FileHash -InputStream $stream -Algorithm SHA256).Hash } finally { $stream.Dispose() }
        }
        $reported = $false
    } catch {
        if (!$reported) { Write-Warning $_.Exception.Message }
        $reported = $true
        $pending = ''
        continue
    }
    $version = $hashes -join ':'
    $token = ''
    if ($version -ne $last) {
        if ($version -ne $pending) { $pending = $version; continue }
        $token = [guid]::NewGuid().ToString('N')
    } else {
        $pending = ''
        if ([datetime]::UtcNow -lt $heartbeat) { continue }
        $payload = @{}
    }
    $reply = Invoke-Command -Session $Session -ScriptBlock $publish -ArgumentList $RunId,$token,$payload -ErrorAction Stop
    $heartbeat = [datetime]::UtcNow.AddSeconds(2)
    if ($reply -eq 'stopped') { Write-Host 'Guest demo ended.'; break }
    if (!$token) { continue }
    $last = $version
    $pending = ''
    $line = "Reload $token $reply"
    Add-Content -LiteralPath $Log -Value $line -Encoding UTF8
    if ($reply -eq 'ok') { Write-Host $line -ForegroundColor Green }
    else { Write-Warning "$line. Previous plugin still active. Save a correction to retry." }
}
