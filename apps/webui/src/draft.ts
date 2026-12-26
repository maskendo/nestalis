// A part while it is being drawn: its outline, its holes (circles stay circles) and its bend
// lines, and what can be done to them. Millimetres, Y down. Nothing here touches the page.
import type { EnginePart } from './engine/types';
import { asCircle, circle, ringArea, ringBox, type Box } from './geometry';
import { t } from './i18n';

export type Shape = { kind: 'circle'; cx: number; cy: number; d: number } | { kind: 'poly'; pts: number[] };
export interface Bend {
  pts: number[];
  /** Degrees: + up, − down, 0 only engraved. */
  angle: number;
}
export interface Draft {
  outer: Shape | null;
  holes: Shape[];
  bends: Bend[];
}

export const emptyDraft = (): Draft => ({ outer: null, holes: [], bends: [] });

export function fromPart(p: EnginePart): Draft {
  const shape = (r: Float64Array): Shape => {
    const c = asCircle(r);
    if (c) return { kind: 'circle', cx: c.cx, cy: c.cy, d: +c.d.toFixed(3) };
    const pts = Array.from(r);
    // The first point repeated at the end, if it comes closed.
    const n = pts.length;
    if (n > 6 && Math.hypot(pts[0] - pts[n - 2], pts[1] - pts[n - 1]) < 1e-6) pts.length = n - 2;
    return { kind: 'poly', pts };
  };
  return { outer: shape(p.outer), holes: p.holes.map(shape), bends: (p.marks ?? []).map((m, i) => ({ pts: Array.from(m), angle: p.bends?.[i] ?? 0 })) };
}

export function toPart(d: Draft, id: string, copies: number): EnginePart {
  return {
    id,
    copies,
    outer: ringOf(d.outer!),
    holes: d.holes.map(ringOf),
    marks: d.bends.map((b) => Float64Array.from(b.pts)),
    ...(d.bends.length ? { bends: d.bends.map((b) => b.angle) } : {}),
  };
}

export const ringOf = (s: Shape): Float64Array => (s.kind === 'circle' ? circle(s.d, s.cx, s.cy) : Float64Array.from(s.pts));
export const boxOf = (s: Shape): Box =>
  s.kind === 'circle' ? { minX: s.cx - s.d / 2, minY: s.cy - s.d / 2, maxX: s.cx + s.d / 2, maxY: s.cy + s.d / 2 } : ringBox(s.pts);
export const areaOf = (d: Draft) => (d.outer ? ringArea(ringOf(d.outer)) - d.holes.reduce((s, h) => s + ringArea(ringOf(h)), 0) : 0);

/** Which vertices are corners (the rest are the steps of a curve). */
export function corners(pts: number[]): number[] {
  const n = pts.length / 2;
  const out: number[] = [];
  for (let i = 0; i < n; i++) {
    const a = ((i + n - 1) % n) * 2,
      b = i * 2,
      c = ((i + 1) % n) * 2;
    const ux = pts[b] - pts[a],
      uy = pts[b + 1] - pts[a + 1],
      vx = pts[c] - pts[b],
      vy = pts[c + 1] - pts[b + 1];
    if (Math.abs(Math.atan2(ux * vy - uy * vx, ux * vx + uy * vy)) > (12 * Math.PI) / 180) out.push(i);
  }
  return out;
}

export function mapShape(s: Shape, f: (x: number, y: number) => [number, number], scale = 1): Shape {
  if (s.kind === 'circle') {
    const [cx, cy] = f(s.cx, s.cy);
    return { kind: 'circle', cx, cy, d: s.d * scale };
  }
  return { kind: 'poly', pts: mapPoints(s.pts, f) };
}
function mapPoints(pts: number[], f: (x: number, y: number) => [number, number]) {
  const out: number[] = [];
  for (let i = 0; i + 1 < pts.length; i += 2) out.push(...f(pts[i], pts[i + 1]));
  return out;
}
export function mapDraft(d: Draft, f: (x: number, y: number) => [number, number], scale = 1): Draft {
  return { outer: d.outer && mapShape(d.outer, f, scale), holes: d.holes.map((h) => mapShape(h, f, scale)), bends: d.bends.map((b) => ({ ...b, pts: mapPoints(b.pts, f) })) };
}
export const moveShape = (s: Shape, dx: number, dy: number) => mapShape(s, (x, y) => [x + dx, y + dy]);

export function middle(d: Draft): [number, number] {
  const b = d.outer ? boxOf(d.outer) : { minX: 0, minY: 0, maxX: 0, maxY: 0 };
  return [(b.minX + b.maxX) / 2, (b.minY + b.maxY) / 2];
}

export const mirrored = (d: Draft, horizontal: boolean): Draft => {
  const [cx, cy] = middle(d);
  return mapDraft(d, (x, y) => (horizontal ? [2 * cx - x, y] : [x, 2 * cy - y]));
};
export const turnShape = (s: Shape, degrees: number, cx: number, cy: number): Shape => mapShape(s, turner(degrees, cx, cy));
export const turned = (d: Draft, degrees: number): Draft => mapDraft(d, turner(degrees, ...middle(d)));
function turner(degrees: number, cx: number, cy: number) {
  const a = (degrees * Math.PI) / 180;
  // Exact at the quarters.
  const c = Math.abs(degrees % 90) < 1e-9 ? Math.round(Math.cos(a)) : Math.cos(a),
    s = Math.abs(degrees % 90) < 1e-9 ? Math.round(Math.sin(a)) : Math.sin(a);
  return (x: number, y: number): [number, number] => [cx + (x - cx) * c - (y - cy) * s, cy + (x - cx) * s + (y - cy) * c];
}

/** The shape with another size, from its top-left corner. A circle stretched is no longer one. */
export function sized(s: Shape, w: number, h: number): Shape {
  const b = boxOf(s);
  const kx = w / (b.maxX - b.minX || 1),
    ky = h / (b.maxY - b.minY || 1);
  const base: Shape = s.kind === 'circle' && Math.abs(kx - ky) > 1e-9 ? { kind: 'poly', pts: Array.from(ringOf(s)) } : s;
  return mapShape(base, (x, y) => [b.minX + (x - b.minX) * kx, b.minY + (y - b.minY) * ky], kx);
}
export function draftSized(d: Draft, w: number, h: number): Draft {
  if (!d.outer) return d;
  const b = boxOf(d.outer);
  const kx = w / (b.maxX - b.minX || 1),
    ky = h / (b.maxY - b.minY || 1);
  const even = Math.abs(kx - ky) < 1e-9;
  const f = (x: number, y: number): [number, number] => [b.minX + (x - b.minX) * kx, b.minY + (y - b.minY) * ky];
  // Stretched one way only, the holes keep their size (a Ø8 hole stays a Ø8 hole) and move.
  const hole = (s: Shape): Shape => {
    if (even) return mapShape(s, f, kx);
    const q = boxOf(s);
    const [mx, my] = [(q.minX + q.maxX) / 2, (q.minY + q.maxY) / 2];
    const [nx, ny] = f(mx, my);
    return s.kind === 'circle' ? { ...s, cx: nx, cy: ny } : moveShape(s, nx - mx, ny - my);
  };
  return { outer: sized(d.outer, w, h), holes: d.holes.map(hole), bends: d.bends.map((x) => ({ ...x, pts: mapPoints(x.pts, f) })) };
}

/** Rounds (or chamfers) the corners given, as much as their sides allow. */
export function cornered(pts: number[], which: number[], size: number, chamfer: boolean): number[] {
  const n = pts.length / 2;
  const set = new Set(which);
  const out: number[] = [];
  for (let i = 0; i < n; i++) {
    const x = pts[i * 2],
      y = pts[i * 2 + 1];
    if (!set.has(i) || size <= 0) {
      out.push(x, y);
      continue;
    }
    const a = (i + n - 1) % n,
      b = (i + 1) % n;
    let ux = pts[a * 2] - x,
      uy = pts[a * 2 + 1] - y,
      vx = pts[b * 2] - x,
      vy = pts[b * 2 + 1] - y;
    const lu = Math.hypot(ux, uy),
      lv = Math.hypot(vx, vy);
    if (lu < 1e-9 || lv < 1e-9) {
      out.push(x, y);
      continue;
    }
    ux /= lu;
    uy /= lu;
    vx /= lv;
    vy /= lv;
    const phi = Math.acos(Math.max(-1, Math.min(1, ux * vx + uy * vy)));
    // A side shared with another corner that is rounded too: half each.
    const room = Math.min(set.has(a) ? lu / 2 : lu, set.has(b) ? lv / 2 : lv) * 0.9999;
    const reach = Math.min(chamfer ? size : size / Math.tan(phi / 2), room);
    const p0 = [x + ux * reach, y + uy * reach],
      p1 = [x + vx * reach, y + vy * reach];
    if (chamfer || phi > Math.PI - 1e-3) {
      out.push(...p0, ...p1);
      continue;
    }
    const r = reach * Math.tan(phi / 2);
    const bl = Math.hypot(ux + vx, uy + vy);
    const cx = x + ((ux + vx) / bl) * (r / Math.sin(phi / 2)),
      cy = y + ((uy + vy) / bl) * (r / Math.sin(phi / 2));
    const a0 = Math.atan2(p0[1] - cy, p0[0] - cx);
    let sweep = Math.atan2(p1[1] - cy, p1[0] - cx) - a0;
    if (sweep > Math.PI) sweep -= 2 * Math.PI;
    if (sweep < -Math.PI) sweep += 2 * Math.PI;
    const steps = Math.max(4, Math.ceil(Math.abs(sweep) / (2 * Math.acos(Math.max(0, 1 - 0.02 / Math.max(r, 0.05))))));
    for (let k = 0; k <= steps; k++) out.push(cx + r * Math.cos(a0 + (sweep * k) / steps), cy + r * Math.sin(a0 + (sweep * k) / steps));
  }
  return out;
}

// ------------------------------------------------------------------------------------- checks

function segmentsCross(ax: number, ay: number, bx: number, by: number, cx: number, cy: number, dx: number, dy: number) {
  const o = (px: number, py: number, qx: number, qy: number, rx: number, ry: number) => (qx - px) * (ry - py) - (qy - py) * (rx - px);
  const d1 = o(cx, cy, dx, dy, ax, ay),
    d2 = o(cx, cy, dx, dy, bx, by),
    d3 = o(ax, ay, bx, by, cx, cy),
    d4 = o(ax, ay, bx, by, dx, dy);
  return d1 > 0 !== d2 > 0 && d3 > 0 !== d4 > 0;
}
function ringsCross(a: ArrayLike<number>, b: ArrayLike<number>, same = false): boolean {
  const n = a.length / 2,
    m = b.length / 2;
  for (let i = 0; i < n; i++) {
    const i2 = (i + 1) % n;
    const ax = a[i * 2],
      ay = a[i * 2 + 1],
      bx = a[i2 * 2],
      by = a[i2 * 2 + 1];
    const x0 = Math.min(ax, bx),
      x1 = Math.max(ax, bx),
      y0 = Math.min(ay, by),
      y1 = Math.max(ay, by);
    for (let j = same ? i + 2 : 0; j < m; j++) {
      if (same && i === 0 && j === m - 1) continue;
      const j2 = (j + 1) % m;
      const cx = b[j * 2],
        cy = b[j * 2 + 1],
        dx = b[j2 * 2],
        dy = b[j2 * 2 + 1];
      if ((cx < x0 && dx < x0) || (cx > x1 && dx > x1) || (cy < y0 && dy < y0) || (cy > y1 && dy > y1)) continue;
      if (segmentsCross(ax, ay, bx, by, cx, cy, dx, dy)) return true;
    }
  }
  return false;
}
export function inside(x: number, y: number, r: ArrayLike<number>): boolean {
  let q = false;
  const n = r.length;
  for (let i = 0, j = n - 2; i < n; j = i, i += 2) if (r[i + 1] > y !== r[j + 1] > y && x < ((r[j] - r[i]) * (y - r[i + 1])) / (r[j + 1] - r[i + 1]) + r[i]) q = !q;
  return q;
}

/** A line cut to the outline: from where it first enters the part to where it last leaves it. */
export function clipToPart(d: Draft, a: [number, number], b: [number, number]): number[] {
  if (!d.outer) return [...a, ...b];
  const r = ringOf(d.outer);
  const dx = b[0] - a[0],
    dy = b[1] - a[1];
  const cuts: number[] = [];
  if (inside(a[0], a[1], r)) cuts.push(0);
  if (inside(b[0], b[1], r)) cuts.push(1);
  for (let i = 0; i < r.length; i += 2) {
    const j = (i + 2) % r.length;
    const ex = r[j] - r[i],
      ey = r[j + 1] - r[i + 1];
    const det = dx * ey - dy * ex;
    if (Math.abs(det) < 1e-12) continue;
    const k = ((r[i] - a[0]) * ey - (r[i + 1] - a[1]) * ex) / det,
      u = ((r[i] - a[0]) * dy - (r[i + 1] - a[1]) * dx) / det;
    if (k >= 0 && k <= 1 && u >= 0 && u <= 1) cuts.push(k);
  }
  if (cuts.length < 2) return [...a, ...b];
  const k0 = Math.min(...cuts),
    k1 = Math.max(...cuts);
  return k1 - k0 < 1e-9 ? [...a, ...b] : [a[0] + dx * k0, a[1] + dy * k0, a[0] + dx * k1, a[1] + dy * k1].map((v) => +v.toFixed(4));
}

/** What is wrong with the drawing, in words, and which holes are to blame ('' if it is a part). */
export function problems(d: Draft): { text: string; holes: number[]; outer: boolean } {
  if (!d.outer) return { text: t('Draw the outline of the part.'), holes: [], outer: false };
  const o = ringOf(d.outer);
  if (o.length < 6 || ringArea(o) < 0.01) return { text: t('The outline has no area.'), holes: [], outer: true };
  if (d.outer.kind === 'poly' && ringsCross(o, o, true)) return { text: t('The outline crosses itself.'), holes: [], outer: true };
  const holes = d.holes.map(ringOf);
  const boxes = holes.map((h) => ringBox(h));
  const out: number[] = [],
    touching = new Set<number>(),
    crossed: number[] = [];
  holes.forEach((h, i) => {
    if (d.holes[i].kind === 'poly' && ringsCross(h, h, true)) crossed.push(i);
    if (!inside(h[0], h[1], o) || ringsCross(h, o)) out.push(i);
    for (let k = 0; k < i; k++) {
      const a = boxes[i],
        b = boxes[k];
      if (a.minX > b.maxX || a.maxX < b.minX || a.minY > b.maxY || a.maxY < b.minY) continue;
      if (ringsCross(h, holes[k]) || inside(h[0], h[1], holes[k]) || inside(holes[k][0], holes[k][1], h)) {
        touching.add(i);
        touching.add(k);
      }
    }
  });
  if (crossed.length) return { text: t('A hole crosses itself.'), holes: crossed, outer: false };
  if (out.length) return { text: out.length === 1 ? t('One hole is not inside the outline.') : t('%1 holes are not inside the outline.', out.length), holes: out, outer: false };
  if (touching.size) return { text: t('Some holes touch each other.'), holes: [...touching], outer: false };
  return { text: '', holes: [], outer: false };
}

/** Copies of a hole round a centre (`count` in all, over `sweep` degrees). */
export function roundCopies(s: Shape, count: number, sweep: number, cx: number, cy: number): Shape[] {
  const step = Math.abs(sweep) >= 360 ? sweep / count : sweep / Math.max(1, count - 1);
  return Array.from({ length: Math.max(0, count - 1) }, (_, i) => turnShape(s, step * (i + 1), cx, cy));
}
/** Copies of a hole in rows and columns. */
export function gridCopies(s: Shape, columns: number, rows: number, dx: number, dy: number): Shape[] {
  const out: Shape[] = [];
  for (let r = 0; r < rows; r++) for (let c = 0; c < columns; c++) if (r || c) out.push(moveShape(s, c * dx, r * dy));
  return out;
}
