#Requires -Version 5.1
[CmdletBinding(SupportsShouldProcess, ConfirmImpact='High')]
param(
    [Parameter(Mandatory)][string]$StorageRoot,
    [ValidateRange(4,64)][int]$MemoryGB = 8,
    [ValidateRange(2,32)][int]$Processors = 6,
    [string]$ConfigPath = (Join-Path $PSScriptRoot '..\..\build\VM\Local.psd1')
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
. (Join-Path $PSScriptRoot 'VM.Common.ps1')
$config = Read-KawaiVMConfig $ConfigPath
$vm = Get-KawaiTestVM $config
$drives = @(Get-VMHardDiskDrive -VM $vm)
if ($vm.State -notin 'Running','Off' -or $drives.Count -ne 1 -or (Get-VMSnapshot -VM $vm)) {
    throw 'Expected a running or powered-off test VM with one disk and no checkpoints.'
}
$disk = Get-VHD -Path $drives[0].Path
if ($disk.VhdType -ne 'Dynamic' -or $disk.ParentPath -or
    !$disk.Path.StartsWith("$($config.Directory)\", [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Expected an independent dynamic disk inside the VM directory.'
}
$root = Get-Item -LiteralPath $StorageRoot
$checkout = (Resolve-Path -LiteralPath "$PSScriptRoot\..\..").Path
if (!$root.PSIsContainer -or $root.FullName -notmatch '^[A-Za-z]:\\' -or
    ($root.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
    ("$($root.FullName)\").StartsWith("$checkout\", [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Choose a local storage directory outside the checkout.'
}
$target = Join-Path $root.FullName $vm.Name
$move = $config.Directory -ne $target
if ($move -and ((Test-Path -LiteralPath $target) -or
    $target.StartsWith("$($config.Directory)\", [StringComparison]::OrdinalIgnoreCase) -or
    $root.PSDrive.Free -lt ($disk.FileSize + $MemoryGB * 1GB))) {
    throw 'Use a new destination with enough space for the disk and guest memory.'
}

$local = (Resolve-Path -LiteralPath $ConfigPath).Path
$text = [IO.File]::ReadAllText($local)
function Update-LocalSetting([string]$Key, [string]$Value) {
    $pattern = [regex]("(?im)^([ \t]*" + $Key + "[ \t]*=[ \t]*)(?:'[^']*'|[0-9]+)(?=[ \t]*(?:#.*)?\r?$)")
    if ($pattern.Matches($script:text).Count -ne 1) { throw "Unexpected configuration format for $Key." }
    $script:text = $pattern.Replace($script:text, { param($m) $m.Groups[1].Value + $Value })
}
Update-LocalSetting StorageRoot ("'" + $root.FullName.Replace("'","''") + "'")
$running = $vm.State -eq 'Running'
if (!$PSCmdlet.ShouldProcess($vm.Name, "Move to $target, shut down, set $Processors vCPUs and $MemoryGB GiB static RAM, compact disk and restore power state")) { return }
$principal = [Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()
if (!$principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'Run from an elevated PowerShell window.'
}
if ($move) {
    Move-VMStorage -VM $vm -DestinationStoragePath $target
    [IO.File]::WriteAllText($local, $text, [Text.Encoding]::UTF8)
}
$vm = Get-KawaiTestVM (Read-KawaiVMConfig $local)
$path = (Get-VMHardDiskDrive -VM $vm).Path
if (!$path.StartsWith("$target\", [StringComparison]::OrdinalIgnoreCase)) { throw 'Unexpected disk path.' }
if ($running) { Stop-VM -VM $vm -Confirm:$false }
$vm = Get-VM -Id $vm.Id
if ($vm.State -ne 'Off') { throw 'Guest shutdown did not complete.' }
try {
    Set-VM -VM $vm -StaticMemory -MemoryStartupBytes ($MemoryGB * 1GB) -ProcessorCount $Processors
    Update-LocalSetting MemoryGB $MemoryGB
    Update-LocalSetting Processors $Processors
    [IO.File]::WriteAllText($local, $text, [Text.Encoding]::UTF8)
    # Reclaim unused blocks without truncating the disk or changing guest partitions.
    Optimize-VHD -Path $path -Mode Full
} finally {
    if ($running -and (Test-VHD -Path $path)) { Start-VM -VM $vm }
}
Get-VM -Id $vm.Id | Select-Object Name, State, Path, ProcessorCount, MemoryStartup, DynamicMemoryEnabled
Get-VHD -Path $path | Select-Object Path, FileSize, Size, VhdType
