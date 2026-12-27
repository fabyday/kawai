#Requires -Version 5.1
# This script runs through PowerShell Direct only. The task runs as the signed-in
# guest user because applications in the remoting session have no visible desktop.
[CmdletBinding()]
param([Parameter(Mandatory)][string]$Directory, [Parameter(Mandatory)][string]$VMName,
      [bool]$FocusBorder = $false, [int]$ExpectedSession = 0,
      [int]$PreviousId = 0, [string]$PreviousRun = '')

$ErrorActionPreference = 'Stop'
if (!(Get-Variable PSSenderInfo -ValueOnly -ErrorAction SilentlyContinue) -or
    $VMName -notmatch '^Kawai-[a-zA-Z0-9_-]+$') {
    throw 'Use Invoke-KawaiVM.ps1 Demo from the host.'
}
$guest = Get-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\Microsoft\Virtual Machine\Guest\Parameters'
if ($guest.VirtualMachineName -ne $VMName) { throw 'Unexpected Hyper-V guest identity.' }
$runId = Split-Path -Leaf $Directory
if ($runId -notmatch '^[a-f0-9]{32}$' -or
    $Directory -ne (Join-Path $env:LOCALAPPDATA "Kawai\TestRuns\$runId")) {
    throw 'Unexpected demo directory.'
}
$account = [Security.Principal.WindowsIdentity]::GetCurrent().Name
$sessions = @(Get-Process -Name explorer -IncludeUserName -ErrorAction SilentlyContinue |
    Where-Object { $_.UserName -eq $account -and $_.SessionId -gt 0 } |
    Select-Object -ExpandProperty SessionId -Unique)
if ($sessions.Count -ne 1 -or $sessions[0] -ne $ExpectedSession) {
    throw 'Guest desktop session changed during deployment. Retry Demo.'
}
$sessionId = $sessions[0]
if ($FocusBorder -ne (Test-Path -LiteralPath (Join-Path $Directory 'Services\FocusBorder.services') -PathType Leaf)) {
    throw 'Unexpected FocusBorder demo payload.'
}
$scenario = Get-Content -LiteralPath (Join-Path $Directory 'Scenario.json') -Raw | ConvertFrom-Json
if ($scenario.Name -notin @('Editor','WindowLab','SplitView','Desktop','Manual') -or $scenario.Watch -isnot [bool] -or
    (($scenario.Watch -or $scenario.Name -ne 'Editor') -and !$FocusBorder)) {
    throw 'Invalid guest scenario.'
}
if ($PreviousId -and $PreviousRun -notmatch '^[a-f0-9]{32}$') { throw 'Invalid previous demo run.' }
@{ Session = $sessionId; AppId = $PreviousId; RunId = $PreviousRun } |
    ConvertTo-Json -Compress | Set-Content -LiteralPath (Join-Path $Directory 'Launch.json') -Encoding Ascii

# Run --stop in the interactive session that owns the local stop event.
# Recheck the old process after staging. Never interpolate arguments into the command.
$launch = {
    $ErrorActionPreference = 'Stop'
    $app = $null
    $border = Test-Path -LiteralPath '.\Services\FocusBorder.services'
    try {
        $launchInfo = Get-Content -LiteralPath '.\Launch.json' -Raw | ConvertFrom-Json
        $desktop = (Get-Process -Id $PID).SessionId
        if ($desktop -ne $launchInfo.Session) { throw 'Unexpected interactive session.' }
        $running = @(Get-Process -Name Kawai -ErrorAction SilentlyContinue | Where-Object SessionId -eq $desktop)
        if ($running.Count) {
            $old = $running[0]
            if ($running.Count -ne 1 -or $old.Id -ne $launchInfo.AppId -or $launchInfo.RunId -notmatch '^[a-f0-9]{32}$') {
                throw 'Kawai changed during deployment. No process was stopped.'
            }
            $prior = Join-Path $env:LOCALAPPDATA ('Kawai\TestRuns\' + $launchInfo.RunId)
            if ($old.Path -ne (Join-Path $prior 'Kawai.exe') -or
                (Get-Content -LiteralPath (Join-Path $prior 'Ready.txt') -Raw).Trim() -ne [string]$old.Id) {
                throw 'Could not verify the previous demo. No process was stopped.'
            }
            $stop = Start-Process -FilePath '.\Kawai.exe' -ArgumentList '--stop' -PassThru -Wait
            if ($stop.ExitCode -ne 0 -or !$old.WaitForExit(5000)) {
                throw 'The previous demo did not stop normally. Check its guest console.'
            }
        }
        $scenario = Get-Content -LiteralPath '.\Scenario.json' -Raw | ConvertFrom-Json
        $Host.UI.RawUI.WindowTitle = 'Kawai | ' + $scenario.Name
        $options = @{ FilePath = '.\Kawai.exe'; PassThru = $true }
        $plugin = if ($scenario.Name -eq 'Desktop') { 'Tiling' } else { 'FocusBorder' }
        if ($border) { $options.ArgumentList = @('--plugin',$plugin) }
        if ($scenario.Watch) { $options.ArgumentList += '--watch' }
        $app = Start-Process @options
        if ($app.WaitForExit(1200)) { throw 'Kawai exited during startup. Check %LOCALAPPDATA%\Kawai\Logs\Kawai.log.' }
        $status = 'Kawai PID {0} | desktop session {1}' -f $app.Id, $app.SessionId
        Write-Host $status -ForegroundColor Green
        Write-Host 'Return to this console and press Enter to stop Kawai.'
        if ($border) {
            Write-Host ($plugin + ' active. Switch between windows to test the outline.') -ForegroundColor Cyan
        }
        if ($scenario.Watch) { Write-Host 'Live updates enabled. Save changes on the development host.' }
        if ($scenario.Name -in @('WindowLab','SplitView')) {
            $labArgs = [string]$app.Id
            if ($scenario.Name -eq 'SplitView') {
                $labArgs = '--split {0}' -f $app.Id
                Write-Host 'Split View | Drag a window onto another to swap. Click a stack marker or press Tab. L mirrors. R resets.'
            } else {
                Write-Host 'Window Lab: watch the tour, then drag, resize and switch windows. Press R in a panel to replay.'
            }
            $lab = Start-Process -FilePath '.\KawaiWindowLab.exe' -ArgumentList $labArgs -PassThru -WorkingDirectory $PWD.Path -RedirectStandardError '.\WindowLab.log'
            if ($lab.WaitForExit(600)) {
                $reason = Get-Content -LiteralPath '.\WindowLab.log' -Raw
                throw ('Window Lab exited during startup. {0}' -f $reason)
            }
        } elseif ($scenario.Name -eq 'Desktop') {
            $rule = (Get-Content -LiteralPath '.\Plugins\Tiling\settings.json' -Raw | ConvertFrom-Json).swap
            if ($rule) {
                Write-Host ('Drag swaps {0}. Hold {1} when starting a drag to swap {2}.' -f $rule.default,$rule.modifier,$rule.modified)
            }
            Write-Host 'Click a marker outside the stack to switch windows.'
            Write-Host 'Open more apps to join the stack. Restore maximized apps to tile them.'
            if (!(Get-Process -Name notepad -ErrorAction SilentlyContinue | Where-Object SessionId -eq $desktop)) {
                @('Kawai  /  Desktop', '', 'Drag a title bar onto another tile to swap.',
                  'Click a marker on the left to switch apps.', 'Open or close windows to reflow the layout.') |
                    Set-Content -LiteralPath '.\Desktop.txt' -Encoding UTF8
                Start-Process -FilePath 'notepad.exe' -ArgumentList '.\Desktop.txt'
            }
            if (!(Get-Process -Name mspaint -ErrorAction SilentlyContinue | Where-Object SessionId -eq $desktop) -and
                (Get-Command mspaint.exe -ErrorAction SilentlyContinue)) {
                Start-Process -FilePath 'mspaint.exe'
            }
            $folders = @(Get-Process -Name explorer -ErrorAction SilentlyContinue | Where-Object SessionId -eq $desktop)
            if ($folders.Count -lt 2) {
                Start-Process -FilePath 'explorer.exe' -ArgumentList ([char]34 + $env:USERPROFILE + [char]34)
            }
        } elseif ($scenario.Name -eq 'Manual') {
            Write-Host 'Free practice: open any guest apps. Kawai will follow the foreground window.'
        } else {
            @(
                'KAWAI   /   Desktop test 01'
                'Default text editor'
                ''
                $status
                if ($border) { 'FocusBorder | Switch between windows and drag or resize the editor.' }
                ''
                'Try typing below, switching windows, and resizing the editor.'
                'Kawai runs in the background. Window tiling is not implemented yet.'
                ''
                'Notes'
                '-----'
            ) | Set-Content -LiteralPath '.\Kawai-Demo.txt' -Encoding UTF8
            Invoke-Item -LiteralPath '.\Kawai-Demo.txt'
        }
        if ($app.HasExited) { throw 'Kawai exited during the scenario.' }
        Set-Content -LiteralPath '.\Ready.txt' -Value $app.Id
        while (!$app.HasExited) {
            if ([Console]::KeyAvailable -and [Console]::ReadKey($true).Key -eq 'Enter') { break }
            Start-Sleep -Milliseconds 200
        }
    } catch {
        Set-Content -LiteralPath '.\Error.txt' -Value $_.Exception.Message
        throw
    } finally {
        if ($app -and !$app.HasExited) {
            $stop = Start-Process -FilePath '.\Kawai.exe' -ArgumentList '--stop' -PassThru -Wait
            if ($stop.ExitCode -ne 0 -or !$app.WaitForExit(5000)) {
                throw 'Could not stop Kawai normally. Check the guest Task Manager.'
            }
        }
    }
}

$taskName = "Kawai-Editor-$runId"
$principal = New-ScheduledTaskPrincipal -UserId $account -LogonType Interactive -RunLevel Limited
$shell = "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe"
$action = New-ScheduledTaskAction -Execute $shell -WorkingDirectory $Directory -Argument ('-NoProfile -Command ' + $launch.ToString().Trim())
$null = Register-ScheduledTask -TaskName $taskName -Action $action -Principal $principal
try {
    Start-ScheduledTask -TaskName $taskName
    $ready = Join-Path $Directory 'Ready.txt'
    $failure = Join-Path $Directory 'Error.txt'
    for ($attempt = 0; $attempt -lt 80; ++$attempt) {
        Start-Sleep -Milliseconds 250
        if (Test-Path -LiteralPath $failure) { throw (Get-Content -LiteralPath $failure -Raw) }
        if (Test-Path -LiteralPath $ready) {
            $appId = [int](Get-Content -LiteralPath $ready -Raw)
            $process = Get-Process -Id $appId
            if ($process.SessionId -ne $sessionId -or $process.Path -ne (Join-Path $Directory 'Kawai.exe')) {
                throw 'Kawai process identity or desktop session mismatch.'
            }
            Write-Output "Kawai PID $appId in session $sessionId. Started $($scenario.Name)."
            if ($FocusBorder) {
                foreach ($dll in @('Window','Display','Overlay')) {
                    $path = Join-Path $Directory "Services\$dll.dll"
                    if ($process.Modules.FileName -notcontains $path) {
                        throw "Missing service in Kawai process: $dll"
                    }
                }
                Write-Output 'Window, Display and Overlay loaded in Kawai. Check the active window in VMConnect.'
            }
            Write-Output 'Press Enter in the guest demo console to stop Kawai. User applications stay open.'
            return
        }
    }
    $result = (Get-ScheduledTaskInfo -TaskName $taskName).LastTaskResult
    throw "Demo did not report startup within 20 seconds. Task result: $result. Check VMConnect."
} finally {
    Unregister-ScheduledTask -TaskName $taskName -Confirm:$false
}
