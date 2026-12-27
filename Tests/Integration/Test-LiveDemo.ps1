#Requires -Version 5.1
# Real Kawai, esbuild, QuickJS and watch script. Replace only the guest transport.
# The private fixture has zero service grants and never creates a desktop window.
[CmdletBinding()]
param([string]$Bin = (Join-Path $PSScriptRoot '..\..\build\VS2022\Debug'))

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$sessionId = (Get-Process -Id $PID).SessionId
if (Get-Process -Name Kawai -ErrorAction SilentlyContinue | Where-Object SessionId -eq $sessionId) {
    throw 'This optional check needs a session without another local Kawai host.'
}
$run = [guid]::NewGuid().ToString('N')
$root = (New-Item -ItemType Directory -Path (Join-Path $PSScriptRoot "..\..\build\LiveChecks\$run")).FullName
$guest = Join-Path $root "Kawai\TestRuns\$run"
$local = Join-Path $root 'Plugins\FocusBorder'
$deployed = Join-Path $guest 'Plugins\FocusBorder'
$scripts = Join-Path $root 'Scripts\VM'
foreach ($folder in @($scripts, $local, $deployed, "$guest\Services")) {
    $null = New-Item -ItemType Directory -Path $folder
}
Copy-Item -LiteralPath (Join-Path $PSScriptRoot '..\..\Scripts\VM\Watch-KawaiPlugin.ps1') -Destination $scripts
foreach ($binary in @('Kawai.exe','esbuild.exe')) {
    Copy-Item -LiteralPath (Join-Path $Bin $binary) -Destination $guest
}
[IO.File]::WriteAllText("$guest\Services\FocusBorder.services", '')
[IO.File]::WriteAllText("$guest\Scenario.json", '{"Name":"Manual","Watch":true}')
$entry = @'
import settings from "./settings.json";
import { label } from "./index.js";
let last = 0;
export function update(): void {
    if (settings.fail) throw new Error("fixture rejected");
    if (Date.now() - last > 100) {
        kawai.log.info(label + settings.radius);
        last = Date.now();
    }
}
'@
foreach ($folder in @($local, $deployed)) {
    [IO.File]::WriteAllText("$folder\FocusBorder.ts", $entry)
    [IO.File]::WriteAllText("$folder\index.js", 'export const label = "radius=";')
    [IO.File]::WriteAllText("$folder\settings.json", '{"radius":10}')
}
$hostLog = Join-Path $root 'Kawai\Logs\Kawai.log'
$messages = [Collections.Generic.List[string]]::new()
$settings = New-Item -ItemType Directory -Path (Join-Path $root 'build\Settings')
$edits = Join-Path $settings.FullName 'FocusBorder.json'
function Invoke-Command {
    param($Session, $ScriptBlock, $ArgumentList, $ErrorAction)
    if ($Session -ne 'Loopback' -or [datetime]::UtcNow -gt $limit) { throw 'Watch loop timeout.' }
    $PSSenderInfo = @{ Synthetic = $true }
    $reply = & $ScriptBlock @ArgumentList
    if ($reply -eq 'alive') { return $reply }
    if ($reply -eq 'stopped') { throw 'Fixture exited during reload.' }
    $messages.Add($reply)
    switch ($messages.Count) {
        1 { [IO.File]::WriteAllText($edits, '{"fail":true}') }
        2 {
            # A fresh log entry from the old context proves it is still updating.
            $before = (Get-Item -LiteralPath $hostLog).Length
            Start-Sleep -Milliseconds 450
            if ((Get-Item -LiteralPath $hostLog).Length -le $before -or
                (Get-Content -LiteralPath $hostLog -Tail 1) -notlike '*radius=10*') {
                throw 'Last good plugin stopped after a rejected change.'
            }
            [IO.File]::WriteAllText($edits, '{"radius":22}')
        }
        3 { return 'stopped' }
    }
    return $reply
}

$original = $env:LOCALAPPDATA
$app = $null
try {
    $env:LOCALAPPDATA = $root
    $app = Start-Process -FilePath "$guest\Kawai.exe" -ArgumentList '--plugin FocusBorder --watch' -PassThru -WindowStyle Hidden
    if ($app.WaitForExit(1000)) { throw "Kawai exited early. Check $hostLog" }
    Set-Content -LiteralPath "$guest\Ready.txt" -Value $app.Id -Encoding Ascii
    [IO.File]::WriteAllText($edits, '{invalid')
    $limit = [datetime]::UtcNow.AddSeconds(35)
    & "$scripts\Watch-KawaiPlugin.ps1" -Session Loopback -RunId $run -Manifest @{} -Log "$root\Runner.log"
    if ($messages.Count -ne 3 -or $messages[0] -notlike 'error *esbuild*' -or
        $messages[1] -notlike 'error *fixture rejected*' -or $messages[2] -ne 'ok' -or
        $app.HasExited -or !(Select-String -LiteralPath $hostLog -SimpleMatch 'radius=22' -Quiet)) {
        throw "Unexpected reload sequence. Check $hostLog"
    }
    if ((Get-Content (Join-Path $local 'settings.json') -Raw) -ne '{"radius":10}') {
        throw 'Test settings modified the source package.'
    }
    Write-Output 'Live demo loopback passed. The same process recovered from compile and first-update errors.'
} finally {
    $env:LOCALAPPDATA = $original
    if ($app -and !$app.HasExited -and $app.Path -eq "$guest\Kawai.exe") {
        $stop = Start-Process -FilePath "$guest\Kawai.exe" -ArgumentList '--stop' -WindowStyle Hidden -Wait -PassThru
        if ($stop.ExitCode -ne 0 -or !$app.WaitForExit(5000)) { throw 'Could not stop the fixture.' }
    }
}
