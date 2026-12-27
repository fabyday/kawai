/// <reference path="../../SDK/Managed/index.d.ts" />
import { calculateTiles, getMarkers, measureMinimum, reconcile, resolveSwap, swapAt, validateOptions } from "./Layout.ts";
import type { Minimum, SwapMode, Tile } from "./Layout.ts";
import settings from "./settings.json" with { type: "json" };

const { Window: windows, Display: displays, Overlay: overlay } = kawai.services;
if (!windows?.enumerateWindows || !windows.readWindow || !windows.setFrame ||
    !windows.activateWindow || !displays?.findDisplay || !overlay?.showItem ||
    !overlay.takeClick || !overlay.removeItem || !overlay.showRoundedBorder || !overlay.hideBorder) {
    throw new Error("Tiling requires updated Window, Display and Overlay services");
}
const options = validateOptions(settings);
const color = parseInt(options.color.slice(1), 16);
const layouts = new Map<string, Tile[]>();
const pending = new Map<number, { frame: KawaiRect; since: number }>();
const limits = new Map<number, Minimum>();
let items = new Set<number>();
let drag: { id: number; mode: SwapMode } | undefined;
let nextScan = 0;
let first = true;
let lastReport = "";
let reportAt = 0;

function getDisplay(rect: KawaiRect) {
    return displays!.findDisplay(rect.left, rect.top, rect.right, rect.bottom);
}

function highlight(window: KawaiForeground | null) {
    if (window && !window.minimized && !window.cloaked && !window.tool && !window.shell &&
        !window.maximized) {
        const display = getDisplay(window);
        if (display && (window.left > display.left || window.right < display.right ||
                        window.top > display.top || window.bottom < display.bottom)) {
            const radius = Math.round(options.radius * display.dpi / 96);
            const pad = Math.ceil(radius * (1 - Math.SQRT1_2));
            const width = Math.round(3 * display.dpi / 96);
            if (window.right - window.left > 2 * width && window.bottom - window.top > 2 * width) {
                overlay!.showRoundedBorder(window.left - pad, window.top - pad,
                    window.right + pad, window.bottom + pad, width, color, radius);
                return;
            }
        }
    }
    overlay!.hideBorder();
}

interface Group {
    display: KawaiDisplay;
    windows: KawaiWindow[];
}

function scanDesktop() {
    const groups = new Map<string, Group>();
    const count = windows!.enumerateWindows().count;
    for (let i = 0; i < count; i++) {
        const window = windows!.readWindow(i);
        // Keep the last complete layout if a window disappears mid-enumeration.
        if (!window) return null;
        if (window.moving && window.active) {
            if (drag?.id !== window.id) {
                drag = { id: window.id, mode: resolveSwap(window, options.swap) };
            }
            return null;
        }
        const display = getDisplay(window);
        if (!display) continue;
        const key = display.left + "," + display.top;
        if (!groups.has(key)) groups.set(key, { display, windows: [] });
        groups.get(key)!.windows.push(window);
    }
    return groups;
}

function arrangeGroup(key: string, group: Group, shown: Set<number>) {
    const { display, windows: list } = group;
    const now = Date.now();
    for (const window of list) {
        const request = pending.get(window.id);
        if (!request || now - request.since < 300) continue;
        if (window.id !== drag?.id) {
            limits.set(window.id, measureMinimum(window, request.frame, limits.get(window.id)));
        }
        pending.delete(window.id);
    }
    const ids = list.map(window => window.id);
    const previous = layouts.get(key) ?? [];
    if (drag) {
        const released = list.find(w => w.id === drag?.id);
        if (released && swapAt(previous, released.id, released.x, released.y, drag.mode)) {
            kawai.log.info("Tiling swap=" + drag.mode);
        }
    }
    const { order, stackSlot } = reconcile(previous, ids);
    const tiles = calculateTiles(display, order, ids, options, limits, stackSlot);
    layouts.set(key, tiles);
    let placed = 0;
    for (const tile of tiles) {
        for (const id of tile.ids) {
            const w = list.find(candidate => candidate.id === id)!;
            if (w.left !== tile.left || w.top !== tile.top || w.right !== tile.right ||
                w.bottom !== tile.bottom) {
                if (windows!.setFrame(id, tile.left, tile.top, tile.right, tile.bottom).ok) {
                    pending.set(id, { frame: tile, since: now });
                }
            } else {
                pending.delete(id);
                placed++;
            }
        }
        // Marker lifetime follows membership, even while another app covers this display.
        for (const marker of getMarkers(tile, display, options)) {
            const { id, x, y, width, height, radius, opacity, symbol } = marker;
            const w = list.find(candidate => candidate.id === id)!;
            const icons = options.indicator === "icons";
            const icon = icons && !symbol ? w.icon : -1;
            const glyph = icons ? symbol?.charCodeAt(0) ?? 65 + tile.ids.indexOf(id) % 26 : 0;
            overlay!.showItem(id, x, y, width, height, radius,
                tile.front === id ? 0xF4F7FC : 0x363D49, opacity, icon, glyph);
            shown.add(id);
        }
    }
    return placed;
}

export function update(): void {
    if (first) {
        overlay!.removeItem(0);
        first = false;
    }
    const clicked = overlay!.takeClick();
    if (clicked && items.has(clicked.id)) {
        if (!windows!.activateWindow(clicked.id).ok) kawai.log.debug("Activation declined");
        nextScan = 0;
    }
    const foreground = windows!.getForeground();
    highlight(foreground);
    const now = Date.now();
    if (!drag && now < nextScan) return;
    const groups = scanDesktop();
    if (!groups) return;
    nextScan = now + 75;
    const shown = new Set<number>();
    for (const key of layouts.keys()) if (!groups.has(key)) layouts.delete(key);
    let placed = 0;
    for (const [key, group] of groups) placed += arrangeGroup(key, group, shown);
    drag = undefined;
    for (const id of items) if (!shown.has(id)) overlay!.removeItem(id);
    const all = [...groups.values()].flatMap(group => group.windows);
    const alive = new Set(all.map(window => window.id));
    for (const id of limits.keys()) if (!alive.has(id)) limits.delete(id);
    for (const id of pending.keys()) if (!alive.has(id)) pending.delete(id);
    const icons = all.filter(w => shown.has(w.id) && w.icon >= 0).length;
    const report = "Tiling windows=" + all.length + " placed=" + placed +
        " markers=" + shown.size + " iconsAvailable=" + icons + " mode=" + options.indicator;
    if (report !== lastReport && now >= reportAt) {
        kawai.log.info(report);
        lastReport = report;
        reportAt = now + 1000;
    }
    items = shown;
}
