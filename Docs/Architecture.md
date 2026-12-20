# Desktop behavior and test boundaries

Kawai is a Windows desktop extension host. A service exposes capabilities.
A plugin decides when to use them. A scenario supplies a repeatable desktop
for observing those decisions. The host can start with an empty registry.

## Running system

```mermaid
flowchart LR
    Code[VS Code] -->|build and deploy| Runner[Host PowerShell]
    Runner -->|PowerShell Direct| Session[Guest scenario]
    Session --> App[Kawai.exe]
    Session --> Fixture[Window Lab or TXT editor]
    App --> Loader[Native service manager]
    App --> Runtime[QuickJS-NG]
    Runtime --> Policy[FocusBorder.ts]
    Loader --> W[Window.dll]
    Loader --> D[Display.dll]
    Loader --> O[Overlay.dll]
    Policy -->|foreground snapshot| W
    Policy -->|monitor and DPI| D
    Policy -->|show or hide| O
    Runner -->|source revisions| Runtime
```

The executable owns application startup, the stop event and message loop.
The service manager validates declared dependencies before starting DLLs.
The plugin runtime exposes methods from granted service descriptors. The
host has no compile-time dependency on FocusBorder or its three providers.
The main thread owns JS execution, window operations and service teardown.
The live compiler may run on a worker. See [runtime contracts](Development.md#service-and-plugin-contracts).

## Logical layout and native placement

The [Window Lab scenario](../Tests/Fixtures/WindowLab/Layout.cpp) models
three named slots. A horizontal split creates two columns. The second
column holds a vertical split. Each leaf maps to a stable fixture slot,
not a process ID. The layout function accepts a work area in physical
pixels and returns three half-open rectangles. It reserves the outer
margin and each gap once. Midpoint rounding sends the extra pixel to
the second child. Negative work-area origins are supported.

```text
MainLeft                            MainRight
+-----------------+--------------+  +--------------+-----------------+
|                 | B  Fixed     |  | B  Fixed     |                 |
| A  Resizable    +--------------+  +--------------+ A  Resizable    |
|                 | C  Frameless |  | C  Frameless |                 |
+-----------------+--------------+  +--------------+-----------------+
```

Press **L** in the guest to switch trees and **R** to replay the tour.
Only the fixture's Windows adapter maps slots to owned windows. The
[layout test](../Tests/Unit/LayoutTests.cpp) runs without a Windows
desktop. This is a test of the layout model, not a system-wide tiler.

A future layout service can accept a logical tree and compute placements
for arbitrary window identities. A tiling plugin would choose insertion,
balancing and removal rules. A window service would resolve transient
handles immediately before applying placements. A stack indicator could
consume the same tree independently. Those APIs are not part of SDK 1.0.

## Desktop UI and settings

Today Overlay owns the click-through ring, Window observes focus and
Display supplies monitor bounds, work areas and DPI. FocusBorder chooses
eligibility, color, thickness and radius. The plugin's
[settings schema](../Plugins/FocusBorder/settings.schema.json) drives
VS Code completion. The plugin also validates values on load. Settings are
read from the trusted package. Only the demo watcher publishes changes
into a running guest.

For additional desktop surfaces, keep rendering, hit testing, monitor
scaling and resource cleanup in shared capabilities. Keep content and
visibility in optional plugins. A bar or dock needs a coordinated reservation
of work area per display. A switcher or launcher needs focus and input
ownership. A separate settings client could render extension schemas without
linking the concrete plugins. These are proposed boundaries. No UI toolkit,
system taskbar replacement or additional service contract is selected here.

## Recovery and verification

- The live host keeps the active JS context until a candidate loads and
  runs its first frame. A rejected revision is logged. External effects
  cannot be rolled back automatically.
- Stopping the demo tears down the plugin before the service instances.
  The overlay is destroyed and hooks are removed. Window Lab observes
  the host process handle and exits when it is signaled. Other guest
  applications stay open.
- Native changes require a new process. A host crash requires an explicit
  scenario restart. A checkpoint reset discards guest changes and is
  reserved for the [isolated test workflow](../Scripts/VM/README.md#test-and-recover).
- [VS Code debugging](VSCode.md) covers mock frames, pure layout,
  reload handling and the host-side PowerShell driver. Use
  [interactive scenarios](../Scripts/VM/README.md#interactive-scenarios)
  for actual focus, input, resizing and DPI behavior.
