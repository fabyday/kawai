"use strict";

// Run the source-mapped development bundle with synthetic frames only.
const { resolve } = require("node:path");
const frames = [
    { name: "Normal", left: 50, top: 80, right: 960, bottom: 810 },
    { name: "High DPI", left: -1500, top: 40, right: -120, bottom: 820 },
    { name: "Minimized", minimized: 1 },
    { name: "Fullscreen", left: 0, top: 0, right: 1920, bottom: 1080 },
    { name: "No foreground" }
];
let current;
globalThis.kawai = {
    log: { verbose: console.debug, debug: console.debug, info: console.info,
           warn: console.warn, error: console.error },
    services: {
        Window: { getForeground: () => current },
        Display: {
            findDisplay(left) {
                const origin = left < 0 ? -1920 : 0;
                return { left: origin, top: 0, right: origin + 1920, bottom: 1080,
                         workLeft: origin, workTop: 0, workRight: origin + 1920,
                         workBottom: 1040, dpi: left < 0 ? 144 : 96 };
            }
        },
        Overlay: {
            showBorder: (...args) => { console.log("Square", ...args); return null; },
            showRoundedBorder: (...args) => { console.log("Rounded", ...args); return null; },
            hideBorder: () => { console.log("Hidden"); return null; }
        }
    }
};

const plugin = require(resolve(process.argv[2]));
for (const frame of frames) {
    console.log(frame.name);
    current = frame.name === "No foreground" ? null : {
        visible: 1, minimized: 0, maximized: 0, cloaked: 0, shell: 0, tool: 0,
        ...frames[0], ...frame
    };
    plugin.update();
}
