// A text as parts: the outlines of its letters in a font, at the height asked for.
import type { Font } from 'opentype.js';
import { engine } from './engine/client';
import type { EnginePart } from './engine/types';
import { ringArea, ringBox } from './geometry';
import { roundRect } from './shapes';
import { t } from './i18n';

export interface TextFont {
  id: string;
  name: string;
  file?: string;
  stencil?: boolean;
}
export const FONTS: TextFont[] = [
  { id: 'SairaStencilOne', name: 'Saira Stencil', stencil: true },
  { id: 'Inter', name: 'Inter' },
  { id: 'Inter-Bold', name: 'Inter Bold' },
  { id: 'Oswald', name: 'Oswald' },
  { id: 'Oswald-Bold', name: 'Oswald Bold' },
  { id: 'BebasNeue', name: 'Bebas Neue' },
  { id: 'RobotoSlab', name: 'Roboto Slab' },
  { id: 'RobotoSlab-Bold', name: 'Roboto Slab Bold' },
  { id: 'Pacifico', name: 'Pacifico' },
];

const loaded = new Map<string, Promise<Font>>();
export function loadFont(id: string, data?: ArrayBuffer): Promise<Font> {
  if (data) loaded.delete(id);
  let f = loaded.get(id);
  if (!f) {
    f = (async () => {
      const { parse } = await import('opentype.js');
      return parse(data ?? (await (await fetch(new URL(`fonts/${id}.ttf`, document.baseURI))).arrayBuffer()));
    })();
    loaded.set(id, f);
    f.catch(() => loaded.delete(id));
  }
  return f;
}

type Command = { type: string; x: number; y: number; x1?: number; y1?: number; x2?: number; y2?: number };
/** The contours of a glyph's path, curves as short segments (within about 0.02 mm). */
function contours(commands: Command[], k: number): Float64Array[] {
  const out: Float64Array[] = [];
  let ring: number[] = [];
  let x = 0,
    y = 0;
  const end = () => {
    if (ring.length >= 6) out.push(Float64Array.from(ring));
    ring = [];
  };
  const curve = (pts: [number, number][]) => {
    let len = 0,
      px = x,
      py = y;
    for (const [qx, qy] of pts) {
      len += Math.hypot(qx - px, qy - py);
      px = qx;
      py = qy;
    }
    const n = Math.max(4, Math.min(64, Math.ceil(Math.sqrt((len * k) / 0.12))));
    const [ax, ay] = [x, y];
    for (let i = 1; i <= n; i++) {
      const u = i / n,
        v = 1 - u;
      if (pts.length === 2) ring.push((v * v * ax + 2 * u * v * pts[0][0] + u * u * pts[1][0]) * k, (v * v * ay + 2 * u * v * pts[0][1] + u * u * pts[1][1]) * k);
      else
        ring.push(
          (v ** 3 * ax + 3 * v * v * u * pts[0][0] + 3 * v * u * u * pts[1][0] + u ** 3 * pts[2][0]) * k,
          (v ** 3 * ay + 3 * v * v * u * pts[0][1] + 3 * v * u * u * pts[1][1] + u ** 3 * pts[2][1]) * k,
        );
    }
  };
  for (const c of commands) {
    if (c.type === 'M') {
      end();
      ring.push(c.x * k, c.y * k);
    } else if (c.type === 'L') ring.push(c.x * k, c.y * k);
    else if (c.type === 'Q') curve([[c.x1!, c.y1!], [c.x, c.y]]);
    else if (c.type === 'C') curve([[c.x1!, c.y1!], [c.x2!, c.y2!], [c.x, c.y]]);
    if (c.type === 'Z') end();
    else {
      x = c.x;
      y = c.y;
    }
  }
  end();
  return out;
}

export interface TextJob {
  text: string;
  font: Font;
  /** Height of the capital letters, mm. */
  height: number;
  plate: boolean;
  /** Plate: material round the text, and the radius of its corners, mm. */
  border: number;
  radius: number;
  /** Extra space between letters, mm. */
  spacing: number;
}

export interface TextResult {
  /** To add to the list: one per different letter, with its copies; or the plate. */
  parts: EnginePart[];
  /** The text as it looks (for the preview). */
  shown: EnginePart[];
  /** Middles of letters (o, a, 8…) that fall out when cutting the plate. */
  dropped: number;
  width: number;
  height: number;
}

export async function textParts(j: TextJob): Promise<TextResult> {
  const text = j.text.replace(/\s+/g, ' ').trim();
  const f = j.font;
  const cap = f.charToGlyph('H').getBoundingBox();
  const size = 1000;
  const unit = size / f.unitsPerEm;
  const k = j.height / Math.max(1, (cap.y2 - cap.y1) * unit);
  const glyphs = f.stringToGlyphs(text);
  let pen = 0;
  const letters: { char: string; parts: EnginePart[] }[] = [];
  for (let i = 0; i < glyphs.length; i++) {
    const g = glyphs[i];
    const rings = contours(g.getPath(0, 0, size).commands as Command[], k);
    const char = String.fromCodePoint(g.unicode ?? [...text][i]?.codePointAt(0) ?? 63);
    const found = rings.length ? await engine.regions({ rings, nonZero: true, simplify: 0.01 }) : [];
    const at = pen;
    const move = (r: Float64Array) => r.map((v, n) => (n % 2 ? v : v + at));
    letters.push({ char, parts: found.map((p) => ({ ...p, id: char, copies: 1, outer: move(p.outer), holes: p.holes.map(move) })) });
    pen += (g.advanceWidth ?? 0) * unit * k + (i + 1 < glyphs.length ? f.getKerningValue(g, glyphs[i + 1]) * unit * k : 0) + j.spacing;
  }
  const all = letters.flatMap((l) => l.parts);
  if (!all.length) return { parts: [], shown: [], dropped: 0, width: 0, height: 0 };
  let box = ringBox(all[0].outer);
  for (const p of all) box = ringBox(p.outer, box);
  const width = box.maxX - box.minX,
    height = box.maxY - box.minY;
  if (j.plate) {
    const b = j.border;
    const move = (r: Float64Array) => r.map((v, n) => v - (n % 2 ? box.minY : box.minX) + b);
    const plate: EnginePart = { id: t('sign %1', text), copies: 1, outer: roundRect(width + 2 * b, height + 2 * b, j.radius), holes: all.map((p) => move(p.outer)) };
    return { parts: [plate], shown: [plate], dropped: all.reduce((s, p) => s + p.holes.length, 0), width: width + 2 * b, height: height + 2 * b };
  }
  const byShape = new Map<string, EnginePart>();
  for (const l of letters) {
    // The biggest piece first: the letter; then its dots and accents.
    const sorted = [...l.parts].sort((a, b) => ringArea(b.outer) - ringArea(a.outer));
    sorted.forEach((p, i) => {
      const key = l.char + i;
      const known = byShape.get(key);
      if (known) known.copies++;
      else byShape.set(key, { ...p, id: i ? `${l.char} (${i + 1})` : l.char });
    });
  }
  return { parts: [...byShape.values()], shown: all, dropped: 0, width, height };
}
