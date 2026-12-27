interface KawaiRect {
    left: number;
    top: number;
    right: number;
    bottom: number;
}

interface KawaiForeground extends KawaiRect {
    visible: 1;
    minimized: 0 | 1;
    maximized: 0 | 1;
    cloaked: 0 | 1;
    shell: 0 | 1;
    tool: 0 | 1;
}

interface KawaiDisplay extends KawaiRect {
    dpi: number;
    workLeft: number;
    workTop: number;
    workRight: number;
    workBottom: number;
}

interface KawaiWindow extends KawaiRect {
    id: number;
    icon: number;
    active: 0 | 1;
    moving: 0 | 1;
    // Sampled only during a foreground move/size operation. Otherwise zero.
    shift: 0 | 1;
    ctrl: 0 | 1;
    alt: 0 | 1;
    x: number;
    y: number;
}

// Extend this interface for additional services. Only granted services exist.
// All methods are synchronous, use signed int32 pixels and throw on failure.
interface KawaiServices {
    Window: {
        getForeground(): KawaiForeground | null;
        // Front to back, current desktop. Read indexes before the next enumeration.
        enumerateWindows(): { count: number };
        readWindow(index: number): KawaiWindow | null;
        // Session-local IDs only. ok means the asynchronous request was accepted.
        setFrame(id: number, left: number, top: number, right: number, bottom: number): { ok: number };
        activateWindow(id: number): { ok: number };
    };
    Display: {
        findDisplay(left: number, top: number, right: number, bottom: number): KawaiDisplay | null;
    };
    Overlay: {
        showBorder(left: number, top: number, right: number, bottom: number,
                   pixels: number, rgb: number): null;
        // Outer radius in physical pixels. Zero gives square corners.
        // The service clamps it to half the smaller frame dimension.
        showRoundedBorder(left: number, top: number, right: number, bottom: number,
                          pixels: number, rgb: number, radius: number): null;
        hideBorder(): null;
        // Positive plugin-defined ID. Use -1 for no system icon and 0 for no fallback glyph.
        showItem(id: number, x: number, y: number, width: number, height: number,
                 radius: number, rgb: number, alpha: number, icon: number, glyph: number): null;
        removeItem(id: number): null; // Zero clears all items.
        takeClick(): { id: number } | null;
    };
}

declare const kawai: {
    readonly services: Partial<KawaiServices>;
    readonly log: Record<"verbose" | "debug" | "info" | "warn" | "error", (message: string) => void>;
};
