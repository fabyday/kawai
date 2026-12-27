#Requires -Version 5.1
[CmdletBinding(SupportsShouldProcess, ConfirmImpact='High')]
param(
    [Parameter(Mandatory,Position=0)]
    [ValidateSet('Status','Start','Baseline','Restore','Test','Retry','Demo','SaveCredential','ForgetCredential')]
    [string]$Action,
    [string]$ConfigPath = (Join-Path $PSScriptRoot '..\..\build\VM\Local.psd1'),
    [pscredential]$Credential,
    [ValidateSet('Editor','WindowLab','SplitView','Desktop','Manual')]
    [string]$Scenario = 'Editor',
    [switch]$Watch,
    [switch]$FocusBorder,
    [switch]$NoConnect,
    [switch]$RestartDemo,
    [switch]$NoSaveCredential
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
if (($Watch -or $PSBoundParameters.ContainsKey('Scenario')) -and $Action -ne 'Demo') {
    throw '-Scenario and -Watch require the Demo action.'
}
if ($Watch -or $Scenario -ne 'Editor') { $FocusBorder = $true }
if ($FocusBorder -and $Action -ne 'Demo') { throw '-FocusBorder requires the Demo action.' }
if (($NoConnect -or $RestartDemo -or $NoSaveCredential) -and $Action -ne 'Demo') {
    throw '-NoConnect, -RestartDemo and -NoSaveCredential require the Demo action.'
}
. (Join-Path $PSScriptRoot 'VM.Common.ps1')
$config = Read-KawaiVMConfig $ConfigPath
$vm = Get-KawaiTestVM $config

switch ($Action) {
    'SaveCredential' {
        $path = Get-KawaiCredentialPath $vm.Id
        if ($PSCmdlet.ShouldProcess($vm.Name, 'Save or replace the encrypted guest password for this host user')) {
            if (!$Credential) {
                $Credential = Request-KawaiCredential $vm.Name
            }
            if (!$Credential) { throw 'No credential supplied. Nothing was saved.' }
            Save-KawaiCredential -Path $path -Credential $Credential
            Write-Host "Saved guest credentials for $($vm.Name)."
        }
        return
    }
    'ForgetCredential' {
        $path = Get-KawaiCredentialPath $vm.Id
        if ((Test-Path -LiteralPath $path -PathType Leaf) -and
            $PSCmdlet.ShouldProcess($vm.Name, 'Remove the saved guest credential for this host user')) {
            Remove-Item -LiteralPath $path -ErrorAction Stop
        }
        return
    }
    'Status' {
        $vm | Select-Object Name, Id, State, Path, Heartbeat
        Get-VMSnapshot -VM $vm | Select-Object Name, Id, CreationTime, State
        return
    }
    'Start' {
        if ($vm.State -ne 'Running' -and $PSCmdlet.ShouldProcess($vm.Name, 'Start isolated VM')) {
            Start-VM -VM $vm
        }
        return
    }
    'Baseline' {
        if ($vm.State -ne 'Running' -or $vm.CheckpointType -ne 'Standard') {
            throw 'Start a VM with standard checkpoints and sign in before taking the baseline.'
        }
        if (Get-VMSnapshot -VM $vm | Where-Object Name -eq $config.Baseline) {
            throw 'A baseline already exists. Existing snapshots will not be replaced.'
        }
        if ($PSCmdlet.ShouldProcess($vm.Name, "Save current signed-in desktop as $($config.Baseline)")) {
            Checkpoint-VM -VM $vm -SnapshotName $config.Baseline
            Get-KawaiBaseline $vm $config.Baseline | Select-Object Name, Id, State
        }
        return
    }
}

$baseline = Get-KawaiBaseline $vm $config.Baseline
if ($Action -eq 'Restore') {
    if ($PSCmdlet.ShouldProcess($vm.Name, "Discard changes and restore $($baseline.Name)")) {
        Restore-VMSnapshot -VMSnapshot $baseline -Confirm:$false
    }
    return
}

$reset = $Action -eq 'Test'
$demo = $Action -eq 'Demo'
if ($demo) {
    $pluginName = if ($Scenario -eq 'Desktop') { 'Tiling' } else { 'FocusBorder' }
    $operation = "Start or reuse the $Scenario scenario, replacing a changed demo gracefully"
    if ($RestartDemo) { $operation = "Restart the verified demo with $Scenario" }
    if (!$NoConnect) { $operation += ' and reuse or open VMConnect' }
    if ($Scenario -eq 'Desktop') { $operation += ' and tile ordinary guest application windows' }
    elseif ($FocusBorder) { $operation += ' and highlight the active window with FocusBorder' }
    if ($Watch) { $operation += ' and watch the plugin sources for changes' }
} elseif ($reset) {
    $operation = "Discard changes, restore $($baseline.Name), run tests, collect logs and restore again"
} else {
    if ($vm.State -ne 'Running') { throw 'Retry requires a running VM.' }
    $operation = 'Run in a new guest directory without restoring any checkpoint'
}
if (!$PSCmdlet.ShouldProcess($vm.Name, $operation)) { return }

# Resolve PowerShell Direct credentials before a viewer can cover the terminal.
$credentialVMId = $vm.Id
$remember = $false
if (!$Credential) {
    $Credential = Read-KawaiCredential (Get-KawaiCredentialPath $credentialVMId)
}
if (!$Credential) {
    $remember = $demo -and !$NoSaveCredential
    if ($remember) {
        Write-Host 'After successful authentication, Windows will save this guest password encrypted for this host account. Use -NoSaveCredential to skip saving.'
    }
    $Credential = Request-KawaiCredential $vm.Name
}
if (!$Credential) { throw 'Guest credentials are required for PowerShell Direct.' }

if ($demo) {
    if ($vm.State -ne 'Running') { Start-VM -VM $vm }
    if (!$NoConnect) { Open-KawaiViewer $vm }
    Write-Host 'Keep the guest desktop signed in and unlocked. No need to reconnect an existing session.'
}

# Finish the build before discarding any guest state.
$packageOptions = @{ FocusBorder = $FocusBorder }
if ($demo) { $packageOptions.DemoPlugin = $pluginName }
$package = & (Join-Path $PSScriptRoot 'New-KawaiTestPackage.ps1') @packageOptions
$runId = Split-Path -Leaf $package
$output = Join-Path (Split-Path -Parent (Split-Path -Parent $package)) "Results\$runId"
$null = New-Item -ItemType Directory -Path $output

if ($reset) {
    Restore-VMSnapshot -VMSnapshot $baseline -Confirm:$false
    $vm = Get-KawaiTestVM $config
    if ($vm.Id -ne $credentialVMId) { throw 'VM identity changed after restore.' }
    if ($vm.State -in @('Off','Saved')) { Start-VM -VM $vm }
}

# PowerShell Direct uses the VM ID and requires neither networking nor guest WinRM setup.
$session = $null
$deployed = $false
$collected = $false
try {
    $session = New-PSSession -VMId $vm.Id -Credential $Credential
    if ($remember) {
        Save-KawaiCredential -Path (Get-KawaiCredentialPath $credentialVMId) -Credential $Credential
        Write-Host 'PowerShell Direct credentials saved. Use ForgetCredential to remove them.'
    }
    $diagnostics = Join-Path $output 'Runner.log'
    if ($demo) {
        $files = @(Get-Item -LiteralPath (Join-Path $package 'Kawai.exe'))
        $scenarioPath = Join-Path $package 'Scenario.json'
        [ordered]@{ Name = $Scenario; Watch = $Watch.IsPresent } | ConvertTo-Json -Compress |
            Set-Content -LiteralPath $scenarioPath -Encoding Ascii
        $files += Get-Item -LiteralPath $scenarioPath
        if ($Scenario -in @('WindowLab','SplitView')) {
            $lab = Join-Path $PSScriptRoot '..\..\build\VM\Tests\Release\KawaiWindowLab.exe'
            Copy-Item -LiteralPath $lab -Destination $package
            $files += Get-Item -LiteralPath (Join-Path $package 'KawaiWindowLab.exe')
        }
        $files += Get-Item -LiteralPath (Join-Path $package 'ThirdPartyNotices.txt')
        if ($FocusBorder) {
            foreach ($item in @('esbuild.exe','Services','Plugins')) {
                $files += Get-Item -LiteralPath (Join-Path $package $item)
            }
        }
        $manifest = @{}
        foreach ($item in $files) {
            $entries = if ($item.PSIsContainer) {
                Get-ChildItem -LiteralPath $item.FullName -Recurse -File
            } else { $item }
            foreach ($file in $entries) {
                $relative = $file.FullName.Substring($package.Length + 1)
                $manifest[$relative] = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash
            }
        }
        $inspect = Join-Path $PSScriptRoot 'Get-KawaiDemoState.ps1'
        try {
            $previous = Invoke-Command -Session $session -FilePath $inspect -ArgumentList $vm.Name,$manifest,$RestartDemo.IsPresent -ErrorAction Stop
        } catch {
            Set-Content -LiteralPath $diagnostics -Value $_.Exception.Message -Encoding UTF8
            throw
        }
        if ($previous.Reuse) {
            $message = "Reusing Kawai demo PID $($previous.AppId) in session $($previous.SessionId). Use -RestartDemo to reopen $Scenario."
            Set-Content -LiteralPath $diagnostics -Value $message -Encoding UTF8
            Write-Output $message
            if ($Watch) {
                & (Join-Path $PSScriptRoot 'Watch-KawaiPlugin.ps1') -Session $session -RunId $previous.RunId -Manifest $manifest -Log $diagnostics -Plugin $pluginName
            }
            return
        }
    } else {
        $files = Get-ChildItem -LiteralPath $package -File
    }
    $destination = Invoke-Command -Session $session -ArgumentList $runId -ScriptBlock {
        param($RunId)
        $ErrorActionPreference = 'Stop'
        $path = Join-Path $env:LOCALAPPDATA "Kawai\TestRuns\$RunId"
        if (Test-Path -LiteralPath $path) { throw 'Guest staging directory already exists.' }
        (New-Item -ItemType Directory -Path $path).FullName
    }
    Write-Host "Guest staging directory: $destination"
    Set-Content -LiteralPath $diagnostics -Value "Guest directory: $destination" -Encoding UTF8
    $files | ForEach-Object {
        Copy-Item -LiteralPath $_.FullName -Destination "$destination\$($_.Name)" -Recurse -ToSession $session
    }
    if ($demo) {
        $launcher = Join-Path $PSScriptRoot 'Start-EditorScenario.ps1'
        try {
            $scenarioArgs = @($destination,$vm.Name,$FocusBorder.IsPresent,$previous.SessionId,$previous.AppId,$previous.RunId)
            Invoke-Command -Session $session -FilePath $launcher -ArgumentList $scenarioArgs -ErrorAction Stop |
                ForEach-Object {
                    Add-Content -LiteralPath $diagnostics -Value "$_" -Encoding UTF8
                    Write-Output $_
                }
            if ($Watch) {
                & (Join-Path $PSScriptRoot 'Watch-KawaiPlugin.ps1') -Session $session -RunId $runId -Manifest $manifest -Log $diagnostics -Plugin $pluginName
            }
        } catch {
            Add-Content -LiteralPath $diagnostics -Value $_.Exception.Message -Encoding UTF8
            throw
        } finally {
            Write-Host "Demo log: $diagnostics"
        }
        return
    }
    $deployed = $true
    $executionError = $null
    try {
        # Send the host-side runner through PowerShell Direct. The remote session
        # does not need to load a script file from its staging directory.
        $runner = Join-Path $package 'Invoke-GuestTests.ps1'
        Invoke-Command -Session $session -FilePath $runner -ArgumentList $destination -ErrorAction Stop |
            ForEach-Object {
                Add-Content -LiteralPath $diagnostics -Value "$_" -Encoding UTF8
                Write-Output $_
            }
    } catch {
        $executionError = $_
        Add-Content -LiteralPath $diagnostics -Encoding UTF8 -Value "$($_.Exception.Message) $($_.ScriptStackTrace)"
    }
    $missing = foreach ($file in 'CTest.log','LastTest.log','Tests.xml') {
        try {
            Copy-Item -LiteralPath "$destination\Results\$file" -FromSession $session -Destination (Join-Path $output $file) -ErrorAction Stop
        } catch {
            Add-Content -LiteralPath $diagnostics -Encoding UTF8 -Value "Copy $file failed: $($_.Exception.Message)"
            $file
        }
    }
    $collected = !$missing
    Write-Host "Host results: $output"
    if ($executionError) { throw $executionError }
    if ($missing) { throw "Missing results: $($missing -join ', '). See $diagnostics" }
} finally {
    if ($session) { Remove-PSSession -Session $session }
    if ($collected -and $reset) {
        Restore-VMSnapshot -VMSnapshot $baseline -Confirm:$false
    } elseif ($deployed -and !$collected) {
        Write-Warning "Results incomplete. Recover $destination before another restore or test."
    }
}
