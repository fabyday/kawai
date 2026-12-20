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

// Extend this interface for additional services. Only granted services exist.
// All methods are synchronous, use signed int32 pixels and throw on failure.
interface KawaiServices {
    Window: {
        getForeground(): KawaiForeground | null;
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
    };
}

declare const kawai: {
    readonly services: Partial<KawaiServices>;
    readonly log: Record<"verbose" | "debug" | "info" | "warn" | "error", (message: string) => void>;
};
