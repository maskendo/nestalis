// Shapes in the page: flat arrays [x0, y0, x1, y1, ...] in mm, Y down.
import type { EnginePart, Placement } from './engine/types';

export interface Box {
  minX: number;
  minY: number;
  maxX: number;
  maxY: number;
}

export function ringBox(r: ArrayLike<number>, box?: Box): Box {
  const b = box ?? { minX: Infinity, minY: Infinity, maxX: -Infinity, maxY: -Infinity };
  for (let i = 0; i + 1 < r.length; i += 2) {
    const x = r[i],
      y = r[i + 1];
    if (x < b.minX) b.minX = x;
    if (x > b.maxX) b.maxX = x;
    if (y < b.minY) b.minY = y;
    if (y > b.maxY) b.maxY = y;
  }
  return b;
}

export function ringArea(r: ArrayLike<number>): number {
  let a = 0;
  const n = r.length;
  for (let i = 0; i + 1 < n; i += 2) {
    const j = (i + 2) % n;
    a += r[i] * r[j + 1] - r[j] * r[i + 1];
  }
  return Math.abs(a) / 2;
}

export function partArea(p: EnginePart): number {
  return ringArea(p.outer) - p.holes.reduce((s, h) => s + ringArea(h), 0);
}

/** The point (x, y) of a part placed by `it`: turned about the origin, then moved. */
export function placePoint(x: number, y: number, it: Placement): [number, number] {
  const a = (it.rot * Math.PI) / 180;
  const c = Math.cos(a),
    s = Math.sin(a);
  return [x * c - y * s + it.x, x * s + y * c + it.y];
}

/** The bounding box of a placed part. */
export function placedBox(p: EnginePart, it: Placement): Box {
  const b = { minX: Infinity, minY: Infinity, maxX: -Infinity, maxY: -Infinity };
  const r = p.outer;
  for (let i = 0; i + 1 < r.length; i += 2) {
    const [x, y] = placePoint(r[i], r[i + 1], it);
    if (x < b.minX) b.minX = x;
    if (x > b.maxX) b.maxX = x;
    if (y < b.minY) b.minY = y;
    if (y > b.maxY) b.maxY = y;
  }
  return b;
}

export function partPath(p: EnginePart): Path2D {
  const path = new Path2D();
  const add = (r: ArrayLike<number>) => {
    if (r.length < 4) return;
    path.moveTo(r[0], r[1]);
    for (let i = 2; i + 1 < r.length; i += 2) path.lineTo(r[i], r[i + 1]);
    path.closePath();
  };
  add(p.outer);
  p.holes.forEach(add);
  return path;
}

/** An SVG path of the part, moved to the origin, and its box (for thumbnails). */
export function svgPath(p: EnginePart): { d: string; w: number; h: number } {
  const b = ringBox(p.outer);
  const f = (v: number) => Math.round(v * 10) / 10;
  const ring = (r: ArrayLike<number>) => {
    let d = '';
    for (let i = 0; i + 1 < r.length; i += 2) d += (i ? 'L' : 'M') + f(r[i] - b.minX) + ' ' + f(r[i + 1] - b.minY);
    return d + 'Z';
  };
  return { d: ring(p.outer) + p.holes.map(ring).join(''), w: b.maxX - b.minX, h: b.maxY - b.minY };
}

export function rectangle(w: number, h: number): Float64Array {
  return new Float64Array([0, 0, w, 0, w, h, 0, h]);
}

export function circle(d: number, cx = d / 2, cy = d / 2, reverse = false): Float64Array {
  const r = d / 2;
  // Fine enough for cutting: the chord stays within 0.02 mm of the circle.
  const n = Math.max(24, Math.min(720, Math.ceil(Math.PI / Math.acos(Math.max(-1, 1 - 0.02 / Math.max(r, 0.1))))));
  const out = new Float64Array(n * 2);
  for (let i = 0; i < n; i++) {
    const a = ((reverse ? -i : i) / n) * Math.PI * 2;
    out[i * 2] = cx + r * Math.cos(a);
    out[i * 2 + 1] = cy + r * Math.sin(a);
  }
  return out;
}

/** Moves a part so its box starts at (0, 0). */
export function toOrigin(p: EnginePart): EnginePart {
  const b = ringBox(p.outer);
  if (Math.abs(b.minX) < 1e-9 && Math.abs(b.minY) < 1e-9) return p;
  const move = (r: Float64Array) => {
    const o = new Float64Array(r.length);
    for (let i = 0; i + 1 < r.length; i += 2) {
      o[i] = r[i] - b.minX;
      o[i + 1] = r[i + 1] - b.minY;
    }
    return o;
  };
  return { ...p, outer: move(p.outer), holes: p.holes.map(move), marks: (p.marks ?? []).map(move) };
}

/** A ring or line of a part, where the part is placed. */
export function placeRing(r: Float64Array, it: Placement): Float64Array {
  const a = (it.rot * Math.PI) / 180,
    c = Math.cos(a),
    s = Math.sin(a);
  const out = new Float64Array(r.length);
  for (let i = 0; i + 1 < r.length; i += 2) {
    out[i] = r[i] * c - r[i + 1] * s + it.x;
    out[i + 1] = r[i] * s + r[i + 1] * c + it.y;
  }
  return out;
}

export function ringLength(r: ArrayLike<number>, closed = true): number {
  let s = 0;
  const n = r.length;
  for (let i = 0; i + 1 < n; i += 2) {
    const j = i + 2 < n ? i + 2 : closed ? 0 : -1;
    if (j >= 0) s += Math.hypot(r[j] - r[i], r[j + 1] - r[i + 1]);
  }
  return s;
}

/** Is the ring a circle? Its centre and diameter if all its points (12 or more) are on one. */
export function asCircle(r: ArrayLike<number>): { cx: number; cy: number; d: number } | null {
  const n = r.length / 2;
  if (n < 12) return null;
  const b = ringBox(r);
  const cx = (b.minX + b.maxX) / 2,
    cy = (b.minY + b.maxY) / 2;
  const rad = (b.maxX - b.minX + b.maxY - b.minY) / 4;
  if (rad <= 0) return null;
  const tol = Math.max(0.03, rad * 0.004);
  for (let i = 0; i < n; i++) if (Math.abs(Math.hypot(r[i * 2] - cx, r[i * 2 + 1] - cy) - rad) > tol) return null;
  return { cx, cy, d: rad * 2 };
}

/** The bend and marking lines of a part as an SVG path, moved as svgPath moves the part. */
export function marksPath(p: EnginePart): string {
  const b = ringBox(p.outer);
  return (p.marks ?? []).map((m) => Array.from({ length: m.length / 2 }, (_, i) => `${i ? 'L' : 'M'}${+(m[i * 2] - b.minX).toFixed(2)} ${+(m[i * 2 + 1] - b.minY).toFixed(2)}`).join('')).join('');
}
