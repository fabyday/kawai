import { constants, copyFileSync, existsSync, mkdirSync, readFileSync, watchFile } from "node:fs";
import { fileURLToPath } from "node:url";
import { createFocusBorder } from "../Plugins/FocusBorder/index.js";
import { calculateTiles, getMarkers, resolveSwap, swapAt, validateOptions } from "../Plugins/Tiling/Layout.ts";

const directory = new URL("../build/Settings/", import.meta.url);
const watch = process.argv.includes("--watch");
const display = { workLeft: 0, workTop: 0, workRight: 1366, workBottom: 720, dpi: 96 };
const windows = [1, 2, 3, 4, 5];

function previewTiling(input) {
    const options = validateOptions(input);
    const tiles = calculateTiles(display, windows, windows, options);
    const describe = groups => groups.map(tile => "[" + tile.ids.join(", ") + "]").join("  ");
    const markers = getMarkers(tiles[0], display, options);
    console.log("Desktop   " + describe(tiles) + "    " + markers.length + " " + options.indicator);
    if (tiles.length < 2) {
        console.log("Choose at least two tiles to preview swaps.");
        return;
    }
    const rule = options.swap;
    for (const modified of [false, true]) {
        const keys = { shift: 0, ctrl: 0, alt: 0, [rule.modifier]: Number(modified) };
        const mode = resolveSwap(keys, rule);
        const groups = structuredClone(tiles);
        swapAt(groups, groups[0].front, groups[1].left, groups[1].top, mode);
        const gesture = modified ? rule.modifier + " + drag" : "drag";
        console.log(gesture.padEnd(15) + mode.padEnd(9) + describe(groups));
    }
}

function previewBorder(input) {
    const style = createFocusBorder(input)({ visible: true });
    console.log(style ? `Border    ${style.color}    width ${style.width}    radius ${style.radius}` : "Border    disabled");
}

mkdirSync(directory, { recursive: true });
for (const [plugin, preview] of [["Tiling", previewTiling], ["FocusBorder", previewBorder]]) {
    const local = new URL(plugin + ".json", directory);
    const defaults = new URL("../Plugins/" + plugin + "/settings.json", import.meta.url);
    if (!existsSync(local)) copyFileSync(defaults, local, constants.COPYFILE_EXCL);
    const refresh = () => {
        try {
            const path = existsSync(local) ? local : defaults;
            console.log("\n" + fileURLToPath(path));
            const input = JSON.parse(readFileSync(path, "utf8").replace(/^\uFEFF/, ""));
            preview(input);
        } catch (error) {
            console.error("Rejected " + plugin + " settings. " + error.message);
            if (!watch) process.exitCode = 1;
        }
    };
    refresh();
    if (watch) watchFile(local, { interval: 300 }, refresh);
}
if (watch) console.log("\nWatching test settings. Save to preview. Ctrl+C stops this task.");
