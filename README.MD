# Kawai

[![Windows build and tests](https://github.com/fabyday/kawai/actions/workflows/windows.yml/badge.svg?branch=main)](https://github.com/fabyday/kawai/actions/workflows/windows.yml)

***kawai*** is an extensible, plugin-driven desktop enhancement platform for Windows 11 and beyond.

Designed with modularity, flexibility, and customization in mind, kawai aims to give users greater control over their desktop experience — from tiling window management and global hotkeys to taskbar customization, desktop automation, and beyond.

kawai provides a unified platform where developers and users can extend, customize, and redefine their Windows desktop experience through plugins and Services.

## TypeScript plugins

You can write plugins in TypeScript. See [FocusBorder](Plugins/FocusBorder/FocusBorder.ts)
for an example that draws a border around the active window.

## Development

- [Desktop architecture and layout model](Docs/Architecture.md)
- [Run and debug in VS Code](Docs/VSCode.md)
- [Build, test and develop plugins](Docs/Development.md)
- [Interactive VM scenarios and live reload](Scripts/VM/README.md)

## License

[MIT License](./LICENSE)
