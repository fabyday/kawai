const test = require("node:test");
const assert = require("node:assert/strict");
const { createFocusBorder } = require("../../Plugins/FocusBorder/index.js");

test("a focus change clears the previous border and restores the configured style", () => {
    const options = { color: "#Ab12Cd", width: 5, radius: 16 };
    const resolve = createFocusBorder(options);
    const active = { visible: true };
    assert.deepEqual(resolve(active), options);
    assert.equal(resolve(null), null);
    assert.equal(resolve({ visible: false }), null);
    for (const flag of ["minimized", "cloaked", "shell", "tool", "fullscreen"]) {
        assert.equal(resolve({ ...active, [flag]: true }), null, flag);
        assert.deepEqual(resolve(active), options);
    }
});

test("default style is immutable and a disabled instance has no border", () => {
    const active = { visible: true };
    const style = createFocusBorder()(active);
    assert.deepEqual(style, { color: "#24D8FF", width: 3, radius: 10 });
    assert.ok(Object.isFrozen(style));
    assert.equal(createFocusBorder({ enabled: false })(active), null);
});

test("reject invalid styling before showing an overlay", () => {
    for (const radius of [-1, 257, 1.5, "10", NaN, null]) {
        assert.throws(() => createFocusBorder({ radius }), RangeError);
    }
    for (const width of [0, -1, 1.5, 13, "3", NaN]) {
        assert.throws(() => createFocusBorder({ width }), RangeError);
    }
    for (const color of ["#abc", "123456", "#zzzzzz", null]) {
        assert.throws(() => createFocusBorder({ color }), TypeError);
    }
    assert.throws(() => createFocusBorder({ enabled: "false" }), TypeError);
    assert.throws(() => createFocusBorder({ raduis: 12 }), TypeError);
    assert.throws(() => createFocusBorder([]), TypeError);
});

test("zero radius keeps square corners", () => {
    assert.equal(createFocusBorder({ radius: 0 })({ visible: true }).radius, 0);
});
