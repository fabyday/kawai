#Requires -Version 5.1
# Read-only preflight. Do not copy a second package if this session already runs it.
[CmdletBinding()]
param([Parameter(Mandatory)][string]$VMName,
      [Parameter(Mandatory)][hashtable]$Manifest,
      [bool]$Restart = $false)

$ErrorActionPreference = 'Stop'
if (!(Get-Variable PSSenderInfo -ValueOnly -ErrorAction SilentlyContinue) -or
    $VMName -notmatch '^Kawai-[a-zA-Z0-9_-]+$') {
    throw 'Use Invoke-KawaiVM.ps1 Demo from the host.'
}
$guest = Get-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\Microsoft\Virtual Machine\Guest\Parameters'
if ($guest.VirtualMachineName -ne $VMName) { throw 'Unexpected Hyper-V guest identity.' }

$account = [Security.Principal.WindowsIdentity]::GetCurrent().Name
for ($attempt = 0; $attempt -lt 60; ++$attempt) {
    $sessions = @(Get-Process -Name explorer -IncludeUserName -ErrorAction SilentlyContinue |
        Where-Object { $_.UserName -eq $account -and $_.SessionId -gt 0 } |
        Select-Object -ExpandProperty SessionId -Unique)
    if ($sessions.Count) { break }
    Start-Sleep -Seconds 1
}
if ($sessions.Count -ne 1) {
    throw "Sign in to one desktop as $account in VMConnect, then retry Demo."
}
$sessionId = $sessions[0]
$apps = @(Get-Process -Name Kawai -IncludeUserName -ErrorAction SilentlyContinue |
    Where-Object SessionId -eq $sessionId)
$state = [pscustomobject]@{ SessionId = $sessionId; AppId = 0; RunId = ''; Reuse = $false }
if (!$apps.Count) { return $state }
if ($apps.Count -ne 1 -or $apps[0].UserName -ne $account -or !$apps[0].Path) {
    throw 'Cannot identify a single Kawai demo owned by the signed-in guest. No process was stopped.'
}

$app = $apps[0]
$directory = Split-Path -Parent $app.Path
$runId = Split-Path -Leaf $directory
$ready = Join-Path $directory 'Ready.txt'
if ($runId -notmatch '^[a-f0-9]{32}$' -or
    $app.Path -ne (Join-Path $env:LOCALAPPDATA "Kawai\TestRuns\$runId\Kawai.exe") -or
    !(Test-Path -LiteralPath $ready -PathType Leaf) -or
    (Get-Content -LiteralPath $ready -Raw).Trim() -ne [string]$app.Id) {
    throw 'Running Kawai is not a verified demo. Close it manually before starting Demo.'
}
$state.AppId = $app.Id
$state.RunId = $runId
$focus = 'Services\FocusBorder.services'
if ($Restart -or $Manifest.ContainsKey($focus) -ne (Test-Path -LiteralPath (Join-Path $directory $focus) -PathType Leaf)) {
    return $state
}
foreach ($relative in $Manifest.Keys) {
    $path = Join-Path $directory $relative
    if (!(Test-Path -LiteralPath $path -PathType Leaf) -or
        (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $Manifest[$relative]) {
        return $state
    }
}
if ($Manifest.ContainsKey('KawaiWindowLab.exe')) {
    $lab = Get-Process -Name KawaiWindowLab -ErrorAction SilentlyContinue |
        Where-Object { $_.SessionId -eq $sessionId -and $_.Path -eq (Join-Path $directory 'KawaiWindowLab.exe') }
    if (!$lab) { return $state }
}
$state.Reuse = !$app.HasExited
return $state
