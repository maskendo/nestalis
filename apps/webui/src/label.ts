// Where a label goes inside a part (the point furthest from its edges), and the numbers engraved
// there, drawn with single strokes: one pass of the beam per digit.
import type { EnginePart, Placement } from './engine/types';
import { ringBox } from './geometry';

export interface Spot {
  x: number;
  y: number;
  /** How far the nearest edge is, mm. */
  r: number;
}

function signedDistance(x: number, y: number, rings: ArrayLike<number>[]): number {
  let inside = false,
    best = Infinity;
  for (const r of rings) {
    const n = r.length;
    for (let i = 0, j = n - 2; i < n; j = i, i += 2) {
      const ax = r[i], ay = r[i + 1], bx = r[j], by = r[j + 1];
      if (ay > y !== by > y && x < ((bx - ax) * (y - ay)) / (by - ay) + ax) inside = !inside;
      const dx = bx - ax, dy = by - ay, len = dx * dx + dy * dy;
      const k = len > 0 ? Math.max(0, Math.min(1, ((x - ax) * dx + (y - ay) * dy) / len)) : 0;
      const d = (x - ax - k * dx) ** 2 + (y - ay - k * dy) ** 2;
      if (d < best) best = d;
    }
  }
  return (inside ? 1 : -1) * Math.sqrt(best);
}

const spots = new WeakMap<Float64Array, Spot>();
/** The best place for a label, in the part's own coordinates. */
export function labelSpot(p: EnginePart): Spot {
  const known = spots.get(p.outer);
  if (known) return known;
  const rings = [p.outer, ...p.holes];
  const b = ringBox(p.outer);
  let w = b.maxX - b.minX,
    h = b.maxY - b.minY;
  let cx = (b.minX + b.maxX) / 2,
    cy = (b.minY + b.maxY) / 2;
  let best = { x: cx, y: cy, r: signedDistance(cx, cy, rings) };
  for (let level = 0; level < 4; level++) {
    const n = level ? 8 : 14;
    for (let i = 0; i <= n; i++)
      for (let j = 0; j <= n; j++) {
        const x = cx - w / 2 + (w * i) / n,
          y = cy - h / 2 + (h * j) / n;
        const r = signedDistance(x, y, rings);
        if (r > best.r) best = { x, y, r };
      }
    cx = best.x;
    cy = best.y;
    w /= 4;
    h /= 4;
  }
  best.r = Math.max(0, best.r);
  spots.set(p.outer, best);
  return best;
}

/** The height a text of `chars` characters may have there, or 0 if smaller than `min`. */
export function fitHeight(s: Spot, chars: number, min: number, max = 14): number {
  const h = Math.min((2 * s.r * 0.85) / (0.6 * Math.max(1, chars)), s.r * 0.9, max);
  return h >= min ? h : 0;
}

// Digits as strokes in a box 0.6 wide and 1 high (Y down).
const DIGITS: Record<string, number[][]> = {
  0: [[0.15, 0, 0.45, 0, 0.6, 0.15, 0.6, 0.85, 0.45, 1, 0.15, 1, 0, 0.85, 0, 0.15, 0.15, 0]],
  1: [[0.12, 0.2, 0.34, 0, 0.34, 1]],
  2: [[0, 0.18, 0.15, 0, 0.45, 0, 0.6, 0.18, 0.6, 0.35, 0, 1, 0.6, 1]],
  3: [[0, 0, 0.6, 0, 0.25, 0.4, 0.45, 0.4, 0.6, 0.55, 0.6, 0.85, 0.45, 1, 0.12, 1, 0, 0.88]],
  4: [[0.42, 1, 0.42, 0, 0, 0.68, 0.6, 0.68]],
  5: [[0.55, 0, 0.05, 0, 0, 0.42, 0.4, 0.38, 0.6, 0.55, 0.6, 0.82, 0.42, 1, 0.12, 1, 0, 0.88]],
  6: [[0.5, 0, 0.2, 0.15, 0, 0.55, 0, 0.85, 0.15, 1, 0.45, 1, 0.6, 0.85, 0.6, 0.6, 0.45, 0.45, 0.15, 0.45, 0, 0.6]],
  7: [[0, 0, 0.6, 0, 0.2, 1]],
  8: [[0.15, 0.47, 0, 0.33, 0, 0.13, 0.15, 0, 0.45, 0, 0.6, 0.13, 0.6, 0.33, 0.45, 0.47, 0.15, 0.47, 0, 0.62, 0, 0.86, 0.15, 1, 0.45, 1, 0.6, 0.86, 0.6, 0.62, 0.45, 0.47]],
  9: [[0.1, 1, 0.4, 0.85, 0.6, 0.45, 0.6, 0.15, 0.45, 0, 0.15, 0, 0, 0.15, 0, 0.4, 0.15, 0.55, 0.45, 0.55, 0.6, 0.4]],
};

/** The strokes of a number engraved on a placed part (upright on the sheet, 2.5 to 8 mm high). */
export function numberStrokes(p: EnginePart, it: Placement, text: string): Float64Array[] {
  const s = labelSpot(p);
  const h = fitHeight(s, text.length, 2.5, 8);
  if (!h) return [];
  const a = (it.rot * Math.PI) / 180;
  const x = s.x * Math.cos(a) - s.y * Math.sin(a) + it.x,
    y = s.x * Math.sin(a) + s.y * Math.cos(a) + it.y;
  const width = (text.length * 0.8 - 0.2) * h;
  const out: Float64Array[] = [];
  [...text].forEach((ch, k) => {
    for (const stroke of DIGITS[ch] ?? []) out.push(Float64Array.from(stroke, (v, i) => (i % 2 ? y - h / 2 + v * h : x - width / 2 + (k * 0.8 + v) * h)));
  });
  return out;
}
