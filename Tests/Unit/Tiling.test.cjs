const { test, before } = require("node:test");
const assert = require("node:assert/strict");
const options = { tiles: 3, gap: 12, radius: 10, color: "#24D8FF", indicator: "icons",
    size: 32, inactiveOpacity: 128, symbols: [] };
const display = { workLeft: -1920, workTop: -64, workRight: 0, workBottom: 1000, dpi: 144 };
let layout;
before(async () => {
    layout = await import("../../Plugins/Tiling/Layout.ts");
});

test("the configured Tiling rules exchange the intended windows", t => {
    const path = process.env.KAWAI_TEST_SETTINGS;
    const fs = require("node:fs");
    const settings = path && fs.existsSync(path)
        ? JSON.parse(fs.readFileSync(path, "utf8").replace(/^\uFEFF/, ""))
        : require("../../Plugins/Tiling/settings.json");
    const { swap } = layout.validateOptions(settings);
    const order = [1, 2, 3, 4];
    for (const modified of [false, true]) {
        const keys = { shift: 0, ctrl: 0, alt: 0, [swap.modifier]: Number(modified) };
        const mode = layout.resolveSwap(keys, swap);
        const tiles = layout.calculateTiles(display, order, [4, 1, 2, 3], options);
        layout.swapAt(tiles, 4, tiles[1].left, tiles[1].top, mode);
        const result = tiles.map(tile => tile.ids);
        const expected = modified ? swap.modified : swap.default;
        assert.deepEqual(result, expected === "stack" ? [[2], [1, 4], [3]] : [[1, 2], [4], [3]]);
        t.diagnostic(`${modified ? swap.modifier + " + " : ""}drag (window 4 onto tile 2) -> ${mode} ${JSON.stringify(result)}`);
    }
});

test("focus selects the front page without reordering stable slots", () => {
    const zOrder = [4, 2, 3, 1, 5];
    const before = layout.calculateTiles(display, [1, 2, 3, 4, 6], [1, 2, 3, 4, 6], options);
    const { order } = layout.reconcile(before, zOrder);
    assert.deepEqual(order, [1, 2, 3, 4, 5]);
    const [stack, upper, lower] = layout.calculateTiles(display, order, zOrder, options);
    assert.deepEqual(stack.ids, [1, 4, 5]);
    assert.equal(stack.front, 4);
    assert.equal(upper.left - stack.right, 18);
    assert.equal(lower.top - upper.bottom, 18);
    assert.equal(stack.bottom, lower.bottom);
});

test("a title bar drop swaps only the two visible pages", () => {
    const order = [1, 2, 3, 4];
    const tiles = layout.calculateTiles(display, order, [4, 1, 2, 3], options);
    const [stack, upper] = tiles;
    assert.equal(layout.swapAt(tiles, 4, stack.right, stack.top, "window"), false);
    assert.deepEqual(layout.reconcile(tiles, order).order, [1, 2, 3, 4]);
    assert.ok(layout.swapAt(tiles, 4, upper.left, upper.top, "window"));
    assert.deepEqual(layout.reconcile(tiles, order).order, [1, 4, 3, 2]);
    assert.deepEqual(stack.ids, [1, 2]);
    assert.deepEqual(upper.ids, [4]);
});

test("whole stacks and external markers move to either side tile and back", () => {
    const order = [1, 2, 3, 4, 5];
    const zOrder = [4, 2, 1, 3, 5];
    for (const slot of [1, 2]) {
        for (const indicator of ["lines", "icons"]) {
            const style = { ...options, indicator };
            const tiles = layout.calculateTiles(display, order, zOrder, style);
            const target = tiles[slot];
            assert.ok(layout.swapAt(tiles, 4, target.left, target.top, "stack"));
            const moved = layout.reconcile(tiles, zOrder);
            assert.equal(moved.stackSlot, slot);
            const next = layout.calculateTiles(display, moved.order, zOrder, style, new Map(), slot);
            assert.deepEqual(next[0].ids, [order[slot]]);
            assert.deepEqual(next[slot].ids, [1, 4, 5]);
            const markers = layout.getMarkers(next[slot], display, style);
            assert.equal(markers[1].opacity, 255);
            for (const marker of markers) {
                assert.ok(marker.x > next[0].right && marker.x + marker.width < next[slot].left);
                assert.ok(marker.y >= next[slot].top && marker.y + marker.height <= next[slot].bottom);
            }
            assert.ok(layout.swapAt(next, order[slot], next[slot].left, next[slot].top, "stack"));
            assert.deepEqual(layout.reconcile(next, zOrder), { order, stackSlot: 0 });
        }
    }
});

test("a moved stack survives close, focus and new windows without losing its members", () => {
    const ids = [2, 1, 3, 4, 5];
    const tiles = layout.calculateTiles(display, ids, ids, options, new Map(), 1);
    const current = [5, 4, 2, 3, 6];
    const state = layout.reconcile(tiles, current);
    const next = layout.calculateTiles(display, state.order, current, options, new Map(), state.stackSlot);
    assert.deepEqual(next.map(t => t.ids), [[2], [4, 5, 6], [3]]);
    assert.equal(next[1].front, 5);
    assert.equal(layout.swapAt(next, 5, next[1].left, next[1].top, "stack"), false);
    assert.equal(layout.swapAt(next, 99, next[0].left, next[0].top, "stack"), false);
});

test("settings select swap policy, including alternative modifiers and reversed behavior", () => {
    const normal = { shift: 0, ctrl: 0, alt: 0 };
    assert.equal(layout.resolveSwap(normal), "stack");
    assert.equal(layout.resolveSwap({ ...normal, shift: 1 }), "window");
    for (const modifier of ["shift", "ctrl", "alt"]) {
        const swap = { default: "window", modifier, modified: "stack" };
        const rule = layout.validateOptions({ ...options, swap }).swap;
        assert.equal(layout.resolveSwap(normal, rule), "window");
        assert.equal(layout.resolveSwap({ ...normal, [modifier]: 1 }, rule), "stack");
        for (const invalid of [{ modifier: "win" }, { modified: "bad" }, { default: null }, { typo: 1 }]) {
            assert.throws(() => layout.validateOptions({ ...options, swap: { ...swap, ...invalid } }));
        }
    }
    assert.throws(() => layout.validateOptions({ ...options, swap: null }));
});

test("markers remain outside the frame and follow the selected app in both modes", () => {
    for (const indicator of ["icons", "lines"]) {
        const style = { ...options, indicator, symbols: ["★"] };
        const [stack] = layout.calculateTiles(display, [1, 2, 3, 4], [4, 1, 2, 3], style);
        const [first, second] = layout.getMarkers(stack, display, style);
        assert.ok(first.x >= display.workLeft && first.x + first.width < stack.left);
        assert.ok(first.y + first.height <= second.y);
        assert.equal(second.opacity, 255);
        assert.equal(first.opacity, options.inactiveOpacity);
        assert.equal(first.symbol, indicator === "icons" ? "★" : undefined);
        assert.equal(first.width === first.height, indicator === "icons");
    }
});

test("closing a stack reclaims its gutter and small displays collapse to a single tile", () => {
    const [one] = layout.calculateTiles(display, [2], [2], options);
    assert.equal(one.left, display.workLeft + 18);
    assert.deepEqual(layout.getMarkers(one, display, options), []);
    const small = layout.calculateTiles({ ...display, workLeft: -520 }, [1, 2], [1, 2], options);
    assert.equal(small.length, 1);
    assert.deepEqual(small[0].ids, [1, 2]);
    assert.throws(() => layout.validateOptions({ ...options, size: 0 }));
    assert.throws(() => layout.validateOptions({ ...options, raduis: 12 }));
    assert.throws(() => layout.validateOptions({ ...options, indicator: "bad" }));
    assert.throws(() => layout.validateOptions({ ...options, symbols: ["two"] }));
});

test("a constrained app stays inside the work area after a delayed size correction", () => {
    const work = { workLeft: 0, workTop: 0, workRight: 1366, workBottom: 720, dpi: 96 };
    const order = [1, 2, 3, 4, 5];
    const requested = layout.calculateTiles(work, order, order, options)[2];
    const minimum = layout.measureMinimum({ ...requested, right: 1401, bottom: 859 }, requested);
    assert.deepEqual(minimum, { width: 690, height: 493 });
    const limits = new Map([[3, minimum]]);
    const [stack, upper, lower] = layout.calculateTiles(work, order, order, options, limits);
    assert.equal(lower.right - lower.left, minimum.width);
    assert.equal(lower.bottom - lower.top, minimum.height);
    assert.equal(upper.bottom + options.gap, lower.top);
    assert.equal(stack.right + options.gap, lower.left);
    limits.set(2, { width: 300, height: 350 });
    assert.equal(layout.calculateTiles(work, order, order, options, limits).length, 2);
});

test("the plugin maps marker clicks to window IDs and pauses placement while dragging", async t => {
    const windows = [1, 2, 3, 4].map(id => ({ id, icon: id, left: 0, top: 0, right: 800, bottom: 600 }));
    const markers = new Set();
    let click;
    let activated;
    let placements = 0;
    let now = 1000;
    t.mock.method(Date, "now", () => now);
    t.after(() => { delete global.kawai; });
    global.kawai = {
        log: { info() {}, debug() {} },
        services: {
            Window: {
                getForeground: () => null,
                enumerateWindows: () => ({ count: windows.length }),
                readWindow: i => windows[i],
                activateWindow(id) { activated = id; return { ok: 1 }; },
                setFrame() { placements++; return { ok: 1 }; }
            },
            Display: { findDisplay: () => display },
            Overlay: {
                showRoundedBorder() {}, hideBorder() {},
                showItem(id) { markers.add(id); },
                removeItem(id) { markers.delete(id); },
                takeClick() { const item = click; click = null; return item; }
            }
        }
    };
    const { update } = await import("../../Plugins/Tiling/Tiling.ts");
    update();
    assert.ok(markers.has(4));
    assert.equal(placements, 4);
    click = { id: 4 };
    Object.assign(windows[3], { moving: 1, active: 1 });
    update();
    assert.equal(activated, 4);
    assert.equal(placements, 4);
    windows.pop();
    now += 150;
    update();
    assert.ok(!markers.has(4));
});

for (const modifier of [false, true]) {
    test(`focus loss preserves markers and a ${modifier ? "Shift" : "plain"} drag keeps its initial policy`, async t => {
        const saved = await import("../../Plugins/Tiling/settings.json", { with: { type: "json" } });
        const original = { ...saved.default };
        Object.assign(saved.default, options, {
            swap: { default: "stack", modifier: "shift", modified: "window" }
        });
        t.after(() => {
            delete global.kawai;
            delete saved.default.swap;
            Object.assign(saved.default, original);
        });
        const windows = [1, 2, 3, 4].map(id => ({
            id, icon: id, left: 0, top: 0, right: 800, bottom: 600, active: 0, moving: 0, shift: 0
        }));
        const markers = new Map();
        const removed = [];
        let foreground = null;
        let now = 0;
        t.mock.method(Date, "now", () => now);
        global.kawai = {
            log: { info() {}, debug() {} },
            services: {
                Window: {
                    getForeground: () => foreground,
                    enumerateWindows: () => ({ count: windows.length }),
                    readWindow: i => windows[i],
                    activateWindow() { return { ok: 1 }; },
                    setFrame(id, left, top, right, bottom) {
                        Object.assign(windows.find(w => w.id === id), { left, top, right, bottom });
                        return { ok: 1 };
                    }
                },
                Display: { findDisplay: () => display },
                Overlay: {
                    showRoundedBorder() {}, hideBorder() {},
                    showItem(id, x, y) { markers.set(id, { x, y }); },
                    removeItem(id) { if (id) removed.push(id); markers.delete(id); },
                    takeClick() { return null; }
                }
            }
        };
        const { update } = await import("../../Plugins/Tiling/Tiling.ts?shift=" + modifier);
        const tick = () => { now += 100; update(); };
        tick();
        const [first, upper, , dragged] = windows;
        const oldMarkers = [...markers];
        assert.equal(oldMarkers.length, 2);
        foreground = { left: -1920, top: -64, right: 0, bottom: 1000, maximized: 1 };
        tick();
        foreground = null;
        tick();
        assert.deepEqual([...markers], oldMarkers);
        assert.deepEqual(removed, []);
        Object.assign(dragged, { active: 1, moving: 1, shift: Number(modifier) });
        tick();
        Object.assign(dragged, { shift: 0, x: upper.left + 10, y: upper.top + 10 });
        tick();
        dragged.moving = 0;
        tick();
        tick();
        assert.ok(dragged.left > upper.left);
        if (modifier) {
            assert.equal(first.left, upper.left);
            assert.deepEqual([...markers.keys()], [1, 2]);
        } else {
            assert.equal(first.left, dragged.left);
            assert.ok(markers.get(1).x > upper.right);
            assert.deepEqual([...markers.keys()], [1, 4]);
        }
    });
}
