# Building and running Kawai

See [VS Code debugging](VSCode.md) for F5 launch configurations and
[VM scenarios](../Scripts/VM/README.md#interactive-scenarios) for live testing.

Use Windows 11, Visual Studio 2022 with Desktop development with C++, a Windows SDK,
and CMake 3.21 or newer for the Visual Studio 2022 generator. Run these commands in
PowerShell from the repository root.

```powershell
cmake -S . -B build/VS2022 -G "Visual Studio 17 2022" -A x64
cmake --build build/VS2022 --config Debug
ctest --test-dir build/VS2022 -C Debug --output-on-failure
```

Replace `Debug` with `Release` in both commands to test an optimized build. Pass
`-DBUILD_TESTING=OFF` at configure time to omit the test executables. Keep the
build directory out of Git using a local exclude or an out-of-tree build path.

The first configure fetches pinned QuickJS-NG 0.18.0, spdlog 1.17.0 and
esbuild 0.28.2 for Windows x64. [Dependency definitions](../CMake/Dependencies.cmake)
contain the archive URLs and SHA-256 checks. Offline builds can put the same
archives in `build/Deps` under the names `v0.18.0.tar.gz`, `v1.17.0.tar.gz`
and `esbuild.tgz`. The default build stages runtime files beside Kawai.exe.
Keep [third-party notices](ThirdPartyNotices.txt) with the binaries.

## Windows builds and releases

The [Windows workflow](../.github/workflows/windows.yml) runs on pushes and pull
requests to `main`, manual runs, and published GitHub releases. It builds x64
Release with the static MSVC runtime, runs CTest, Node.js tests and simulated VM
checks, then tests plugin loading and live reload from the extracted ZIP. Visual
checks still require a [Windows VM](../Scripts/VM/README.md).

To reproduce the package locally, use a fresh output directory for each build.

```powershell
cmake -S . -B build/CI -G "Visual Studio 17 2022" -A x64 -DBUILD_TESTING=ON -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded
cmake --build build/CI --config Release --parallel 2
cmake --install build/CI --config Release --component KawaiRuntime --prefix build/package
Compress-Archive -Path build/package/* -DestinationPath build/Kawai-windows-x64.zip
```

For a test build, download the `Kawai-windows-x64` artifact from a successful
Actions run. It contains the runtime ZIP and a SHA-256 checksum.

To publish, open **Releases → Draft a new release** on GitHub and select a tag
at a tested commit. Check **Set as a pre-release** for a preview such as
`v1.0.0-rc.1`. Leave it unchecked for a stable release such as `v1.0.0`.
When you publish [either release type](https://docs.github.com/en/actions/reference/workflows-and-actions/events-that-trigger-workflows#release),
the workflow rebuilds the tagged commit and attaches the ZIP and checksum
after the tests pass. Check the Actions run before announcing the release.
Normal pushes and manual runs do not create tags or publish releases.

## Running the host

`build/VS2022/Debug/Kawai.exe` runs a Windows message loop without opening a
window. Without arguments the service registry is empty. A plugin is
enabled explicitly with `--plugin Name`. Use `Kawai.exe --check` for an
empty startup and shutdown check. The following command also loads the
installed DLLs, compiles the plugin and checks its exports. It never starts
the desktop update loop.

```powershell
$check = Start-Process .\build\VS2022\Debug\Kawai.exe -ArgumentList '--check --plugin FocusBorder' -Wait -PassThru
$check.ExitCode
```

Use `Kawai.exe --stop` to signal an existing instance in the
same Windows session. A successful signal does not wait for shutdown to finish.

Exit code 0 means success, 1 means a startup or runtime error, and 2 means an
unknown argument. Errors go to debugger output and the log once initialized. A second
normal instance cannot acquire the same stop event.

## Host responsibilities

| Location | Responsibility |
| --- | --- |
| `Source/Entry` | The GUI subsystem entry point forwards the command line to the host. |
| `Source/Core` | Application startup, argument handling and shutdown. |
| `Source/Platform` | Win32 event ownership and message dispatch. |
| `Source/Service` | Internal service registration, dependency validation and lifecycle. |
| `Source/Plugin` | esbuild compilation, caching and QuickJS-NG bindings. |
| `Services`, `Plugins` | Native DLLs and managed plugins. |
| `SDK` | Native C ABI and TypeScript declarations. |

The executable and tests link the same C++20 `KawaiHost` library. No concrete
extension is linked into the host. The service types in `Source/Service` are
private to the host. The DLL adapter keeps C++ objects and exceptions inside their owning modules.

## Service lifecycle

The manager owns registered instances and runs on one host thread. Register
services before calling `initialize()`. Each service supplies a nonempty,
case-sensitive ID, an API version and its required providers. A requirement
for 1.2 accepts 1.2 or a newer 1.x minor version. All dependencies are required.

Validation rejects missing instances, duplicate IDs, repeated dependencies,
missing providers, incompatible versions and cycles before any callback runs.
Ready providers enter a FIFO in registration order. Initialization follows the
resolved order. Shutdown reverses it. A throwing initializer triggers rollback
including that service, so `shutdown()` must handle partial startup without
throwing. It must release resources while its providers are still available.
The manager retains registrations for a retry. Registering or starting again
during a lifecycle callback throws. A nested shutdown request has no effect.

## Verification

CTest uses pure dependency checks, recording services and a process-specific
Win32 event. The message loop test posts a quit message only to its own thread.
Tests that manipulate desktop state belong in an isolated Windows VM. Keep VM
automation in `Scripts/VM` and machine-specific data outside the repository.
See [Windows VM testing](../Scripts/VM/README.md) for the isolated Hyper-V workflow.

The host tests load a test bundle with fake services, check negative monitor
coordinates and DPI scaling, and exercise logging and script failures. The
following checks exercise the pure policy and the packaged host independently.

```powershell
node --test Tests/Unit/FocusBorder.test.cjs Tests/Unit/Tiling.test.cjs
.\Tests\Integration\Test-PluginPackage.ps1 -Bin .\build\VS2022\Debug
```

The package check uses a fresh directory under `build/PluginChecks`. It checks
cache reuse, corruption and invalidation, compile errors, API compatibility,
missing grants and a plugin that needs no services.

## Service and plugin contracts

The host reads only the selected plugin's **host-managed** grant file
`Services/<Name>.services` beside the executable. Install packages and DLLs
only from trusted sources. Write one required service per line as
`ServiceID major minor` in ASCII. A zero-byte file grants no services. IDs
use up to 64 ASCII letters, digits or underscores. The host checks the API
version against the named DLL and resolves declared native dependencies
before starting any service. Include required providers explicitly. Every
listed service is exposed to this plugin. Unlisted DLLs are ignored.

A service DLL exports `getKawaiService` as specified by the
[C SDK](../SDK/Native/KawaiService.h). ABI 1 uses synchronous host-thread
callbacks, a DLL-owned opaque instance and a table of methods. Each method
accepts up to 16 signed 32-bit integers and fills up to 16 named integer
fields. No fields maps to JS `null`. Errors throw in JS. The plugin context
is destroyed before services shut down. A service must release all callbacks
and resources in its destroy function. Restart the host to change native DLLs or grants.
Native DLLs run with the host's privileges.

Install a self-contained `Plugins/<Name>/<Name>.ts` or `.js` package. TypeScript
takes precedence. Use only relative imports within the package. esbuild
bundles for ES2020 without type checking. Kawai checks the package's file
names and contents, compiler version and flags before reusing the single
bundle at `%LOCALAPPDATA%\Kawai\Cache\<Name>.js`. A failed compilation stops
startup. A cache digest detects accidental corruption, not malicious changes.
Package files and generated bundles are limited to 8 MiB each including the
cache header. Dependencies outside the package are unsupported.

One plugin runs per process. The module exports a synchronous `update()`
function. It can use [kawai.services and kawai.log](../SDK/Managed/index.d.ts).
Service calls are allowed only during updates. The loop processes update
requests from the Window service and coalesces
bursts into one foreground sample per message batch. It keeps a 33 ms fallback
interval for missed notifications and plugins without an event source.
Uncaught errors stop the host and trigger
cleanup. QuickJS-NG has a 32 MiB heap limit, a 512 KiB stack limit and
cooperative JS execution deadlines of one second at startup and 100 ms per
update. These limits do not preempt native calls. No Node, std, os or FFI
bindings are installed. This setup does not provide a security sandbox.

[FocusBorder](../Plugins/FocusBorder/FocusBorder.ts) reads the DWM foreground
frame from Window, asks Display for the monitor with the largest overlap and
applies its DPI to the [border policy](../Plugins/FocusBorder/index.js).
Window installs out-of-context foreground, location and move-end hooks on
its first query, ignoring the host's own windows. The callbacks post an
internal update message so the host thread never reenters QuickJS. Overlay
reuses its ring on moves and rebuilds the region only for shape changes.

[settings.json](../Plugins/FocusBorder/settings.json) controls `enabled`,
`color` (#RRGGBB), `width` (1–12 DIPs) and `radius` (0–256 DIPs, default 10).
Use VM Watch to apply edits, or rebuild and start the scenario again.
The plugin converts both dimensions to physical pixels. Overlay 1.0 keeps
`showBorder` for square corners and adds `showRoundedBorder` with a final
nonnegative outer radius argument. The radius is limited to half the smaller
dimension. The inner radius is the outer radius minus the thickness, with a
minimum of zero. Both calls draw inside the supplied bounds without taking focus.
For restored windows the plugins expand those bounds by the rounded corner's
diagonal inset. This covers square corners without changing an app's window region.
Hidden, cloaked, minimized, tool, shell and non-maximized
fullscreen windows clear it. Use the [VM editor scenario](../Scripts/VM/README.md#highlight-the-focused-window)
to inspect rendering. The legacy standalone fixture is excluded from default builds.

## Desktop tiling and external markers

Use `Kawai.exe --plugin Tiling` in the [isolated VM](../Scripts/VM/README.md#desktop).
This plugin moves ordinary windows, including ones already open. It draws
its own focus ring. The host runs one selected plugin at a time.

Window and Overlay retain version 1.0 and ABI 1. The updated [managed
declarations](../SDK/Managed/index.d.ts) require matching service builds.
Calls run synchronously in `update()`. Expected placement and focus failures
return `{ok: 0}`. Invalid overlay requests throw.

- `Window.enumerateWindows()` replaces the front-to-back snapshot and
  returns its count. `readWindow(index)` returns a visible frame in physical
  screen pixels, pointer coordinates, move/size and foreground flags, an opaque
  ID and a system icon index. The `shift`, `ctrl` and `alt` flags are sampled
  during a foreground move/size operation only. Otherwise each is zero.
  The [Tiling settings](../Plugins/Tiling/settings.json) select the swap mode
  on the first active drag sample. The [VM checklist](../Scripts/VM/README.md#check-stack-visibility-and-swapping)
  covers focus changes, stack movement and modifier overrides.
  Invalid or disappeared entries return null.
  IDs expire on removal or service shutdown. Icon lookups use a background
  worker and [SHGetFileInfoW](https://learn.microsoft.com/en-us/windows/win32/api/shellapi/nf-shellapi-shgetfileinfow).
  An unavailable or pending icon has index -1.
- `Window.setFrame(id, left, top, right, bottom)` rechecks identity and
  eligibility, compensates for invisible resize margins and submits a
  [placement request](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setwindowpos).
  Tiling measures the resulting frames and adjusts splits for minimum sizes.
  The service attempts to restore still-managed windows on normal shutdown.
  `activateWindow(id)` requests foreground focus, subject to Windows policy.
- `Overlay.showItem` creates or updates a clickable topmost item by positive
  ID. Width and height are 1–512 physical pixels, radius 0–256, RGB 0x000000
  through 0xFFFFFF and opacity 1–255. Pass a Window icon index or -1 and
  an optional BMP fallback character code (0 for none). `takeClick()` consumes
  the most recent click or returns null. `removeItem(id)` releases the item.
  ID 0 clears all items. The service releases all remaining items on shutdown.

Use Node.js 22.18 or newer for the TypeScript policy tests.

## Live plugin updates

Use the [local settings preview](VSCode.md#try-settings-locally) to test a
configuration without changing package defaults. The VM runner and VS Code
Tiling test task also read these checkout-local copies. Regular CMake builds
and release packages never copy them.

The optional trailing `--watch` on `Kawai.exe --plugin Name` enables the
development reload protocol. It cannot be combined with `--check`.
The VM watcher publishes the complete source set before writing a fresh
32-character hexadecimal revision to `Reload.request` beside the executable.
Only use a trusted, writable deployment directory and a single writer.
The host polls every 150 ms and runs the existing cached esbuild compiler
on a worker. The active QuickJS context keeps updating on the host thread.
The host evaluates a new context with the same service bindings and tries its
first synchronous update. On success it swaps contexts and writes the
revision and `ok` to `Reload.status`. On error the previous context runs
again and the status contains a diagnostic. This protects the active JS
context. It cannot undo arbitrary native effects of a failing first call.
JS variables reset on success. Later uncaught frame errors still stop Kawai.

Run `.\Tests\Integration\Test-LiveDemo.ps1` after a Debug build to test this
path with a private zero-grant plugin. It requires no other local Kawai
instance in this session. The test replaces PowerShell Direct with a local
transport and intentionally produces two rejection warnings before recovery.

## Runtime logging

The host writes to the debugger and `%LOCALAPPDATA%\Kawai\Logs\Kawai.log`
with 2 MiB rotation and three backup files. The default is INFO. Set VERBOSE,
DEBUG, INFO, WARN or ERROR in the running user's PowerShell. Kawai rereads
the setting every second. VERBOSE maps to spdlog trace.

```powershell
$dir = "$env:LOCALAPPDATA\Kawai"
New-Item -ItemType Directory -Force $dir | Out-Null
Set-Content "$dir\LogLevel.txt" VERBOSE -Encoding Ascii
Get-Content "$dir\Logs\Kawai.log" -Tail 30 -Wait
```

## Formatting and analysis

Use the root `.clang-format` and `.clang-tidy` when checking changed C++ files.
Point clang-tidy at the matching MSVC headers and SDK. For a Ninja build from a
Visual Studio developer shell, configure with `-DCMAKE_EXPORT_COMPILE_COMMANDS=ON`
and pass the build directory to `clang-tidy -p`.
