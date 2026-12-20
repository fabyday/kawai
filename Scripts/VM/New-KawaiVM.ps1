#Requires -Version 5.1
[CmdletBinding(SupportsShouldProcess, ConfirmImpact='High')]
param(
    [string]$ConfigPath = (Join-Path $PSScriptRoot '..\..\build\VM\Local.psd1'),
    [Parameter(Mandatory, ParameterSetName='Clone')]
    [ValidatePattern('^[^*?\[\]]+$')]
    [string]$SourceVMName,
    [Parameter(Mandatory, ParameterSetName='Install')]
    [string]$IsoPath
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
. (Join-Path $PSScriptRoot 'VM.Common.ps1')
$config = Read-KawaiVMConfig $ConfigPath
$directory = $config.Directory
$disk = Join-Path $directory 'Windows.vhdx'
if ((Test-Path -LiteralPath $directory) -or (Get-VM | Where-Object Name -eq $config.Name)) {
    throw 'Target VM or directory already exists. No existing VM or disk will be replaced.'
}

$clone = $PSCmdlet.ParameterSetName -eq 'Clone'
if ($clone) {
    $source = Get-VM -Name $SourceVMName
    $drives = @(Get-VMHardDiskDrive -VM $source)
    if (@($source).Count -ne 1 -or $source.State -ne 'Off' -or $source.Generation -ne 2 -or
        $drives.Count -ne 1 -or !$drives[0].Path -or (Get-VMSecurity -VM $source).TpmEnabled) {
        throw 'Use a powered-off Generation 2 source with one Windows disk and no virtual TPM.'
    }
    $image = Get-VHD -Path $drives[0].Path
    if ($image.Attached) { throw 'The source disk is still attached.' }
    $description = "Create an independent dynamic copy of $($image.Path)"
} else {
    $iso = Get-Item -LiteralPath $IsoPath
    if ($iso.PSIsContainer -or $iso.Extension -ne '.iso') { throw 'Expected a Windows 11 ISO.' }
    $description = "Create a 100 GiB dynamic disk and attach $($iso.FullName)"
}

if (!$PSCmdlet.ShouldProcess("$($config.Name) in $directory", $description)) { return }
$null = New-Item -ItemType Directory -Path $directory
if ($clone) {
    # Convert the active leaf, including its parents, without merging or editing the source.
    Convert-VHD -Path $image.Path -DestinationPath $disk -VHDType Dynamic
    $copy = Get-VHD -Path $disk
    if ($copy.ParentPath -or $copy.Size -ne $image.Size -or !(Test-VHD -Path $disk)) {
        throw 'Independent disk validation failed. The new VM was not created.'
    }
} else {
    $null = New-VHD -Dynamic -Path $disk -SizeBytes 100GB
}

$vm = New-VM -Generation 2 -Name $config.Name -Path $directory -VHDPath $disk -MemoryStartupBytes ($config.MemoryGB * 1GB)
Get-VMNetworkAdapter -VM $vm | Remove-VMNetworkAdapter -Confirm:$false
Set-VM -VM $vm -ProcessorCount $config.Processors -AutomaticCheckpointsEnabled $false -CheckpointType Standard -AutomaticStartAction Nothing -Notes "Kawai test VM $($vm.Id)"
Set-VMFirmware -VM $vm -EnableSecureBoot On -SecureBootTemplate MicrosoftWindows
if (!$clone) {
    Set-VMKeyProtector -VM $vm -NewLocalKeyProtector
    Enable-VMTPM -VM $vm
    $dvd = Add-VMDvdDrive -VM $vm -Path $iso.FullName -Passthru
    Set-VMFirmware -VM $vm -FirstBootDevice $dvd
}
Get-KawaiTestVM $config | Select-Object Name, Id, State, Path
