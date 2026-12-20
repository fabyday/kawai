interface BorderStyle {
    color: string;
    width: number;
    radius: number;
}

export function createFocusBorder(options?: Partial<BorderStyle> & { enabled?: boolean }):
    (window: KawaiForeground & { fullscreen: boolean }) => Readonly<BorderStyle> | null;
