// What the page uses of opentype.js (it comes without types).
declare module 'opentype.js' {
  export interface Glyph {
    unicode?: number;
    advanceWidth?: number;
    getPath(x: number, y: number, size: number): { commands: unknown[] };
    getBoundingBox(): { x1: number; y1: number; x2: number; y2: number };
  }
  export interface Font {
    unitsPerEm: number;
    names: unknown;
    charToGlyph(c: string): Glyph;
    stringToGlyphs(s: string): Glyph[];
    getKerningValue(a: Glyph, b: Glyph): number;
  }
  export function parse(buffer: ArrayBuffer): Font;
}
