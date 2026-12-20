#Requires -Version 5.1
function Test-KawaiViewer {
    param([string]$Name, [guid]$VMId, [string]$CommandLine, [string]$Title)

    # VMConnect started by Hyper-V Manager may specify a GUID instead of a name.
    $idPattern = '(?i)(?<![a-f0-9-])' + [regex]::Escape($VMId.ToString()) + '(?![a-f0-9-])'
    if ($CommandLine -match $idPattern) { return $true }
    $namePattern = [regex]::Escape($Name)
    $local = '(?:localhost|\.|' + [regex]::Escape($env:COMPUTERNAME) + ')'
    if ($CommandLine -match ('\s"?' + $local + '"?\s+"?' + $namePattern + '"?(?:\s|$)')) {
        return $true
    }
    # A higher-integrity viewer may expose only its localized window title.
    return (!$CommandLine -and $Title -match ('(?<![\w-])' + $namePattern + '(?![\w-])'))
}

function Open-KawaiViewer {
    param($VM)
    $sessionId = (Get-Process -Id $PID).SessionId
    $viewers = @(Get-Process -Name vmconnect -ErrorAction SilentlyContinue |
        Where-Object SessionId -eq $sessionId)
    foreach ($viewer in $viewers) {
        $info = Get-CimInstance Win32_Process -Filter "ProcessId=$($viewer.Id)" -ErrorAction SilentlyContinue
        $line = if ($info) { $info.CommandLine } else { '' }
        if (Test-KawaiViewer $VM.Name $VM.Id $line $viewer.MainWindowTitle) {
            Write-Host "Reusing VMConnect for $($VM.Name). Keep this window open."
            return
        }
    }
    Start-Process -FilePath "$env:SystemRoot\System32\vmconnect.exe" -ArgumentList @('localhost',$VM.Name)
}

function Request-KawaiCredential {
    param([string]$VMName)
    $user = Read-Host "Guest administrator on $VMName (PowerShell Direct)"
    if ([string]::IsNullOrWhiteSpace($user)) { throw 'Guest username is required.' }
    $password = Read-Host 'Guest password' -AsSecureString
    if (!$password.Length) { throw 'Guest password is required.' }
    return [pscredential]::new($user, $password)
}

function Get-KawaiCredentialPath {
    param([Parameter(Mandatory)][guid]$VMId)
    if ([Environment]::OSVersion.Platform -ne [PlatformID]::Win32NT) {
        throw 'Credential storage requires Windows DPAPI.'
    }
    $root = [Environment]::GetFolderPath([Environment+SpecialFolder]::LocalApplicationData)
    if (!$root) { throw 'Local application data directory unavailable.' }
    return Join-Path $root "Kawai\VM\Credentials\$($VMId.ToString('D')).clixml"
}

function Save-KawaiCredential {
    param([Parameter(Mandatory)][string]$Path, [Parameter(Mandatory)][pscredential]$Credential)
    if ([Environment]::OSVersion.Platform -ne [PlatformID]::Win32NT) {
        throw 'Credential storage requires Windows DPAPI.'
    }
    if (!$Credential.UserName -or !$Credential.Password.Length) {
        throw 'A guest account and password are required.'
    }
    $null = New-Item -ItemType Directory -Path (Split-Path -Parent $Path) -Force
    # Windows Export-Clixml encrypts the SecureString for this host user.
    $Credential | Export-Clixml -LiteralPath $Path -ErrorAction Stop
}

function Read-KawaiCredential {
    param([Parameter(Mandatory)][string]$Path)
    if (!(Test-Path -LiteralPath $Path -PathType Leaf)) { return }
    try {
        $saved = Import-Clixml -LiteralPath $Path -ErrorAction Stop
        if ($saved -is [pscredential] -and $saved.UserName -and $saved.Password.Length) {
            return $saved
        }
    } catch {
        throw 'Cannot read saved guest credentials. Run SaveCredential again or use ForgetCredential.'
    }
    throw 'Invalid saved guest credentials. Run SaveCredential again or use ForgetCredential.'
}

function Read-KawaiVMConfig {
    param([string]$ConfigPath)

    $config = Import-PowerShellDataFile -LiteralPath $ConfigPath
    if ($config['StorageRoot'] -notmatch '^[a-zA-Z]:\\') {
        throw "Set StorageRoot in '$ConfigPath' to an absolute local directory outside the checkout."
    }
    if ($config.Name -notmatch '^Kawai-[a-zA-Z0-9_-]+$' -or
        $config.Baseline -notmatch '^[a-zA-Z0-9_-]+$' -or
        $config.MemoryGB -notin (4..64) -or $config.Processors -notin (2..32)) {
        throw 'Invalid VM configuration. Check Name, Baseline, MemoryGB and Processors.'
    }
    $root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..')).Path
    $path = [IO.Path]::GetFullPath((Join-Path $config.StorageRoot $config.Name))
    if ($path.StartsWith("$root\", [StringComparison]::OrdinalIgnoreCase)) {
        throw 'VM storage must be outside the source checkout.'
    }
    $config.Directory = $path
    return $config
}

function Get-KawaiTestVM {
    param([hashtable]$Config)

    $vm = Get-VM -Name $Config.Name -ErrorAction Stop
    if (@($vm).Count -ne 1 -or $vm.Notes -ne "Kawai test VM $($vm.Id)" -or
        !("$($vm.Path)\").StartsWith("$($Config.Directory)\", [StringComparison]::OrdinalIgnoreCase)) {
        throw 'Refusing to manage a VM without the expected ID marker and storage directory.'
    }
    if (@(Get-VMNetworkAdapter -VM $vm -ErrorAction Stop).Count -ne 0) {
        throw 'The test VM must have no network adapters.'
    }
    return $vm
}

function Get-KawaiBaseline {
    param($VM, [string]$Name)

    $snapshots = @(Get-VMSnapshot -VM $VM -ErrorAction Stop | Where-Object Name -eq $Name)
    if ($snapshots.Count -ne 1 -or $snapshots[0].State -notin @('Running','Saved')) {
        throw 'Expected one baseline checkpoint with memory. Create it after guest sign-in.'
    }
    $snapshot = $snapshots[0]
    if (@(Get-VMNetworkAdapter -VMSnapshot $snapshot -ErrorAction Stop).Count -ne 0) {
        throw 'The checkpoint contains a network adapter.'
    }
    return $snapshot
}
