/// <reference path="../../SDK/Managed/index.d.ts" />
import { createFocusBorder } from "./index.js";
import settings from "./settings.json";

const { Window: windows, Display: displays, Overlay: overlay } = kawai.services;
if (!windows || !displays || !overlay) {
    throw new Error("FocusBorder requires Window, Display and Overlay");
}
if (typeof overlay.showRoundedBorder !== "function") {
    throw new Error("FocusBorder requires an Overlay build with showRoundedBorder");
}
const resolveBorder = createFocusBorder(settings);
kawai.log.debug("FocusBorder initialized");

function getStyle(window: KawaiForeground) {
    const { left, top, right, bottom } = window;
    const display = displays!.findDisplay(left, top, right, bottom);
    if (!display) return null;
    const fullscreen = !window.maximized && left <= display.left && top <= display.top &&
        right >= display.right && bottom >= display.bottom;
    const style = resolveBorder({ ...window, fullscreen });
    if (!style) return null;
    const pixels = Math.max(1, Math.round(style.width * display.dpi / 96));
    if (right - left <= 2 * pixels || bottom - top <= 2 * pixels) return null;
    const radius = Math.round(style.radius * display.dpi / 96);
    return { pixels, rgb: parseInt(style.color.slice(1), 16), radius };
}

export function update(): void {
    const window = windows!.getForeground();
    const style = window && getStyle(window);
    if (!window || !style) {
        overlay!.hideBorder();
        return;
    }
    overlay!.showRoundedBorder(window.left, window.top, window.right, window.bottom,
                               style.pixels, style.rgb, style.radius);
}
