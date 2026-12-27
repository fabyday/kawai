# Running and debugging Kawai in VS Code

Open the repository root with **File → Open Folder**. The workspace assumes
Windows x64, Visual Studio 2022 with Desktop development with C++, a Windows
SDK and CMake 3.21 or later on PATH. Install the recommended Microsoft C/C++,
CMake Tools and PowerShell extensions. Node.js on PATH is needed only for
the JavaScript policy tests and TypeScript debugging. No npm install is needed.

## First run

1. Press **Ctrl+Shift+B**. The default task configures the VS 2022 x64
   generator and builds Debug in `build/VS2022`. Allow time for the initial
   dependency download. [Offline instructions](Development.md#building-and-running-kawai)
   describe the pinned archives.
2. Use **Terminal → Run Test Task** and choose **Kawai: Test Debug**.
3. Set a breakpoint in `Source/Core/Application.cpp` at the construction of
   `Plugin::LivePlugin`. Open **Run and Debug**, select **C++ | FocusBorder
   startup (headless)** and press **F5**. This loads the DLLs, evaluates the
   plugin and exits. Without a breakpoint the process will finish quickly.
4. Press **F10** to step over, **F11** to step in and **Shift+F5** to stop.
   Use **Ctrl+F5** for the same launch without a debugger.

For IntelliSense, select the Visual Studio 2022 x64 kit and run **CMake:
Configure** if CMake Tools has not yet populated its configuration. The tasks
use CMake directly and do not require an active CMake Tools launch target.

## Choose a debugging target

| Run and Debug selection | Useful breakpoint | What runs |
| --- | --- | --- |
| C++ / FocusBorder startup | `Source/Service/NativeServices.cpp`, `NativeService::initialize` | Real DLL discovery and startup. No calls that draw on the host. |
| C++ / Plugin with mock services | `Source/Plugin/Runtime.cpp`, `invokeMethod` | QuickJS-NG and simulated desktop frames from the CTest fixture. |
| C++ / Live reload with mock services | `Source/Plugin/LivePlugin.cpp`, `candidate->update()` | Simulated compile, module and update failures, then a successful replacement. |
| C++ / Window Lab layout | `Tests/Fixtures/WindowLab/Layout.cpp`, `placeNode` | Step through nested splits and mirrored placement with negative coordinates. No windows open. |
| C++ / Run empty host | `Source/Platform/MessageLoop.cpp`, `MessageLoop::run` | A background message loop with no plugins. Use the stop command below. |
| TypeScript / FocusBorder with mock services | `Plugins/FocusBorder/FocusBorder.ts`, first line of `update()` | Node.js runs a source-mapped development bundle with mock window, display and overlay APIs. Inspect frames and calls in the Debug Console. |
| PowerShell / Watch VM scenario | `Scripts/VM/Invoke-KawaiVM.ps1`, before `New-PSSession` | Host-side deployment and monitoring. Select a scenario when prompted. |

```powershell
.\build\VS2022\Debug\Kawai.exe --stop
```

Use the stop command only for your local background instance. This command
targets the current Windows session. The TypeScript debugger executes trusted
workspace code in Node with normal user permissions. It does not attach to
QuickJS. The C++ targets debug local processes. The PowerShell target does
not attach a native debugger to the guest.

## Try settings locally

Choose **Ctrl+Shift+P → Tasks: Run Task → Kawai: Preview settings** with
Node.js 22.18 or newer. The task creates missing test files from packaged
defaults and leaves existing edits alone. Use **Ctrl+P** to open
`build/Settings/Tiling.json` or `build/Settings/FocusBorder.json`.
Use **Ctrl+Space** for completions. Save to update the terminal preview.

The preview uses five simulated windows and the plugin's layout functions.
Each bracket shows the members of one tile. Both drag examples start with
the same layout. Change `swap.modifier` to `"ctrl"` and compare the output.
No VM or running Kawai process is required. Stop the task with Ctrl+C.
For a one-time preview run `node Scripts/PreviewSettings.mjs`.

These files are local to this checkout and live under the excluded build
directory. Back them up before cleaning that directory. Move a file aside
and rerun the preview to restore its defaults. Normal builds and release
packages continue to use the defaults in the plugin directories.

## Interactive VM testing

Follow [VM setup and scenarios](../Scripts/VM/README.md) first. VS Code
tasks inherit the editor's account and permissions. If Hyper-V management
is unavailable there, use the commands in an authorized PowerShell terminal.

Open **Ctrl+Shift+P → Tasks: Run Task** and choose **Kawai: VM watch**.
Pick **WindowLab**. Sign in to the guest if necessary. After the tour, change
`radius` in `build/Settings/FocusBorder.json` and save. Use Ctrl+Space
for property suggestions and hover for the allowed units and ranges. Watch for
`Reload <revision> ok` in the task terminal. An error keeps the current
plugin active. Save a correction to retry. Ctrl+C detaches the watcher.
Enter in the guest console stops the demo.

Choose **SplitView** in the same task to start directly in the
[interactive split and stack example](../Scripts/VM/README.md#split-view).
The watcher updates FocusBorder. Rebuild the native fixture by rerunning the task.

Choose **Desktop** for [ordinary guest applications](../Scripts/VM/README.md#desktop).
Open `build/Settings/Tiling.json` and switch `indicator` between `icons`
and `lines`. Save to reload the plugin in the current guest session.
Use **Tasks: Run Task → Kawai: Test Tiling rules** with Node.js 22.18 or newer
to preview the selected swap modes and run the simulated drag and focus tests.
See the [VM checklist](../Scripts/VM/README.md#check-stack-visibility-and-swapping)
for a manual run.

| Task | Use |
| --- | --- |
| Kawai: VM watch without viewer | Use an existing unlocked desktop without starting VMConnect. |
| Kawai: VM run once | Deploy the selected scenario with FocusBorder and exit the host task. |
| Kawai: VM replay scenario | Restart a verified demo and recreate its scenario. |
| Kawai: VM status | Check the guest and checkpoint state. |
| Kawai: VM workflow checks | Run local script checks with synthetic VM objects and credentials. |
| Kawai: VM save credential | Replace a saved PowerShell Direct login for this VM. |
| Kawai: VM test without reset | Run the automated suite in the running VM and retrieve reports. |
| Kawai: VM test with baseline reset | **Discards guest changes** before and after testing. Stop Watch and save guest work first. |

## Troubleshooting

- An unbound C++ breakpoint usually means the selected path was not executed.
  Use the plugin mock target for `update()`. The startup check intentionally
  stops before the first desktop frame. Rebuild Debug after changing C++.
- For an unbound TypeScript breakpoint, set it on executable code, choose
  the Node target and check that **Kawai: Bundle TypeScript for debugger**
  finished successfully. The generated CJS file contains an inline source map.
- If Windows reports a locked executable during linking, stop its debug
  session or the local background host before building again.
- For plugin errors inspect `%LOCALAPPDATA%\Kawai\Logs\Kawai.log` on the
  machine where Kawai ran. VM transfer and reload messages are recorded in
  `build/VM/Results/<run-id>/Runner.log` on the host.
