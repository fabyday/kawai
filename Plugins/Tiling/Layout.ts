/// <reference path="../../SDK/Managed/index.d.ts" />

export type SwapMode = "window" | "stack";
type Modifier = "shift" | "ctrl" | "alt";
interface SwapRule {
    default: SwapMode;
    modifier: Modifier;
    modified: SwapMode;
}
const DEFAULT_SWAP: SwapRule = { default: "stack", modifier: "shift", modified: "window" };

export function resolveSwap(keys: Pick<KawaiWindow, Modifier>, rule = DEFAULT_SWAP) {
    return keys[rule.modifier] ? rule.modified : rule.default;
}

export interface Options {
    tiles: number;
    gap: number;
    radius: number;
    color: string;
    indicator: string;
    size: number;
    inactiveOpacity: number;
    symbols: string[];
    swap?: { default: string; modifier: string; modified: string };
}

export function validateOptions(options: Options) {
    const known = ["tiles", "gap", "radius", "color", "indicator", "size", "inactiveOpacity", "symbols", "swap"];
    if (!options || typeof options !== "object" || Array.isArray(options) ||
        Object.keys(options).some(key => !known.includes(key))) {
        throw new Error("Expected a Tiling settings object with known properties");
    }
    const integer = (n: number, min: number, max: number) =>
        Number.isInteger(n) && n >= min && n <= max;
    if (!integer(options.tiles, 1, 3) || !integer(options.gap, 6, 64) ||
        !integer(options.size, 16, 64) || !integer(options.inactiveOpacity, 1, 255) ||
        !integer(options.radius, 0, 64) || typeof options.color !== "string" ||
        !/^#[0-9a-fA-F]{6}$/.test(options.color) ||
        !["icons", "lines"].includes(options.indicator) ||
        !Array.isArray(options.symbols) || options.symbols.some(s =>
            typeof s !== "string" || s.length !== 1 || /[\u0000-\u001f\ud800-\udfff]/.test(s))) {
        throw new Error("Invalid Tiling settings");
    }
    const swap = options.swap === undefined ? DEFAULT_SWAP : options.swap;
    if (!swap || !["window", "stack"].includes(swap.default) ||
        !["window", "stack"].includes(swap.modified) ||
        !["shift", "ctrl", "alt"].includes(swap.modifier) ||
        Object.keys(swap).some(key => !["default", "modifier", "modified"].includes(key))) {
        throw new Error("Invalid Tiling swap rule");
    }
    return { ...options, swap: swap as SwapRule };
}

export interface Tile extends KawaiRect {
    ids: number[];
    front: number;
}

export interface Minimum {
    width: number;
    height: number;
}

// Infer constraints only after the requested move has settled at its target origin.
export function measureMinimum(frame: KawaiRect, requested: KawaiRect, previous?: Minimum): Minimum {
    const minimum = previous ?? { width: 0, height: 0 };
    if (frame.left !== requested.left || frame.top !== requested.top) return minimum;
    return {
        width: frame.right > requested.right ? frame.right - frame.left : minimum.width,
        height: frame.bottom > requested.bottom ? frame.bottom - frame.top : minimum.height
    };
}

// Keep insertion order stable across foreground and z-order changes.
export function reconcile(previous: Tile[], current: number[]) {
    const alive = new Set(current);
    const groups = previous.map(tile => tile.ids.filter(id => alive.delete(id)));
    const stack = groups.find(group => group.length > 1);
    // Fill a vacant tile before changing the position of any surviving tile.
    for (const group of groups) {
        if (group.length) continue;
        const next = alive.values().next();
        if (!next.done) {
            group.push(next.value);
            alive.delete(next.value);
        } else if (stack && stack.length > 1) {
            group.push(stack.pop()!);
        }
    }
    const occupied = groups.filter(group => group.length);
    const stackSlot = Math.max(0, occupied.findIndex(group => group.length > 1));
    const order = occupied.map(group => group[0]);
    if (stack) order.push(...stack.slice(1));
    order.push(...alive);
    return { order, stackSlot };
}

export function calculateTiles(display: KawaiDisplay, order: number[], zOrder: number[],
                               options: Options, limits = new Map<number, Minimum>(), stackSlot = 0): Tile[] {
    if (!order.length) return [];
    const scale = display.dpi / 96;
    const gap = Math.round(Math.max(options.gap, options.radius * 0.6 + 2) * scale);
    const top = display.workTop + gap;
    const right = display.workRight - gap;
    const bottom = display.workBottom - gap;
    let left = display.workLeft + gap;
    let count = Math.min(order.length, options.tiles);
    if (bottom - top < 420 * scale) count = Math.min(count, 2);
    if (right - left < 680 * scale) count = 1;
    const slot = Math.min(stackSlot, count - 1);
    const groups = order.slice(0, count).map(id => [id]);
    groups[slot].push(...order.slice(count));
    const gutter = groups[slot].length > 1
        ? Math.round((options.indicator === "icons" ? options.size : 6) * scale) + gap : 0;
    if (slot === 0) left += gutter;
    const divider = gap + (slot === 0 ? 0 : gutter);
    if (right <= left || bottom <= top) return [];
    const minimum = (index: number, dimension: keyof Minimum) =>
        Math.max(1, ...(groups[index] ?? []).map(id => limits.get(id)?.[dimension] ?? 0));
    const minLeft = minimum(0, "width");
    const minRight = Math.max(minimum(1, "width"), minimum(2, "width"));
    const minTop = minimum(1, "height");
    const minBottom = minimum(2, "height");
    if (count > 1 && minLeft + minRight + divider > right - left) {
        return calculateTiles(display, order, zOrder, { ...options, tiles: 1 }, limits, slot);
    }
    if (count === 3 && minTop + minBottom + gap > bottom - top) {
        return calculateTiles(display, order, zOrder, { ...options, tiles: 2 }, limits, slot);
    }
    const midX = Math.max(left + minLeft, Math.min(right - minRight - divider,
        Math.floor((left + right - divider) / 2)));
    const midY = Math.max(top + minTop, Math.min(bottom - minBottom - gap,
        Math.floor((top + bottom - gap) / 2)));
    return groups.map((ids, index) => ({
        left: index === 0 ? left : midX + divider,
        top: index === 2 ? midY + gap : top,
        right: index === 0 && count > 1 ? midX : right,
        bottom: index === 1 && count === 3 ? midY : bottom,
        ids, front: zOrder.find(id => ids.includes(id)) ?? ids[0]
    }));
}

export function swapAt(tiles: Tile[], id: number, x: number, y: number, mode: SwapMode) {
    const source = tiles.find(t => t.ids.includes(id));
    const target = tiles.find(t => x >= t.left && x < t.right && y >= t.top && y < t.bottom);
    if (!source || !target || source === target) return false;
    if (mode === "stack") {
        [source.ids, target.ids] = [target.ids, source.ids];
    } else {
        source.ids[source.ids.indexOf(id)] = target.front;
        target.ids[target.ids.indexOf(target.front)] = id;
    }
    [source.front, target.front] = [target.front, id];
    return true;
}

export function getMarkers(tile: Tile, display: KawaiDisplay, options: Options) {
    const icons = options.indicator === "icons";
    const scale = display.dpi / 96;
    const height = Math.min(Math.round(options.size * scale),
                            Math.floor((tile.bottom - tile.top) / tile.ids.length));
    if (tile.ids.length < 2 || height < 1) return [];
    const gap = Math.min(Math.round(4 * scale),
                         Math.floor((tile.bottom - tile.top) / tile.ids.length) - height);
    const width = icons ? height : Math.max(1, Math.round(5 * scale));
    const x = tile.left - width - Math.round(options.gap * scale);
    return tile.ids.map((id, i) => ({
        id, x, y: tile.top + i * (height + gap), width, height,
        radius: icons ? Math.round(height / 4) : Math.ceil(width / 2),
        opacity: tile.front === id ? 255 : options.inactiveOpacity,
        symbol: icons ? options.symbols[i] : undefined
    }));
}
