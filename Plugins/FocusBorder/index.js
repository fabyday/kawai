"use strict";

// Private policy for the foreground window. A null result clears the previous
// decoration. The caller owns the overlay and follows the current window bounds.
function createFocusBorder(options = {}) {
    if (!options || typeof options !== "object" || Array.isArray(options) ||
        Object.keys(options).some(key => !["color", "width", "radius", "enabled"].includes(key))) {
        throw new TypeError("Expected a FocusBorder settings object with known properties");
    }
    const color = options.color === undefined ? "#24D8FF" : options.color;
    const width = options.width === undefined ? 3 : options.width;
    const radius = options.radius === undefined ? 10 : options.radius;
    const enabled = options.enabled === undefined ? true : options.enabled;

    if (typeof color !== "string" || !/^#[0-9a-fA-F]{6}$/.test(color)) {
        throw new TypeError("color must be #RRGGBB");
    }
    if (!Number.isInteger(width) || width < 1 || width > 12) {
        throw new RangeError("width must be an integer from 1 to 12 DIPs");
    }
    if (!Number.isInteger(radius) || radius < 0 || radius > 256) {
        throw new RangeError("radius must be an integer from 0 to 256 DIPs");
    }
    if (typeof enabled !== "boolean") {
        throw new TypeError("enabled must be a boolean");
    }

    const style = Object.freeze({ color, width, radius });
    return function resolveBorder(foreground) {
        if (!enabled || !foreground || !foreground.visible || foreground.minimized ||
            foreground.cloaked || foreground.shell || foreground.tool || foreground.fullscreen) {
            return null;
        }
        return style;
    };
}

if (typeof module !== "undefined") {
    module.exports = { createFocusBorder };
}
