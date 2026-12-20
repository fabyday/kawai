# Kawai

[![Windows build and tests](https://github.com/fabyday/kawai/actions/workflows/windows.yml/badge.svg?branch=main)](https://github.com/fabyday/kawai/actions/workflows/windows.yml)

Kawai lets you customize your Windows 11 desktop with JavaScript and TypeScript plugins.
Native services give plugins access to windows, displays, and overlays.

The included **FocusBorder** plugin outlines the active window. You can change the
border color, width, and corner radius in [settings.json](Plugins/FocusBorder/settings.json).

## Try FocusBorder

Download `Kawai-windows-x64.zip` from [Releases](https://github.com/fabyday/kawai/releases)
or the latest successful [Windows build](https://github.com/fabyday/kawai/actions/workflows/windows.yml).
Extract the ZIP and open PowerShell in the folder containing `Kawai.exe`.

```powershell
.\Kawai.exe --plugin FocusBorder
```

Switch windows to see the border follow the focus. Run `.\Kawai.exe --stop` to exit.

## Development

- [Desktop architecture and layout model](Docs/Architecture.md)
- [Run and debug in VS Code](Docs/VSCode.md)
- [Build, test and develop plugins](Docs/Development.md)
- [Interactive VM scenarios and live reload](Scripts/VM/README.md)

## License

[MIT License](./LICENSE)
