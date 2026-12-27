#Requires -Version 5.1
# No Hyper-V calls. Validate the management guards with synthetic VM objects.
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
. (Join-Path $PSScriptRoot 'VM.Common.ps1')

function Assert-KawaiRejection {
    param([scriptblock]$Operation, [string]$Expected)
    try {
        $null = & $Operation
    } catch {
        if ($_.Exception.Message -like $Expected) { return }
        throw
    }
    throw "Unexpected acceptance. Expected $Expected"
}

Assert-KawaiRejection {
    Read-KawaiVMConfig (Join-Path $PSScriptRoot 'VM.example.psd1')
} 'Set StorageRoot in *'

# Direct execution must fail before touching any desktop or creating a task.
Assert-KawaiRejection {
    & (Join-Path $PSScriptRoot 'Start-EditorScenario.ps1') -Directory $PSScriptRoot -VMName 'Kawai-Test'
} 'Use Invoke-KawaiVM.ps1 Demo*'
Assert-KawaiRejection {
    & (Join-Path $PSScriptRoot 'Get-KawaiDemoState.ps1') -VMName 'Kawai-Test' -Manifest @{ 'Kawai.exe'='test' }
} 'Use Invoke-KawaiVM.ps1 Demo*'
Assert-KawaiRejection {
    & (Join-Path $PSScriptRoot 'Invoke-KawaiVM.ps1') Test -FocusBorder -WhatIf
} '-FocusBorder requires the Demo action.'
Assert-KawaiRejection {
    & (Join-Path $PSScriptRoot 'Invoke-KawaiVM.ps1') Test -Watch -WhatIf
} '-Scenario and -Watch require the Demo action.'
Assert-KawaiRejection {
    & (Join-Path $PSScriptRoot 'Invoke-KawaiVM.ps1') Retry -Scenario WindowLab -WhatIf
} '-Scenario and -Watch require the Demo action.'
Assert-KawaiRejection {
    & (Join-Path $PSScriptRoot 'Invoke-KawaiVM.ps1') Retry -Scenario SplitView -WhatIf
} '-Scenario and -Watch require the Demo action.'
Assert-KawaiRejection {
    & (Join-Path $PSScriptRoot 'Invoke-KawaiVM.ps1') Retry -Scenario Desktop -WhatIf
} '-Scenario and -Watch require the Demo action.'

function Get-VM { param($Name) $fakeVM }
function Get-VMNetworkAdapter { param($VM, $VMSnapshot) if ($connected) { 'Adapter' } }
function Get-VMSnapshot { param($VM) $checkpoints }

$config = @{ Name = 'Kawai-Test'; Directory = 'X:\VM\Kawai-Test' }
$fakeVM = [pscustomobject]@{
    Id = [guid]::NewGuid()
    Path = $config.Directory
    Notes = 'Unrelated VM'
}
$connected = $false
Assert-KawaiRejection { Get-KawaiTestVM $config } 'Refusing to manage*'
$fakeVM.Notes = "Kawai test VM $($fakeVM.Id)"
$fakeVM.Path = "$($config.Directory)-other"
Assert-KawaiRejection { Get-KawaiTestVM $config } 'Refusing to manage*'
$fakeVM.Path = $config.Directory
$connected = $true
Assert-KawaiRejection { Get-KawaiTestVM $config } 'The test VM must have no network adapters*'
$connected = $false
if ((Get-KawaiTestVM $config).Id -ne $fakeVM.Id) { throw 'Unexpected VM identity.' }

$checkpoints = @()
Assert-KawaiRejection { Get-KawaiBaseline $fakeVM 'Clean' } 'Expected one baseline*'
$clean = [pscustomobject]@{ Name = 'Clean'; State = 'Off' }
$checkpoints = @($clean)
Assert-KawaiRejection { Get-KawaiBaseline $fakeVM 'Clean' } 'Expected one baseline*'
$clean.State = 'Running'
$checkpoints = @($clean, $clean)
Assert-KawaiRejection { Get-KawaiBaseline $fakeVM 'Clean' } 'Expected one baseline*'
$checkpoints = @($clean)
$connected = $true
Assert-KawaiRejection { Get-KawaiBaseline $fakeVM 'Clean' } 'The checkpoint contains*'
$connected = $false
if ((Get-KawaiBaseline $fakeVM 'Clean').Name -ne 'Clean') { throw 'Unexpected baseline.' }
Write-Output 'VM identity, path, isolation and baseline checks passed.'

if (!(Test-KawaiViewer $config.Name $fakeVM.Id '"C:\Windows\System32\vmconnect.exe" localhost "Kawai-Test"' '') -or
    !(Test-KawaiViewer $config.Name $fakeVM.Id "vmconnect.exe localhost -G $($fakeVM.Id)" '') -or
    !(Test-KawaiViewer $config.Name $fakeVM.Id '' 'Kawai-Test on PC - Virtual Machine Connection') -or
    (Test-KawaiViewer $config.Name $fakeVM.Id 'vmconnect.exe localhost Kawai-Test2' '') -or
    (Test-KawaiViewer $config.Name $fakeVM.Id 'vmconnect.exe otherhost Kawai-Test' 'Kawai-Test')) {
    throw 'VMConnect identity check failed.'
}

function Test-KawaiDemoState {
    # Only the read-only preflight is exercised. Never start a task or process.
    $PSSenderInfo = @{ Synthetic = $true }
    $owner = [Security.Principal.WindowsIdentity]::GetCurrent().Name
    $priorRun = [guid]::NewGuid().ToString('N')
    $existing = [pscustomobject]@{
        Id = 42; SessionId = 3; UserName = $owner; HasExited = $false
        Path = Join-Path $env:LOCALAPPDATA "Kawai\TestRuns\$priorRun\Kawai.exe"
    }
    $readyId = '42'
    $hasPluginFile = $true
    $labProcess = $null
    $scriptFile = Join-Path $PSScriptRoot 'Get-KawaiDemoState.ps1'
    $files = @{ 'Kawai.exe' = 'abc'; 'Services\FocusBorder.services' = 'abc' }
    function Get-ItemProperty { param($LiteralPath) @{ VirtualMachineName = 'Kawai-Test' } }
    function Get-Process {
        param($Name, [switch]$IncludeUserName, $ErrorAction)
        if ($Name -eq 'explorer') { [pscustomobject]@{ UserName = $owner; SessionId = 3 } }
        if ($Name -eq 'Kawai') { $existing }
        if ($Name -eq 'KawaiWindowLab' -and $labProcess) { $labProcess }
    }
    function Test-Path {
        param($LiteralPath, $PathType)
        return ($LiteralPath -notlike '*FocusBorder.services' -or $hasPluginFile)
    }
    function Get-Content { param($LiteralPath, [switch]$Raw) $readyId }
    function Get-FileHash { param($LiteralPath, $Algorithm) @{ Hash = 'abc' } }

    $result = & $scriptFile 'Kawai-Test' $files
    if (!$result.Reuse -or $result.AppId -ne 42 -or $result.RunId -ne $priorRun) {
        throw 'Identical demo was not reused.'
    }
    if ((& $scriptFile 'Kawai-Test' $files $true).Reuse) { throw 'Forced restart was ignored.' }
    $files['Scenario.json'] = 'changed'
    if ((& $scriptFile 'Kawai-Test' $files).Reuse) { throw 'Scenario change was ignored.' }
    $files['Scenario.json'] = 'abc'
    $files['KawaiWindowLab.exe'] = 'abc'
    if ((& $scriptFile 'Kawai-Test' $files).Reuse) { throw 'Closed lab was not relaunched.' }
    $labProcess = [pscustomobject]@{
        SessionId = 3; Path = Join-Path $env:LOCALAPPDATA "Kawai\TestRuns\$priorRun\KawaiWindowLab.exe"
    }
    if (!(& $scriptFile 'Kawai-Test' $files).Reuse) { throw 'Running lab was not reused.' }
    $files.Remove('KawaiWindowLab.exe')
    $files['Plugins\FocusBorder\settings.json'] = 'different'
    if ((& $scriptFile 'Kawai-Test' $files).Reuse) { throw 'Changed settings were ignored.' }
    $files.Remove('Plugins\FocusBorder\settings.json')
    $hasPluginFile = $false
    if ((& $scriptFile 'Kawai-Test' $files).Reuse) { throw 'Changed demo mode was ignored.' }
    $readyId = '999'
    Assert-KawaiRejection { & $scriptFile 'Kawai-Test' $files } 'Running Kawai is not a verified demo*'
    $readyId = '42'
    $existing.Path = 'C:\Unrelated\Kawai.exe'
    Assert-KawaiRejection { & $scriptFile 'Kawai-Test' $files } 'Running Kawai is not a verified demo*'
    $existing.SessionId = 4
    if ((& $scriptFile 'Kawai-Test' $files).AppId) { throw 'Other session selected.' }
}
Test-KawaiDemoState
Write-Output 'VMConnect and guest demo reuse checks passed.'

# Use a synthetic secret and a fresh temporary file. Never read a real account.
$first = Get-KawaiCredentialPath $fakeVM.Id
$second = Get-KawaiCredentialPath ([guid]::NewGuid())
if ($first -eq $second) { throw 'Different VMs must have separate credential files.' }
$file = Join-Path ([IO.Path]::GetTempPath()) ("Kawai-" + [guid]::NewGuid().ToString('N') + '.clixml')
try {
    if (Read-KawaiCredential $file) { throw 'Unexpected saved credential.' }
    $token = [guid]::NewGuid().ToString()
    $secret = ConvertTo-SecureString $token -AsPlainText -Force
    $account = [pscredential]::new('TestUser', $secret)
    Save-KawaiCredential -Path $file -Credential $account
    if ((Get-Content -LiteralPath $file -Raw).Contains($token)) { throw 'Password stored as text.' }
    $restored = Read-KawaiCredential $file
    if ($restored.UserName -ne 'TestUser' -or $restored.GetNetworkCredential().Password -cne $token) {
        throw 'Credential round trip failed.'
    }
    'Not a credential' | Export-Clixml -LiteralPath $file
    Assert-KawaiRejection { Read-KawaiCredential $file } 'Invalid saved guest credentials*'
    Write-Output 'VM credential storage checks passed.'
} finally {
    if (Test-Path -LiteralPath $file -PathType Leaf) { Remove-Item -LiteralPath $file }
}

# The runner must use the supplied guest directory even when called from
# another location. A missing executable must be reported before XML parsing.
$probe = Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString('N'))
$null = New-Item -ItemType Directory -Path $probe
try {
    Assert-KawaiRejection {
        & (Join-Path $PSScriptRoot 'Invoke-GuestTests.ps1') -Directory $probe
    } "Missing CTest executable: $probe\ctest.exe"
} finally {
    [IO.Directory]::Delete((Join-Path $probe 'Results'))
    [IO.Directory]::Delete($probe)
}
