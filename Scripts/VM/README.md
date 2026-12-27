# Windows VM testing

## Interactive scenarios

Already have a configured VM and a clean signed-in checkpoint? Open a host
PowerShell terminal in the checkout. For a new machine, start with
[prerequisites](#prerequisites), [provisioning](#provision-once) and
[the baseline](#capture-a-baseline). For VS Code use
[Tasks: Run Task → Kawai: VM watch](../../Docs/VSCode.md#interactive-vm-testing).

```powershell
.\Scripts\VM\Invoke-KawaiVM.ps1 Status
node Scripts/PreviewSettings.mjs
.\Scripts\VM\Invoke-KawaiVM.ps1 Demo -Scenario WindowLab -Watch
```

The optional Node.js 22.18+ command creates local test settings and previews
both plugins. The Demo command builds Release, starts the configured guest if necessary,
reuses or opens VMConnect, waits for the signed-in desktop, and launches the
scenario as the guest user. A running guest keeps its current state. Demo
does not restore a checkpoint. The watcher stays in the terminal until you
detach or Kawai exits. Leave VMConnect open.

| Scenario | What opens in the guest | What to try |
| --- | --- | --- |
| `Desktop` | Tiling on ordinary guest apps, including existing windows | Drag a title bar to swap windows and click a stack icon outside the first tile. |
| `SplitView` | FocusBorder and four lab windows in three fixed tiles | Drag to swap tiles. Click a vertical marker or press Tab to switch stack pages. |
| `WindowLab` | FocusBorder and three controlled windows | Watch a six-second tour. Move or resize the first panel, activate the fixed-size window and drag the borderless panel. |
| `Editor` | The default TXT editor, a fresh sample and the demo console | Type and switch between the editor and console. Add `-FocusBorder` or `-Watch` for the outline. This is the default scenario. |
| `Manual` | FocusBorder and the console only | Open your own guest applications, switch displays and test ordinary workflows. |

```powershell
# Default TXT application, with live edits
.\Scripts\VM\Invoke-KawaiVM.ps1 Demo -Scenario Editor -Watch

# Existing guest apps, no new viewer and no background watcher
.\Scripts\VM\Invoke-KawaiVM.ps1 Demo -Scenario Manual -NoConnect

# Restart the lab and show the automatic tour again
.\Scripts\VM\Invoke-KawaiVM.ps1 Demo -Scenario WindowLab -RestartDemo
```

Run one command at a time. Press Ctrl+C on the host to detach before
switching scenarios. The next Demo compares its scenario, watch mode,
binaries and plugin files with the current run. A match reuses the running
session. A change starts a fresh scenario after gracefully stopping the
previous verified Kawai process. Closing the console, disconnecting the viewer
and signing out are different operations.

### Desktop

```powershell
.\Scripts\VM\Invoke-KawaiVM.ps1 Demo -Scenario Desktop -Watch
```

This scenario moves real guest windows. It uses the signed-in desktop,
starts the Tiling plugin and opens sample apps such as Notepad, Paint and
File Explorer when available. Open another resizable application to add it
to the layout. With the default settings, the fourth and following windows
join the stack, initially in the first tile. Click an external marker or use
Alt+Tab to bring a window forward. Markers stay visible when focus leaves
the stack, including when a different app covers the work area. Minimize a
window to leave the layout and restore it to rejoin.

Run `node Scripts/PreviewSettings.mjs` from the repository root once to create
the local files. Edit `build/Settings/Tiling.json` and save with Watch running.
For a VM-free rehearsal see [Try settings locally](../../Docs/VSCode.md#try-settings-locally).

| Setting | Effect |
| --- | --- |
| `indicator` | `"icons"` shows executable icons with letter fallbacks. `"lines"` shows thin vertical bars. |
| `symbols` | Use `["★", "◆", "●"]` to override the first three icons in stack order. Use `[]` for automatic icons. |
| `tiles` | Maximum of 1, 2 or 3 per display. Set 1 to stack every eligible window. |
| `size`, `inactiveOpacity` | Marker height in DIPs and inactive alpha from 1 to 255. |
| `gap`, `radius`, `color` | Minimum tile spacing, focus radius in DIPs and outline color. |
| `swap.default` | `"stack"` exchanges whole tiles. `"window"` exchanges their front windows only. |
| `swap.modifier` | `"shift"`, `"ctrl"` or `"alt"`. Hold the key before starting the drag. |
| `swap.modified` | Swap mode when the selected key is held. Defaults to `"window"`. |

Each display uses its own work area. Small screens and minimum window sizes
can reduce the number of tiles. Maximized, fullscreen, fixed-size, owned,
hidden, tool, topmost and shell windows stay outside the layout. Windows may
decline placement or focus. The log reports measured placements, marker count
and available icons. Press **Enter** in the guest demo console to stop Kawai.
Applications stay open. Original positions are restored where possible.

#### Check stack visibility and swapping

Use four or more eligible windows on one display. With the default settings,
identify a stack by its markers and choose another tile as the destination.

1. Focus another tile, then maximize an unrelated app. The markers should
   stay visible. Restore the app before dragging.
2. Drag a stacked window by its title bar onto the other tile. Release inside
   the tile. The entire stack and its markers should move there together.
3. Hold **Shift** before dragging the front window back. Only the two front
   windows should exchange places. The remaining stack stays in its tile.
4. Drop over a gap to cancel the exchange. Close or minimize members until
   only one remains. The markers should disappear and the gutter should close.
5. With Watch running, try the following replacement for the `swap` property.
   A plain drag now exchanges front windows, and Ctrl moves the entire stack.
   Reloading recreates plugin state and can reset the tile order.

```json
"swap": { "default": "window", "modifier": "ctrl", "modified": "stack" }
```

The guest log records `Tiling swap=stack` or `Tiling swap=window` on a swap.
Run `node --test Tests/Unit/Tiling.test.cjs` on the host for the equivalent
policy checks using simulated snapshots.

### Split View

```powershell
.\Scripts\VM\Invoke-KawaiVM.ps1 Demo -Scenario SplitView
```

The layout starts immediately on the primary display. Click a tile first if
Windows keeps the console focused. A and B share the large tile. C and D
occupy the upper and lower tiles. Each window shows its place in the layout.

- Click a vertical marker or press **Tab** in any panel to switch stack pages.
  The filled marker identifies the visible page. The outline follows focus.
- Drag anywhere outside the markers. Release the pointer over another tile
  to swap its visible window with yours. The hidden page stays in the stack.
  Drop in a gap or press **Esc** while dragging to cancel.
- Press **L** to mirror the split and **R** to restore the initial arrangement.
- **Alt+F4** closes the lab. **Enter** in the guest console stops Kawai too.

For a quick check, switch to B and drag it onto C. The stack should now
contain A and C, with B in the upper tile. Switch back to A and press **R**.
The lab moves only its own windows. Add `-Watch` for FocusBorder edits.
Changes to the native split fixture require another Demo run.

### Window Lab controls

The tour moves and resizes the first window, switches to the second,
minimizes it, activates the borderless panel and restores the second window.
When the tour ends all panels remain interactive. Only fixture windows are
moved. Windows may decline a focus request, so click a panel if needed.

| Control in a lab window | Result |
| --- | --- |
| **Space** or click | Stop the automatic tour and take control. |
| **R** | Restore the three windows and replay the tour. |
| **L** | Mirror the [nested split layout](../../Docs/Architecture.md#logical-layout-and-native-placement) without replacing the windows. |
| **T** | Toggle always-on-top for the active panel. Press again to undo. |
| Close a panel or **Alt+F4** | End the lab process. Kawai remains active. Run Demo again to recreate the panels. |
| **Enter in the guest console** | Stop Kawai. The fixture exits with its host. User applications remain open. |

For a manual check, drag the resizable panel across the others, shrink it,
minimize it, restore it and try the borderless panel. Check that there is
one outline on the active window, that the old position clears and that
clicks reach the application. Repeat at another DPI scale when available.

### Change the plugin without restarting Kawai

1. Run `Demo -Scenario WindowLab -Watch` and wait for the host terminal to
   print `Watching`. The running process ID appears in the guest console.
2. Edit `build/Settings/FocusBorder.json`. Try `"radius": 18` and
   `"color": "#FFB454"`. Save the file.
3. Wait for `Reload <revision> ok`. Click another panel. Its outline should
   use the new settings without changing the Kawai PID or restarting the tour.
4. Set `radius` to -1 to test rejection. The previous plugin should continue.
   Change it back to a valid value and save. Restore your preferred settings.
5. Stop monitoring with Ctrl+C on the host. To end the scenario itself, press
   Enter in the guest demo console. Close any text editor separately.

Desktop watches `Tiling.ts` and `Layout.ts` in `Plugins/Tiling`.
Other scenarios watch `FocusBorder.ts` and `index.js` in `Plugins/FocusBorder`.
Both the initial deployment and the watcher use `build/Settings/<Plugin>.json`
when present, falling back to the plugin's `settings.json` when absent.
Each local file replaces the full settings document for that demo.
The watcher checks every 300 ms and waits for two matching
samples before sending these three files through PowerShell Direct. Each
file must fit within 1 MiB. The guest compiles locally, tests the first
update and reports success or a rejection. One watcher should manage
a VM at a time. The watcher does not install packages, transfer new imports
or reload native DLLs. After editing C++, CMake, service grants or fixture
code, detach and run Demo again. Use `-RestartDemo` for a fresh session.

### Troubleshooting a run

| Symptom | Check |
| --- | --- |
| Hyper-V access denied | Use a host account with Hyper-V management rights. An integrated terminal inherits VS Code's permissions. |
| Invalid VM configuration | Check `build/VM/Local.psd1`, the external storage root and the VM name. Keep the local file outside Git. |
| No baseline or more than one matching checkpoint | Follow [Capture a baseline](#capture-a-baseline). Demo validates the baseline even though it never restores it. |
| Repeated sign-in requests | Keep one unlocked guest desktop, keep the same viewer open and use the same host account. See [credentials](#remember-the-guest-account). |
| Console missing or session changed | Sign in to one guest desktop as the account used for PowerShell Direct. Retry after Explorer starts. |
| Unrelated Kawai detected | The script will not stop it. Close that instance from its original desktop. |
| No live updates | Confirm the terminal still says Watching, the source file is in the checkout and the command included `-Watch`. Inspect `Runner.log` and the guest log. |
| Reload rejected | Correct the source or setting and save again. The previous in-memory context survives compilation, module and first-update errors. A new start requires valid files. |
| No acknowledgement or guest disconnected | Verify Kawai is running, detach the old task and run the scenario again with `-RestartDemo -Watch`. |
| CTest reports missing | Read the staging path and recovery procedure in [Test and recover](#test-and-recover). Avoid restoring until results are copied. |

Host logs are in `build/VM/Results/<run-id>/Runner.log`. The active guest
directory is under `%LOCALAPPDATA%\Kawai\TestRuns`. A reused session can
have a different guest run ID from the latest host log directory. Runtime
logs live in `%LOCALAPPDATA%\Kawai\Logs\Kawai.log` on the guest. The guest
does not need a network connection, VS Code, Node.js or a compiler toolchain.

## Quick start for an existing VM

Open PowerShell on the **host** in the Kawai repository root. Use the account
that manages Hyper-V. If the VM already has a clean checkpoint and a local
configuration, skip provisioning. Do not copy the template over your settings.

```powershell
.\Scripts\VM\Invoke-KawaiVM.ps1 Status
.\Scripts\VM\Invoke-KawaiVM.ps1 Demo
```

1. Confirm the demo. If no credentials are available, enter the guest administrator
   username and password in this same host terminal. Use the guest password, not
   the Windows Hello PIN. The first successful Demo connection saves the password
   for this host user and VM ID. Pass `-NoSaveCredential` to skip saving.
2. Demo starts the VM if needed and reuses an existing local VMConnect viewer.
   Keep that window open. If Windows is locked, sign in or unlock it **in the VM**
   as the same guest administrator. Keep a single desktop session open.
3. In VMConnect, look for a PowerShell console showing the Kawai process ID
   and a file named `Kawai-Demo.txt` in the guest's default TXT editor. Choose
   an editor if Windows prompts. The editor may reuse an existing tab.
4. Compare the PID with the Details tab in the guest Task Manager. Type into
   the sample, resize it, or switch between the console and editor. Kawai runs
   a background message loop. The demo harness opens the file. Plain Demo leaves window management disabled.
5. Return to the **guest demo console** and press **Enter** to request a
   graceful Kawai shutdown. Close the editor separately. Closing just the
   editor leaves Kawai running. If the console was closed, use the command
   below in the same guest desktop, replacing the run ID with the one in
   the staging path printed on the host.

```powershell
# Guest only
& "$env:LOCALAPPDATA\Kawai\TestRuns\<run-id>\Kawai.exe" --stop
```

## Running Demo again

Run the same command again to apply edits. When the running demo has the
same executable, mode and package contents, the host reuses it without
uploading the package or opening a new guest console or TXT. If the build
or settings changed, the host stages the new package first. The interactive
task verifies the previous demo's session, PID, run directory and Ready.txt,
requests normal shutdown with `--stop` and waits for it to exit. An unrelated
Kawai process is left alone. Existing text editor windows are never closed.

```powershell
# Do not launch a viewer. Useful when you already have a guest connection.
.\Scripts\VM\Invoke-KawaiVM.ps1 Demo -FocusBorder -NoConnect

# Reopen a closed demo console or TXT even if the package is identical.
.\Scripts\VM\Invoke-KawaiVM.ps1 Demo -FocusBorder -RestartDemo
```

Demo preserves the current guest state and never restores automatically.
It verifies the new executable's PID, path and desktop session. Confirm the
editor visually. The host records startup in `build/VM/Results/<run-id>/Runner.log`.
Copy any notes you want to keep before restoring. For a repeatable clean start,
save your work, run `.\Scripts\VM\Invoke-KawaiVM.ps1 Restore` on the host,
then run Demo again. Restore discards all guest changes since the checkpoint.

## Remember the guest account

Demo can save the account on first use. To set it explicitly or replace an
expired password, run SaveCredential on the host and enter the guest account
in the terminal. SaveCredential stores the value without testing a connection.

```powershell
.\Scripts\VM\Invoke-KawaiVM.ps1 SaveCredential
.\Scripts\VM\Invoke-KawaiVM.ps1 Demo -FocusBorder
```

Demo, Test and Retry use an explicit `-Credential` first, then the saved
credential for that VM ID, then an interactive prompt. Demo remembers a newly
prompted password only after PowerShell Direct succeeds. Test and Retry leave
the file unchanged. Passing `-Credential` to Demo overrides the stored value
for one run. Remove the stored value with

```powershell
.\Scripts\VM\Invoke-KawaiVM.ps1 ForgetCredential
```

The host stores the username and a Windows DPAPI-encrypted password under
`%LOCALAPPDATA%\Kawai\VM\Credentials\<vm-id>.clixml`. The same Windows user
on the same computer can decrypt it, including programs running as that user.
See [Export-Clixml](https://learn.microsoft.com/en-us/powershell/module/microsoft.powershell.utility/export-clixml?view=powershell-5.1).
Use a dedicated guest account. Keep credentials out of the repository, VM
package, environment variables and command history. This applies only to
PowerShell Direct. Sign in to the guest desktop separately for the demo.
The scenario allows up to a minute for the guest desktop to appear.

## Highlight the focused window

From the repository root in **host PowerShell**, run

```powershell
.\Scripts\VM\Invoke-KawaiVM.ps1 Demo -FocusBorder
```

The guest console should print `FocusBorder active` on startup. On a new
launch the host checks the Kawai process path, session ID and loaded service
DLL paths. The guest desktop is left running.

Edit `build/Settings/FocusBorder.json` on the host.
The default outer corner radius is 10 DIPs. Set `radius` to 0 for square
corners or try 16 for a rounder look. Run Demo -FocusBorder again to deploy edits.

1. Click the editor, then the console. A rounded cyan 3 DIP outline should follow the
   active window, leaving no outline on the old window.
2. Drag and resize the editor by its edges. The outline should follow without
   intercepting clicks. Test another DPI scale or a second monitor if available.
3. Minimize the editor or click the desktop. The old outline should disappear.
4. Press Enter in the guest console. Both Kawai and the outline should exit.
   Close the editor separately. Check `%LOCALAPPDATA%\Kawai\Logs\Kawai.log`
   in the guest and `Runner.log` in the host results directory on failure.

The host checks the packaged plugin before deploying it. The guest runs
`Kawai.exe --plugin FocusBorder` (with `--watch` for live updates) using esbuild and
QuickJS-NG runtime. The [TypeScript plugin](../../Plugins/FocusBorder/FocusBorder.ts)
uses Window, Display and Overlay inside Kawai. No separate border process,
Node installation or network connection is needed. For more detail, run the
following in a second guest PowerShell window while Kawai is running.

```powershell
Set-Content "$env:LOCALAPPDATA\Kawai\LogLevel.txt" VERBOSE -Encoding Ascii
Get-Content "$env:LOCALAPPDATA\Kawai\Logs\Kawai.log" -Tail 30 -Wait
```

Use `DEBUG` for compilation and cache messages or `INFO` to restore the
default. See [runtime logging](../../Docs/Development.md#runtime-logging).
Plain Demo and automated Test runs do not deploy the overlay.

| Host action | Effect |
| --- | --- |
| `Status` | Show the VM and checkpoints. |
| `Start` | Power on only. Use `vmconnect.exe localhost Kawai-Test` to view the default VM. |
| `Baseline` | Capture a clean signed-in desktop once. |
| `Demo` | Start a visible TXT scenario and leave it running. |
| `Demo -FocusBorder` | Add a click-through outline to the current foreground window. |
| `Demo -Scenario WindowLab -Watch` | Launch the automated tour and monitor source edits. |
| `Demo -Scenario SplitView` | Start fixed tiles with drag swaps and a two-window stack. |
| `Demo -Scenario Desktop -Watch` | Tile ordinary guest apps and watch Tiling settings and sources. |
| `Demo -Scenario Manual` | Start FocusBorder for ordinary guest use. |
| `SaveCredential` / `ForgetCredential` | Replace or remove the encrypted PowerShell Direct login. |
| `Test` | Restore, run automated tests, collect reports and restore again. |
| `Retry` | Run automated tests in the current session without a reset. |
| `Restore` | Discard guest changes and return to the baseline. |

Use `-WhatIf` to preview an action. Run one action at a time. If Demo reports
an existing Kawai process, stop that instance before trying again. If it cannot
find the desktop, check the signed-in account and close duplicate sessions.

## Prerequisites

Use an elevated Windows PowerShell 5.1 or PowerShell 7 session with the Hyper-V
management tools and a running Hyper-V host. Use the repository's Visual Studio
2022 x64 toolchain and CMake 3.21 or later. Run commands from the checkout root.

```powershell
.\Scripts\VM\Test-VMWorkflow.ps1
$package = .\Scripts\VM\New-KawaiTestPackage.ps1
if (!(Test-Path -LiteralPath .\build\VM\Local.psd1)) {
    Copy-Item .\Scripts\VM\VM.example.psd1 .\build\VM\Local.psd1
}
```

Only copy the template on first setup. Edit the local file and set `StorageRoot`
to an existing local directory outside the checkout, with room for a full guest
disk, snapshots and guest memory. Keep `build/` locally excluded from Git or
supply an external file with `-ConfigPath`. Never put credentials in this file.
The target directory is the VM name under `StorageRoot`. Defaults are four
virtual CPUs and 6 GiB RAM.

## Provision once

Choose one source. Preview with `-WhatIf`, then omit it after verifying the
target. Creation refuses to overwrite an existing VM or directory. Provisioning
leaves the target powered off. A failure may leave a partial copy for inspection.

```powershell
Get-VM | Select-Object Name, State, Generation
$sourceName = Read-Host 'Enter the exact name of the powered-off source VM'
.\Scripts\VM\New-KawaiVM.ps1 -SourceVMName $sourceName -WhatIf
# After verifying the preview, run once to create the VM.
.\Scripts\VM\New-KawaiVM.ps1 -SourceVMName $sourceName
```

The clone path copies the current disk into an independent dynamic VHDX. Keep
the source off throughout the operation. Use a trusted, bootable Generation 2
template with one disk, no virtual TPM and no device-bound encryption. The copy
includes all existing user data. Protect it like the original. Check that you
can sign in with a local password and that the Windows image is still usable.

For a fresh install, skip the clone commands above. Run
`.\Scripts\VM\New-KawaiVM.ps1 -IsoPath (Read-Host 'Windows ISO path')`.
This path creates a
100 GiB dynamic disk with Secure Boot and a local virtual TPM. Use media that
supports an offline installation. Finish setup in VMConnect, then eject the ISO.
Neither path enables networking or installs host features.

## Optional storage migration before the first checkpoint

Save guest work first. Run `Move-KawaiVM.ps1 -StorageRoot $newRoot -WhatIf`
with an existing destination parent outside the checkout. Omit `-WhatIf` to
move the VM, update its local configuration, apply six vCPUs and 8 GiB static
memory, and compact its dynamic disk. A running guest shuts down and restarts.
Compaction preserves the disk capacity and may reclaim no space.

## Capture a baseline

```powershell
.\Scripts\VM\Invoke-KawaiVM.ps1 Start
.\Scripts\VM\Invoke-KawaiVM.ps1 Status
```

Open the test VM in Hyper-V Manager. Sign in with a dedicated local guest
administrator, finish setup, close unrelated applications and leave the desktop
unlocked. Capture the baseline only after the guest is ready. A standard
checkpoint preserves the signed-in session and may contain sensitive data.

```powershell
.\Scripts\VM\Invoke-KawaiVM.ps1 Baseline
.\Scripts\VM\Invoke-KawaiVM.ps1 Test -WhatIf
.\Scripts\VM\Invoke-KawaiVM.ps1 Test
```

## Test and recover

**Test and Restore discard changes since the baseline.** Do not use this VM for
other work. Run one test at a time. The Test action builds a fresh Release
package, resolves guest credentials, restores the checkpoint and
copies the package into `%LOCALAPPDATA%\Kawai\TestRuns\<run-id>` in the guest.
It runs CTest and
retrieves `Tests.xml` (JUnit), `CTest.log` and `LastTest.log` into
`build/VM/Results/<run-id>/`. Test failures propagate after collection and reset.
If collection fails, retrieve missing files manually from the reported guest
directory before using Test or Restore again.

Use `.\Scripts\VM\Invoke-KawaiVM.ps1 Retry` on a running VM to test a fresh
package without restoring the checkpoint before or after the run. Existing
guest files survive. This is a diagnostic run with the current guest state.
The host's `Runner.log` records the staging path, runner output, execution errors
and individual file transfer errors even when no CTest reports were generated.

```powershell
.\Scripts\VM\Invoke-KawaiVM.ps1 Restore
```

PowerShell Direct is noninteractive. Demo uses a temporary on-demand scheduled
task with the signed-in guest user's limited interactive token. It removes
the task registration after startup and stores no password. No guest network
adapter is needed. Keep desktop-changing commands out of the automated suite.
VM results do not cover physical display, input or GPU behavior.

## Portable package

The package includes the local CTest executable and a relative test manifest
derived from CTest discovery. The separate Release build links the MSVC runtime
statically. The guest needs neither Visual Studio nor a CMake installation.
Copy a fresh package to a writable folder in a Windows guest, or extract a ZIP
of its contents there, then run the following from that folder.

```powershell
.\Invoke-GuestTests.ps1
```

Collect the `Results` directory. Use a fresh extraction for each run to avoid
mixing reports. The standalone runner does not manage snapshots. Results from
running it locally are packaging checks only.
