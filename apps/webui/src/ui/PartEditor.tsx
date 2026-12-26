// The part editor: draw a part, or change one of the list. Pick a tool and draw on the canvas; the
// first shape is the outline and the next ones, holes. Whatever is chosen shows its exact
// measures beside the canvas, to type them. One finger draws, two move the view.
import { useEffect, useMemo, useRef, useState } from 'preact/hooks';
import {
  areaOf,
  boxOf,
  clipToPart,
  cornered,
  corners,
  draftSized,
  emptyDraft,
  fromPart,
  gridCopies,
  inside,
  mirrored,
  moveShape,
  problems,
  ringOf,
  roundCopies,
  sized,
  toPart,
  turned,
  type Draft,
  type Shape,
} from '../draft';
import { ringBox } from '../geometry';
import { num, size as mm, t } from '../i18n';
import { slotRing } from '../shapes';
import { addParts, parts, replacePart } from '../state';
import { theme } from '../view';
import { closeWindow } from './dialogs';
import { Chips, Dialog, NumberField, SelectField, TextField } from './fields';

type Tool = 'select' | 'poly' | 'rect' | 'circle' | 'slot' | 'bend' | 'measure';
type Pick = { kind: 'outer' } | { kind: 'hole'; i: number } | { kind: 'bend'; i: number } | null;
type Pt = [number, number];

const I = (d: string, extra?: any) => (
  <svg width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">
    <path d={d} />
    {extra}
  </svg>
);
const TOOLS: { id: Tool; key: string; label: () => string; icon: any }[] = [
  { id: 'select', key: 'v', label: () => t('Select'), icon: I('M5 3l14 8-6 2-3 6z') },
  { id: 'poly', key: 'p', label: () => t('Polygon'), icon: I('M4 18L8 5l12 3-3 12z') },
  { id: 'rect', key: 'r', label: () => t('Rectangle'), icon: I('M4 6h16v12H4z') },
  { id: 'circle', key: 'c', label: () => t('Circle'), icon: I('M12 4a8 8 0 100 16 8 8 0 000-16z') },
  { id: 'slot', key: 'o', label: () => t('Slot'), icon: I('M8 7h8a5 5 0 010 10H8A5 5 0 018 7z') },
  { id: 'bend', key: 'b', label: () => t('Bend line'), icon: I('M3 12h3M10 12h4M18 12h3M12 4v3M12 17v3') },
  { id: 'measure', key: 'm', label: () => t('Measure'), icon: I('M3 16L16 3l5 5L8 21zM8 11l2 2M11 8l2 2M14 5l2 2') },
];

const round = (v: number, d = 3) => +v.toFixed(d);

export function PartEditor({ partKey }: { partKey?: string }) {
  const source = parts.value.find((p) => p.key === partKey);
  const [draft, setDraft] = useState<Draft>(() => (source ? fromPart(source.part) : emptyDraft()));
  const [name, setName] = useState(source?.part.id ?? '');
  const [copies, setCopies] = useState(source?.part.copies ?? 1);
  const [tool, setTool] = useState<Tool>(source ? 'select' : 'rect');
  const [pick, setPick] = useState<Pick>(null);
  const [vertex, setVertex] = useState<number | null>(null);
  const [hud, setHud] = useState('');
  const past = useRef<Draft[]>([]);
  const future = useRef<Draft[]>([]);
  const [, redraw] = useState(0);
  const wrong = useMemo(() => problems(draft), [draft]);

  /** A change to undo: the drawing before it is kept. */
  const change = (next: Draft, before = draft) => {
    past.current = [...past.current.slice(-99), before];
    future.current = [];
    setDraft(next);
  };
  const go = (from: typeof past, to: typeof past) => {
    const d = from.current.pop();
    if (!d) return;
    to.current.push(draft);
    setDraft(d);
    setPick(null);
    setVertex(null);
    redraw((n) => n + 1);
  };
  const undo = () => go(past, future);
  const redo = () => go(future, past);

  const chosen: Shape | null = pick?.kind === 'outer' ? draft.outer : pick?.kind === 'hole' ? (draft.holes[pick.i] ?? null) : null;
  const withChosen = (s: Shape): Draft =>
    pick?.kind === 'outer' ? { ...draft, outer: s } : pick?.kind === 'hole' ? { ...draft, holes: draft.holes.map((h, i) => (i === pick.i ? s : h)) } : draft;
  const setChosen = (s: Shape) => change(withChosen(s));

  const add = (s: Shape) => {
    if (!draft.outer) {
      change({ ...draft, outer: s });
      setPick({ kind: 'outer' });
    } else {
      change({ ...draft, holes: [...draft.holes, s] });
      setPick({ kind: 'hole', i: draft.holes.length });
    }
    setVertex(null);
  };
  const removeChosen = () => {
    if (!pick) return;
    if (vertex !== null && chosen?.kind === 'poly' && chosen.pts.length > 6) {
      setChosen({ kind: 'poly', pts: chosen.pts.filter((_, i) => i >> 1 !== vertex) });
      setVertex(null);
      return;
    }
    if (pick.kind === 'hole') change({ ...draft, holes: draft.holes.filter((_, i) => i !== pick.i) });
    else if (pick.kind === 'bend') change({ ...draft, bends: draft.bends.filter((_, i) => i !== pick.i) });
    else change({ ...draft, outer: null });
    setPick(null);
    setVertex(null);
  };

  const save = () => {
    if (wrong.text) return;
    const part = toPart(draft, name.trim() || t('part %1', parts.value.length + 1), copies);
    if (source) replacePart(source.key, part);
    else addParts([part]);
    closeWindow();
  };
  const dirty = past.current.length > 0;
  const close = () => {
    if (!dirty || confirm(t('Close without saving the changes?'))) closeWindow();
  };

  // ---------------------------------------------------------------- the canvas
  const host = useRef<HTMLDivElement>(null);
  const canvas = useRef<HTMLCanvasElement>(null);
  const view = useRef({ k: 2, x: 0, y: 0, w: 1, h: 1, fitted: false });
  const live = useRef<any>(null);
  // What the canvas needs of this render, for its events.
  const S = useRef<any>(null);
  S.current = { draft, tool, pick, vertex, wrong, add, change, setDraft, setPick, setVertex, setHud, removeChosen, undo, redo, setTool, save };

  useEffect(() => {
    const el = canvas.current!;
    const ctx = el.getContext('2d')!;
    const v = view.current;
    let dpr = 1,
      frame = 0;
    let cursor: Pt | null = null;
    let snapAt: { p: Pt; what: string } | null = null;
    // While drawing: the points so far; while dragging a shape: its start and end.
    let line: Pt[] = [];
    let start: Pt | null = null;
    let typed = '';
    let measure: Pt[] = [];
    let drag: null | { kind: 'pan' | 'shape' | 'vertex' | 'bendEnd'; from: Pt; before: Draft; moved: boolean; end?: number } = null;
    const pointers = new Map<number, Pt>();
    let shift = false;

    const step = () => [0.1, 0.5, 1, 5, 10, 50, 100, 500].find((s) => s * v.k >= 7) ?? 1000;
    const toMm = (p: Pt): Pt => [(p[0] - v.x) / v.k, (p[1] - v.y) / v.k];
    const fit = () => {
      const d = S.current.draft as Draft;
      const b = d.outer ? boxOf(d.outer) : { minX: 0, minY: 0, maxX: 200, maxY: 140 };
      const pad = Math.min(70, v.w * 0.14);
      v.k = Math.max(0.02, Math.min(200, Math.min((v.w - pad * 2) / Math.max(1, b.maxX - b.minX), (v.h - pad * 2) / Math.max(1, b.maxY - b.minY))));
      v.x = v.w / 2 - ((b.minX + b.maxX) / 2) * v.k;
      v.y = v.h / 2 - ((b.minY + b.maxY) / 2) * v.k;
      draw();
    };
    const zoom = (k: number, px: number, py: number) => {
      const nk = Math.max(0.02, Math.min(400, v.k * k));
      v.x = px - ((px - v.x) * nk) / v.k;
      v.y = py - ((py - v.y) * nk) / v.k;
      v.k = nk;
      draw();
    };

    /** The points worth catching: corners, middles of sides and centres. */
    const targets = (skip?: Shape | null): { p: Pt; what: string }[] => {
      const d = S.current.draft as Draft;
      const out: { p: Pt; what: string }[] = [];
      for (const s of [d.outer, ...d.holes]) {
        if (!s || s === skip) continue;
        if (s.kind === 'circle') out.push({ p: [s.cx, s.cy], what: 'centre' });
        else {
          const cs = corners(s.pts);
          for (const i of cs) out.push({ p: [s.pts[i * 2], s.pts[i * 2 + 1]], what: 'corner' });
          const n = s.pts.length / 2;
          for (const i of cs) {
            const j = (i + 1) % n;
            if (cs.includes(j)) out.push({ p: [(s.pts[i * 2] + s.pts[j * 2]) / 2, (s.pts[i * 2 + 1] + s.pts[j * 2 + 1]) / 2], what: 'middle' });
          }
          const b = ringBox(s.pts);
          if (cs.length >= 3) out.push({ p: [(b.minX + b.maxX) / 2, (b.minY + b.maxY) / 2], what: 'centre' });
        }
      }
      return out;
    };
    const catchPoint = (q: Pt, touch: boolean, skip?: Shape | null): Pt => {
      const reach = (touch ? 18 : 10) / v.k;
      let best: { p: Pt; what: string } | null = null,
        bd = reach;
      const all = targets(skip);
      if (line.length > 2) all.push({ p: line[0], what: 'corner' });
      for (const c of all) {
        const dist = Math.hypot(c.p[0] - q[0], c.p[1] - q[1]);
        if (dist < bd) {
          bd = dist;
          best = c;
        }
      }
      snapAt = best;
      if (best) return best.p;
      const g = step();
      return [round(Math.round(q[0] / g) * g), round(Math.round(q[1] / g) * g)];
    };
    /** With Shift the side goes at 15° steps; with a length typed, just that long. */
    const nextPoint = (q: Pt, touch: boolean): Pt => {
      const last = line[line.length - 1];
      let p = catchPoint(q, touch);
      if (!last) return p;
      if (shift || typed) {
        let a = Math.atan2(q[1] - last[1], q[0] - last[0]);
        let len = Math.hypot(q[0] - last[0], q[1] - last[1]);
        if (shift) a = (Math.round((a * 180) / Math.PI / 15) * 15 * Math.PI) / 180;
        const n = Number(typed.replace(',', '.'));
        if (typed && n > 0) len = n;
        else len = Math.round(len / step()) * step();
        p = [round(last[0] + Math.cos(a) * len), round(last[1] + Math.sin(a) * len)];
        snapAt = null;
      }
      return p;
    };

    const shapeFrom = (a: Pt, b: Pt, kind: Tool): Shape | null => {
      if (kind === 'circle') {
        const r = Math.hypot(b[0] - a[0], b[1] - a[1]);
        return r > 0.05 ? { kind: 'circle', cx: a[0], cy: a[1], d: round(r * 2, 2) } : null;
      }
      let w = b[0] - a[0],
        h = b[1] - a[1];
      if (shift && kind === 'rect') {
        const m = Math.max(Math.abs(w), Math.abs(h));
        w = Math.sign(w || 1) * m;
        h = Math.sign(h || 1) * m;
      }
      const x = Math.min(a[0], a[0] + w),
        y = Math.min(a[1], a[1] + h);
      w = Math.abs(w);
      h = Math.abs(h);
      if (w < 0.05 || h < 0.05) return null;
      if (kind === 'rect') return { kind: 'poly', pts: [x, y, x + w, y, x + w, y + h, x, y + h] };
      if (Math.abs(w - h) < 1e-6) return { kind: 'circle', cx: x + w / 2, cy: y + h / 2, d: w };
      if (w > h) return { kind: 'poly', pts: Array.from(slotRing(x + w / 2, y + h / 2, w, h)) };
      // Standing: the same slot turned.
      const s = slotRing(0, 0, h, w);
      const pts: number[] = [];
      for (let i = 0; i < s.length; i += 2) pts.push(x + w / 2 - s[i + 1], y + h / 2 + s[i]);
      return { kind: 'poly', pts };
    };

    // -------------------------------------------------------------- painting
    const draw = () => {
      cancelAnimationFrame(frame);
      frame = requestAnimationFrame(paint);
    };
    live.current = { draw, fit, reset: () => ((line = []), (start = null), (measure = []), (typed = ''), draw()), zoom: (k: number) => zoom(k, v.w / 2, v.h / 2) };
    const trace = (s: Shape) => {
      if (s.kind === 'circle') {
        ctx.moveTo((s.cx + s.d / 2) * v.k + v.x, s.cy * v.k + v.y);
        ctx.arc(s.cx * v.k + v.x, s.cy * v.k + v.y, (s.d / 2) * v.k, 0, Math.PI * 2);
      } else {
        for (let i = 0; i < s.pts.length; i += 2) (i ? ctx.lineTo : ctx.moveTo).call(ctx, s.pts[i] * v.k + v.x, s.pts[i + 1] * v.k + v.y);
        ctx.closePath();
      }
    };
    const paint = () => {
      const { draft: d, pick: pk, vertex: vx, wrong: bad, tool: tl } = S.current as { draft: Draft; pick: Pick; vertex: number | null; wrong: ReturnType<typeof problems>; tool: Tool };
      const c = theme.peek() === 'light' ? LIGHT : DARK;
      ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
      ctx.fillStyle = c.back;
      ctx.fillRect(0, 0, v.w, v.h);
      // The grid the cursor goes by, every fifth or tenth line stronger.
      const g = step();
      const strong = g * (String(g).includes('5') ? 2 : 5);
      for (const [gap, col] of [[g, c.grid], [strong, c.grid2]] as [number, string][]) {
        ctx.beginPath();
        for (let x = Math.ceil(-v.x / v.k / gap) * gap; x * v.k + v.x < v.w; x += gap) {
          const px = Math.round(x * v.k + v.x) + 0.5;
          ctx.moveTo(px, 0);
          ctx.lineTo(px, v.h);
        }
        for (let y = Math.ceil(-v.y / v.k / gap) * gap; y * v.k + v.y < v.h; y += gap) {
          const py = Math.round(y * v.k + v.y) + 0.5;
          ctx.moveTo(0, py);
          ctx.lineTo(v.w, py);
        }
        ctx.strokeStyle = col;
        ctx.lineWidth = 1;
        ctx.stroke();
      }
      // The part.
      if (d.outer) {
        ctx.beginPath();
        trace(d.outer);
        d.holes.forEach(trace);
        ctx.fillStyle = c.fill;
        ctx.fill('evenodd');
        const edge = (s: Shape, on: boolean, wrongOne: boolean) => {
          ctx.beginPath();
          trace(s);
          ctx.strokeStyle = wrongOne ? c.bad : on ? c.chosen : c.edge;
          ctx.lineWidth = on || wrongOne ? 2.5 : 1.6;
          ctx.stroke();
        };
        edge(d.outer, pk?.kind === 'outer', bad.outer);
        d.holes.forEach((h, i) => edge(h, pk?.kind === 'hole' && pk.i === i, bad.holes.includes(i)));
      }
      d.bends.forEach((b, i) => {
        ctx.beginPath();
        for (let k = 0; k < b.pts.length; k += 2) (k ? ctx.lineTo : ctx.moveTo).call(ctx, b.pts[k] * v.k + v.x, b.pts[k + 1] * v.k + v.y);
        const on = pk?.kind === 'bend' && pk.i === i;
        ctx.setLineDash([8, 5]);
        ctx.strokeStyle = on ? c.chosen : b.angle > 0 ? c.up : b.angle < 0 ? c.down : c.mark;
        ctx.lineWidth = on ? 2.5 : 1.8;
        ctx.stroke();
        ctx.setLineDash([]);
        if (b.angle) label(`${b.angle > 0 ? '↑' : '↓'} ${num(Math.abs(b.angle), b.angle % 1 ? 1 : 0)}°`, ((b.pts[0] + b.pts[b.pts.length - 2]) / 2) * v.k + v.x, ((b.pts[1] + b.pts[b.pts.length - 1]) / 2) * v.k + v.y - 12, c);
        if (on && b.pts.length === 4) for (const k of [0, 2]) knob(b.pts[k] * v.k + v.x, b.pts[k + 1] * v.k + v.y, false, c);
      });
      // Overall size, and where the chosen hole is.
      if (d.outer) {
        const b = boxOf(d.outer);
        const x0 = b.minX * v.k + v.x,
          x1 = b.maxX * v.k + v.x,
          y0 = b.minY * v.k + v.y,
          y1 = b.maxY * v.k + v.y;
        size(x0, y1 + 26, x1, y1 + 26, mm(b.maxX - b.minX), c);
        size(x0 - 26, y0, x0 - 26, y1, mm(b.maxY - b.minY), c);
        const h = pk?.kind === 'hole' ? d.holes[pk.i] : null;
        if (h) {
          const q = boxOf(h);
          const hx = ((q.minX + q.maxX) / 2) * v.k + v.x,
            hy = ((q.minY + q.maxY) / 2) * v.k + v.y;
          ctx.setLineDash([3, 4]);
          ctx.strokeStyle = c.dim;
          ctx.lineWidth = 1;
          ctx.beginPath();
          ctx.moveTo(x0, hy);
          ctx.lineTo(hx, hy);
          ctx.moveTo(hx, y0);
          ctx.lineTo(hx, hy);
          ctx.stroke();
          ctx.setLineDash([]);
          label(mm((q.minX + q.maxX) / 2 - b.minX), (x0 + hx) / 2, hy, c);
          label(mm((q.minY + q.maxY) / 2 - b.minY), hx, (y0 + hy) / 2, c);
        }
      }
      const s = pk?.kind === 'outer' ? d.outer : pk?.kind === 'hole' ? d.holes[pk.i] : null;
      if (s?.kind === 'poly' && tl === 'select') for (const i of corners(s.pts)) knob(s.pts[i * 2] * v.k + v.x, s.pts[i * 2 + 1] * v.k + v.y, i === vx, c);
      if (s?.kind === 'circle') knob(s.cx * v.k + v.x, s.cy * v.k + v.y, false, c, true);

      // What is being drawn.
      ctx.strokeStyle = c.chosen;
      ctx.lineWidth = 2;
      if (start && cursor) {
        if (tl === 'bend' || tl === 'measure') {
          const len = Math.hypot(cursor[0] - start[0], cursor[1] - start[1]);
          stroke([start, cursor]);
          label(`${mm(len)} mm`, ((start[0] + cursor[0]) / 2) * v.k + v.x, ((start[1] + cursor[1]) / 2) * v.k + v.y - 14, c);
        } else {
          const sh = shapeFrom(start, cursor, tl);
          if (sh) {
            ctx.beginPath();
            trace(sh);
            ctx.stroke();
            const b = boxOf(sh);
            label(sh.kind === 'circle' ? `Ø ${mm(sh.d)}` : `${mm(b.maxX - b.minX)} × ${mm(b.maxY - b.minY)}`, cursor[0] * v.k + v.x + 14, cursor[1] * v.k + v.y - 18, c, 'left');
          }
        }
      }
      if (line.length) {
        stroke(cursor ? [...line, cursor] : line);
        for (const [i, p] of line.entries()) knob(p[0] * v.k + v.x, p[1] * v.k + v.y, i === 0, c);
        if (cursor) {
          const last = line[line.length - 1];
          const len = Math.hypot(cursor[0] - last[0], cursor[1] - last[1]);
          const a = (-Math.atan2(cursor[1] - last[1], cursor[0] - last[0]) * 180) / Math.PI;
          label(typed ? `${typed}▏mm` : `${mm(len)} mm · ${num(a < 0 ? a + 360 : a, 1)}°`, cursor[0] * v.k + v.x + 14, cursor[1] * v.k + v.y - 18, c, 'left');
        }
      }
      if (measure.length === 2) {
        stroke(measure);
        const [a, b] = measure;
        label(`${mm(Math.hypot(b[0] - a[0], b[1] - a[1]))} mm`, ((a[0] + b[0]) / 2) * v.k + v.x, ((a[1] + b[1]) / 2) * v.k + v.y - 14, c);
      }
      if (snapAt && tl !== 'select') {
        const [sx, sy] = [snapAt.p[0] * v.k + v.x, snapAt.p[1] * v.k + v.y];
        ctx.strokeStyle = c.snap;
        ctx.lineWidth = 2;
        ctx.beginPath();
        if (snapAt.what === 'centre') ctx.arc(sx, sy, 7, 0, Math.PI * 2);
        else if (snapAt.what === 'middle') {
          ctx.moveTo(sx, sy - 8);
          ctx.lineTo(sx + 7, sy + 5);
          ctx.lineTo(sx - 7, sy + 5);
          ctx.closePath();
        } else ctx.rect(sx - 6, sy - 6, 12, 12);
        ctx.stroke();
      } else if (cursor && tl !== 'select') {
        ctx.fillStyle = c.chosen;
        ctx.beginPath();
        ctx.arc(cursor[0] * v.k + v.x, cursor[1] * v.k + v.y, 3, 0, Math.PI * 2);
        ctx.fill();
      }
    };
    const stroke = (pts: Pt[]) => {
      ctx.beginPath();
      pts.forEach((p, i) => (i ? ctx.lineTo : ctx.moveTo).call(ctx, p[0] * v.k + v.x, p[1] * v.k + v.y));
      ctx.strokeStyle = (theme.peek() === 'light' ? LIGHT : DARK).chosen;
      ctx.lineWidth = 2;
      ctx.stroke();
    };
    const knob = (x: number, y: number, on: boolean, c: typeof DARK, cross = false) => {
      ctx.beginPath();
      if (cross) {
        ctx.moveTo(x - 6, y);
        ctx.lineTo(x + 6, y);
        ctx.moveTo(x, y - 6);
        ctx.lineTo(x, y + 6);
        ctx.strokeStyle = c.chosen;
        ctx.lineWidth = 1.5;
        ctx.stroke();
        return;
      }
      ctx.arc(x, y, on ? 7 : 5, 0, Math.PI * 2);
      ctx.fillStyle = on ? c.accent : c.knob;
      ctx.fill();
      ctx.strokeStyle = on ? c.knob : c.accent;
      ctx.lineWidth = 2;
      ctx.stroke();
    };
    const label = (text: string, x: number, y: number, c: typeof DARK, align: CanvasTextAlign = 'center') => {
      ctx.font = '600 12px "Inter Variable", Inter, system-ui, sans-serif';
      const w = ctx.measureText(text).width + 12;
      const left = align === 'center' ? x - w / 2 : Math.min(x, v.w - w - 4);
      ctx.fillStyle = c.tag;
      ctx.beginPath();
      ctx.roundRect(left, y - 10, w, 20, 6);
      ctx.fill();
      ctx.fillStyle = c.text;
      ctx.textAlign = 'left';
      ctx.textBaseline = 'middle';
      ctx.fillText(text, left + 6, y + 0.5);
    };
    const size = (x0: number, y0: number, x1: number, y1: number, text: string, c: typeof DARK) => {
      const flat = y0 === y1;
      ctx.strokeStyle = c.dim;
      ctx.lineWidth = 1;
      ctx.beginPath();
      ctx.moveTo(x0, y0);
      ctx.lineTo(x1, y1);
      for (const [x, y] of [[x0, y0], [x1, y1]]) {
        ctx.moveTo(x - (flat ? 0 : 5), y - (flat ? 5 : 0));
        ctx.lineTo(x + (flat ? 0 : 5), y + (flat ? 5 : 0));
      }
      ctx.stroke();
      label(text, (x0 + x1) / 2, (y0 + y1) / 2, c);
    };

    // -------------------------------------------------------------- pointers
    const local = (e: { clientX: number; clientY: number }): Pt => {
      const r = el.getBoundingClientRect();
      return [e.clientX - r.left, e.clientY - r.top];
    };
    const hit = (q: Pt, touch: boolean): Pick => {
      const d = S.current.draft as Draft;
      const reach = (touch ? 16 : 7) / v.k;
      for (let i = d.bends.length - 1; i >= 0; i--) {
        const p = d.bends[i].pts;
        for (let k = 0; k + 3 < p.length; k += 2) if (toSegment(q, p[k], p[k + 1], p[k + 2], p[k + 3]) < reach) return { kind: 'bend', i };
      }
      let best = -1,
        size = Infinity;
      d.holes.forEach((h, i) => {
        const b = boxOf(h);
        if (q[0] < b.minX - reach || q[0] > b.maxX + reach || q[1] < b.minY - reach || q[1] > b.maxY + reach) return;
        const r = ringOf(h);
        const a = (b.maxX - b.minX) * (b.maxY - b.minY);
        if (a < size && (inside(q[0], q[1], r) || toRing(q, r) < reach)) {
          best = i;
          size = a;
        }
      });
      if (best >= 0) return { kind: 'hole', i: best };
      if (d.outer) {
        const r = ringOf(d.outer);
        if (inside(q[0], q[1], r) || toRing(q, r) < reach) return { kind: 'outer' };
      }
      return null;
    };
    const vertexAt = (q: Pt, touch: boolean): number | null => {
      const { draft: d, pick: pk } = S.current as { draft: Draft; pick: Pick };
      const s = pk?.kind === 'outer' ? d.outer : pk?.kind === 'hole' ? d.holes[pk.i] : null;
      if (s?.kind !== 'poly') return null;
      let best: number | null = null,
        bd = (touch ? 20 : 10) / v.k;
      for (const i of corners(s.pts)) {
        const dist = Math.hypot(s.pts[i * 2] - q[0], s.pts[i * 2 + 1] - q[1]);
        if (dist < bd) {
          bd = dist;
          best = i;
        }
      }
      return best;
    };
    const finishLine = () => {
      if (line.length >= 3) S.current.add({ kind: 'poly', pts: line.flat() });
      line = [];
      typed = '';
      draw();
    };

    const down = (e: PointerEvent) => {
      el.setPointerCapture(e.pointerId);
      el.focus({ preventScroll: true });
      const px = local(e);
      pointers.set(e.pointerId, px);
      if (pointers.size === 2) {
        // A second finger: the view moves; what the first one had begun is dropped.
        start = null;
        if (drag && drag.kind !== 'pan') S.current.setDraft(drag.before);
        drag = null;
        return;
      }
      const touch = e.pointerType !== 'mouse';
      const q = toMm(px);
      const tl = S.current.tool as Tool;
      if (e.button === 1 || e.button === 2) {
        drag = { kind: 'pan', from: px, before: S.current.draft, moved: false };
        return;
      }
      if (tl === 'select') {
        const d = S.current.draft as Draft;
        const pk = S.current.pick as Pick;
        const vx = vertexAt(q, touch);
        if (vx !== null) {
          S.current.setVertex(vx);
          drag = { kind: 'vertex', from: q, before: d, moved: false };
          return;
        }
        if (pk?.kind === 'bend' && d.bends[pk.i]?.pts.length === 4) {
          const p = d.bends[pk.i].pts;
          const end = [0, 2].find((k) => Math.hypot(p[k] - q[0], p[k + 1] - q[1]) < (touch ? 20 : 10) / v.k);
          if (end !== undefined) {
            drag = { kind: 'bendEnd', from: q, before: d, moved: false, end };
            return;
          }
        }
        const found = hit(q, touch);
        S.current.setVertex(null);
        S.current.setPick(found);
        S.current.pick = found;
        drag = { kind: found && found.kind !== 'outer' ? 'shape' : 'pan', from: found && found.kind !== 'outer' ? q : px, before: d, moved: false };
        return;
      }
      if (tl === 'poly') return; // the point is set on release, so it can be placed with care
      cursor = catchPoint(q, touch);
      if (tl === 'measure') measure = [];
      start = cursor;
      draw();
    };

    const move = (e: PointerEvent) => {
      const px = local(e);
      shift = e.shiftKey;
      const touch = e.pointerType !== 'mouse';
      const prev = pointers.get(e.pointerId);
      if (prev && pointers.size === 2) {
        const other = [...pointers.entries()].find(([id]) => id !== e.pointerId)![1];
        const d0 = Math.hypot(prev[0] - other[0], prev[1] - other[1]),
          d1 = Math.hypot(px[0] - other[0], px[1] - other[1]);
        v.x += (px[0] - prev[0]) / 2;
        v.y += (px[1] - prev[1]) / 2;
        pointers.set(e.pointerId, px);
        if (d0 > 0) zoom(d1 / d0, (px[0] + other[0]) / 2, (px[1] + other[1]) / 2);
        return;
      }
      if (prev) pointers.set(e.pointerId, px);
      const q = toMm(px);
      const tl = S.current.tool as Tool;
      if (drag) {
        if (drag.kind === 'pan') {
          v.x += px[0] - drag.from[0];
          v.y += px[1] - drag.from[1];
          if (Math.hypot(px[0] - drag.from[0], px[1] - drag.from[1]) > 0) drag.moved = true;
          drag.from = px;
          draw();
          return;
        }
        const far = Math.hypot(q[0] - drag.from[0], q[1] - drag.from[1]) * v.k;
        if (!drag.moved && far < 4) return;
        drag.moved = true;
        const pk = S.current.pick as Pick;
        const d = drag.before;
        if (drag.kind === 'vertex') {
          const s = pk?.kind === 'outer' ? d.outer : pk?.kind === 'hole' ? d.holes[pk.i] : null;
          if (s?.kind !== 'poly') return;
          const p = catchPoint(q, touch, s);
          const pts = [...s.pts];
          pts[S.current.vertex * 2] = p[0];
          pts[S.current.vertex * 2 + 1] = p[1];
          const next: Shape = { kind: 'poly', pts };
          S.current.setDraft(pk!.kind === 'outer' ? { ...d, outer: next } : { ...d, holes: d.holes.map((h, i) => (pk!.kind === 'hole' && i === pk!.i ? next : h)) });
        } else if (drag.kind === 'bendEnd' && pk?.kind === 'bend') {
          const p = catchPoint(q, touch);
          const pts = [...d.bends[pk.i].pts];
          pts[drag.end!] = p[0];
          pts[drag.end! + 1] = p[1];
          S.current.setDraft({ ...d, bends: d.bends.map((b, i) => (i === pk.i ? { ...b, pts } : b)) });
        } else if (pk?.kind === 'hole') {
          const h = d.holes[pk.i];
          const b = boxOf(h);
          const c: Pt = [(b.minX + b.maxX) / 2, (b.minY + b.maxY) / 2];
          const p = catchPoint([c[0] + q[0] - drag.from[0], c[1] + q[1] - drag.from[1]], touch, h);
          S.current.setDraft({ ...d, holes: d.holes.map((x, i) => (i === pk.i ? moveShape(x, p[0] - c[0], p[1] - c[1]) : x)) });
        } else if (pk?.kind === 'bend') {
          const g = step();
          const dx = Math.round((q[0] - drag.from[0]) / g) * g,
            dy = Math.round((q[1] - drag.from[1]) / g) * g;
          S.current.setDraft({ ...d, bends: d.bends.map((b, i) => (i === pk.i ? { ...b, pts: b.pts.map((n, k) => n + (k % 2 ? dy : dx)) } : b)) });
        }
        return;
      }
      if (tl === 'select') {
        if (e.pointerType === 'mouse') {
          const f = hit(q, false);
          el.style.cursor = vertexAt(q, false) !== null || (f && f.kind !== 'outer') ? 'move' : f ? 'pointer' : 'grab';
        }
        return;
      }
      el.style.cursor = 'crosshair';
      cursor = tl === 'poly' ? nextPoint(q, touch) : catchPoint(q, touch);
      if (start && shift && (tl === 'bend' || tl === 'measure')) {
        // Straight across or straight down.
        cursor = Math.abs(cursor[0] - start[0]) > Math.abs(cursor[1] - start[1]) ? [cursor[0], start[1]] : [start[0], cursor[1]];
      }
      S.current.setHud(`${mm(cursor[0])} · ${mm(cursor[1])}`);
      draw();
    };

    const up = (e: PointerEvent) => {
      const px = local(e);
      const had = pointers.size;
      pointers.delete(e.pointerId);
      const touch = e.pointerType !== 'mouse';
      const tl = S.current.tool as Tool;
      if (drag) {
        const g = drag;
        drag = null;
        snapAt = null;
        if (g.kind !== 'pan' && g.moved) S.current.change(S.current.draft, g.before);
        draw();
        return;
      }
      if (had > 1 || e.type === 'pointercancel') {
        start = null;
        draw();
        return;
      }
      const q = toMm(px);
      if (tl === 'poly' && e.button === 0) {
        const p = nextPoint(q, touch);
        typed = '';
        if (line.length >= 3 && Math.hypot(p[0] - line[0][0], p[1] - line[0][1]) < 1e-6) return finishLine();
        const last = line[line.length - 1];
        if (!last || Math.hypot(p[0] - last[0], p[1] - last[1]) > 1e-6) line.push(p);
        draw();
        return;
      }
      if (!start) return;
      const a = start,
        b = cursor ?? a;
      start = null;
      const len = Math.hypot(b[0] - a[0], b[1] - a[1]);
      if (tl === 'measure') {
        if (len > 0) measure = [a, b];
      } else if (tl === 'bend') {
        if (len > 0.5) {
          const d = S.current.draft as Draft;
          S.current.change({ ...d, bends: [...d.bends, { pts: clipToPart(d, a, b), angle: 90 }] });
          S.current.setPick({ kind: 'bend', i: d.bends.length });
        }
      } else {
        // Just a click: a shape of a handy size, to give it its measures at once.
        const w = Math.max(step() * 5, 1);
        const s = shapeFrom(a, len * v.k > 5 ? b : tl === 'circle' ? [a[0] + w, a[1]] : [a[0] + w * (tl === 'slot' ? 3 : 2), a[1] + w], tl);
        if (s) S.current.add(s);
      }
      draw();
    };

    const wheel = (e: WheelEvent) => {
      e.preventDefault();
      const p = local(e);
      zoom(Math.exp(-e.deltaY * (e.deltaMode === 1 ? 0.05 : 0.0015)), p[0], p[1]);
    };
    const dbl = (e: MouseEvent) => {
      const tl = S.current.tool as Tool;
      if (tl === 'poly') {
        // The two clicks have put the same point twice: the second one closes.
        if (line.length >= 3) finishLine();
        return;
      }
      if (tl !== 'select') return;
      const q = toMm(local(e));
      const { draft: d, pick: pk } = S.current as { draft: Draft; pick: Pick };
      const s = pk?.kind === 'outer' ? d.outer : pk?.kind === 'hole' ? d.holes[pk.i] : null;
      if (s?.kind !== 'poly') return fit();
      let best = -1,
        bd = 10 / v.k;
      const n = s.pts.length / 2;
      for (let i = 0; i < n; i++) {
        const j = (i + 1) % n;
        const dist = toSegment(q, s.pts[i * 2], s.pts[i * 2 + 1], s.pts[j * 2], s.pts[j * 2 + 1]);
        if (dist < bd) {
          bd = dist;
          best = i;
        }
      }
      if (best < 0) return;
      const pts = [...s.pts];
      pts.splice((best + 1) * 2, 0, q[0], q[1]);
      const next: Shape = { kind: 'poly', pts };
      S.current.change(pk!.kind === 'outer' ? { ...d, outer: next } : { ...d, holes: d.holes.map((h, i) => (pk!.kind === 'hole' && i === pk!.i ? next : h)) });
      S.current.setVertex(best + 1);
    };
    const key = (e: KeyboardEvent) => {
      const field = (e.target as HTMLElement)?.closest?.('input, select, textarea');
      if (field) return;
      const ctrl = e.ctrlKey || e.metaKey;
      const k = e.key.toLowerCase();
      if (ctrl && k === 'z') {
        e.preventDefault();
        e.stopPropagation();
        if (e.shiftKey) S.current.redo();
        else if (line.length) line.pop();
        else S.current.undo();
        return draw();
      }
      if (ctrl && k === 'y') {
        e.preventDefault();
        e.stopPropagation();
        return S.current.redo();
      }
      if (ctrl) return;
      if (line.length && /^[\d.,]$/.test(e.key)) {
        typed += e.key;
        e.preventDefault();
        return draw();
      }
      if (e.key === 'Backspace' && typed) {
        typed = typed.slice(0, -1);
        e.preventDefault();
        return draw();
      }
      if (e.key === 'Enter' && line.length) {
        e.preventDefault();
        if (typed && cursor) {
          const last = line[line.length - 1];
          const n = Number(typed.replace(',', '.'));
          const len = Math.hypot(cursor[0] - last[0], cursor[1] - last[1]);
          if (n > 0 && len > 0) line.push([round(last[0] + ((cursor[0] - last[0]) / len) * n), round(last[1] + ((cursor[1] - last[1]) / len) * n)]);
          typed = '';
          return draw();
        }
        return finishLine();
      }
      if (e.key === 'Escape' && (line.length || start || measure.length || S.current.pick)) {
        e.preventDefault();
        line = [];
        start = null;
        measure = [];
        typed = '';
        S.current.setPick(null);
        S.current.setVertex(null);
        return draw();
      }
      if (e.key === 'Delete' || e.key === 'Backspace') {
        e.preventDefault();
        return S.current.removeChosen();
      }
      const found = TOOLS.find((x) => x.key === k);
      if (found && !e.altKey) S.current.setTool(found.id);
      if (k === '0') fit();
      if (e.key.startsWith('Arrow') && S.current.pick && S.current.pick.kind !== 'outer') {
        e.preventDefault();
        const g = e.shiftKey ? 10 : e.altKey ? 0.1 : 1;
        const [dx, dy] = { ArrowLeft: [-g, 0], ArrowRight: [g, 0], ArrowUp: [0, -g], ArrowDown: [0, g] }[e.key] ?? [0, 0];
        const { draft: d, pick: pk } = S.current;
        S.current.change(
          pk.kind === 'hole'
            ? { ...d, holes: d.holes.map((h: Shape, i: number) => (i === pk.i ? moveShape(h, dx, dy) : h)) }
            : { ...d, bends: d.bends.map((b: any, i: number) => (i === pk.i ? { ...b, pts: b.pts.map((n: number, q: number) => n + (q % 2 ? dy : dx)) } : b)) },
        );
      }
    };
    const leave = () => {
      if (pointers.size) return;
      cursor = null;
      snapAt = null;
      S.current.setHud('');
      draw();
    };
    const menu = (e: Event) => e.preventDefault();
    const ro = new ResizeObserver(() => {
      if (!host.current) return;
      const r = host.current.getBoundingClientRect();
      dpr = Math.min(3, devicePixelRatio || 1);
      v.w = Math.max(1, r.width);
      v.h = Math.max(1, r.height);
      el.width = Math.round(v.w * dpr);
      el.height = Math.round(v.h * dpr);
      if (!v.fitted) {
        v.fitted = v.w > 50;
        fit();
      } else draw();
    });
    ro.observe(host.current!);
    el.addEventListener('pointerdown', down);
    el.addEventListener('pointermove', move);
    el.addEventListener('pointerup', up);
    el.addEventListener('pointercancel', up);
    el.addEventListener('pointerleave', leave);
    el.addEventListener('wheel', wheel, { passive: false });
    el.addEventListener('dblclick', dbl);
    el.addEventListener('contextmenu', menu);
    addEventListener('keydown', key, true);
    return () => {
      ro.disconnect();
      cancelAnimationFrame(frame);
      removeEventListener('keydown', key, true);
    };
  }, []);

  useEffect(() => {
    live.current?.draw();
  }, [draft, pick, vertex, wrong, theme.value]);
  useEffect(() => {
    live.current?.reset();
    if (tool !== 'select') {
      setPick(null);
      setVertex(null);
    }
  }, [tool]);
  const [outerW, setOuterW] = useState(0);
  void outerW;
  // The first outline: fit it, so the holes are drawn at a good size.
  const hadOuter = useRef(!!draft.outer);
  useEffect(() => {
    if (!hadOuter.current && draft.outer) live.current?.fit();
    hadOuter.current = !!draft.outer;
    setOuterW(draft.outer ? 1 : 0);
  }, [!!draft.outer]);

  const hint =
    tool === 'poly'
      ? t('Click point by point; close on the first one or with Enter. Type a length for an exact side.')
      : tool === 'select'
        ? draft.outer
          ? t('Click a line or a hole to change it. Double-click a side to add a point.')
          : ''
        : tool === 'bend'
          ? t('Drag from edge to edge, where the sheet folds.')
          : tool === 'measure'
            ? t('Drag between two points: it catches corners and centres.')
            : draft.outer
              ? t('Drag to draw a hole.')
              : t('Drag to draw the outline of the part.');

  return (
    <Dialog
      title={source ? t('Edit the part') : t('Draw a part')}
      onClose={close}
      size="full"
      class="editor"
      head={
        <span class="undo">
          <button type="button" class="icon-btn bordered" onClick={undo} disabled={!past.current.length} aria-label={t('Undo')} title={t('Undo (Ctrl+Z)')}>
            {I('M9 14L4 9l5-5M4 9h10a6 6 0 010 12h-3')}
          </button>
          <button type="button" class="icon-btn bordered" onClick={redo} disabled={!future.current.length} aria-label={t('Redo')} title={t('Redo (Ctrl+Y)')}>
            {I('M15 14l5-5-5-5M20 9H10a6 6 0 000 12h3')}
          </button>
        </span>
      }
    >
      <nav class="ed-tools" aria-label={t('Drawing tools')}>
        {TOOLS.map((x) => (
          <button type="button" aria-pressed={tool === x.id} onClick={() => setTool(x.id)} title={`${x.label()} (${x.key.toUpperCase()})`}>
            {x.icon}
            <span>{x.label()}</span>
          </button>
        ))}
      </nav>
      <div class="ed-stage" ref={host}>
        <canvas ref={canvas} tabIndex={0} role="img" aria-label={t('The drawing of the part')} />
        {hint && <div class="ed-hint small">{hint}</div>}
        {hud && <div class="ed-hud small">{hud}</div>}
        <div class="zoom">
          <button type="button" aria-label={t('Zoom out')} onClick={() => live.current?.zoom(0.8)}>
            {I('M5 12h14')}
          </button>
          <button type="button" class="zoom-fit" onClick={() => live.current?.fit()}>
            {t('Fit')}
          </button>
          <button type="button" aria-label={t('Zoom in')} onClick={() => live.current?.zoom(1.25)}>
            {I('M12 5v14M5 12h14')}
          </button>
        </div>
      </div>
      <aside class="ed-side" aria-label={t('Measures')}>
        <Inspector draft={draft} pick={pick} vertex={vertex} chosen={chosen} change={change} setChosen={setChosen} remove={removeChosen} add={add} setPick={setPick} />
        <div class="ed-save">
          <div class="row">
            <TextField label={t('Name')} value={name} placeholder={t('part %1', parts.value.length + 1)} onInput={setName} />
            <span class="ed-copies">
              <NumberField label={t('Copies')} value={copies} min={0} max={99999} onChange={(n) => setCopies(Math.round(n))} />
            </span>
          </div>
          <div class={wrong.text ? 'note note-warn small' : 'note note-ok small'} role="status">
            {wrong.text || t('Ready to cut · %1 cm²', num(areaOf(draft) / 100, 1))}
          </div>
          <button type="button" class="btn primary big" onClick={save} disabled={!!wrong.text}>
            {source ? t('Save the changes') : t('Add to the parts')}
          </button>
        </div>
      </aside>
    </Dialog>
  );
}

/** The exact measures of what is chosen, and what can be done with it. */
function Inspector(p: {
  draft: Draft;
  pick: Pick;
  vertex: number | null;
  chosen: Shape | null;
  change: (d: Draft) => void;
  setChosen: (s: Shape) => void;
  remove: () => void;
  add: (s: Shape) => void;
  setPick: (x: Pick) => void;
}) {
  const { draft, pick, vertex, chosen, change } = p;
  const [radius, setRadius] = useState(5);
  const [how, setHow] = useState<'round' | 'chamfer'>('round');
  const [angle, setAngle] = useState(90);
  const origin = draft.outer ? boxOf(draft.outer) : { minX: 0, minY: 0, maxX: 0, maxY: 0 };
  const cornersUI = (apply: () => void, label: string) => (
    <div class="group">
      <span class="field-label">{label}</span>
      <Chips
        label={label}
        value={how}
        onChange={setHow}
        options={[
          { id: 'round', label: t('Rounded') },
          { id: 'chamfer', label: t('Chamfer') },
        ]}
      />
      <div class="row">
        <NumberField label={how === 'round' ? t('Radius') : t('Size')} unit="mm" value={radius} min={0.1} onChange={setRadius} />
        <button type="button" class="btn" onClick={apply}>
          {t('Apply')}
        </button>
      </div>
    </div>
  );

  if (pick?.kind === 'bend' && draft.bends[pick.i]) {
    const b = draft.bends[pick.i];
    const set = (x: Partial<typeof b>) => change({ ...draft, bends: draft.bends.map((q, i) => (i === pick.i ? { ...q, ...x } : q)) });
    return (
      <div class="ed-props">
        <h3>{t('Bend line')}</h3>
        <Chips
          label={t('Which way')}
          value={b.angle > 0 ? 'up' : b.angle < 0 ? 'down' : 'mark'}
          onChange={(x) => set({ angle: x === 'mark' ? 0 : (Math.abs(b.angle) || 90) * (x === 'up' ? 1 : -1) })}
          options={[
            { id: 'up', label: '↑ ' + t('Up') },
            { id: 'down', label: '↓ ' + t('Down') },
            { id: 'mark', label: t('Only mark') },
          ]}
        />
        {b.angle !== 0 && <NumberField label={t('Bend angle')} unit="°" value={Math.abs(b.angle)} min={1} max={180} onChange={(v) => set({ angle: v * Math.sign(b.angle) })} />}
        <button type="button" class="btn danger-btn" onClick={p.remove}>
          {t('Remove')}
        </button>
      </div>
    );
  }

  if (chosen && vertex !== null && chosen.kind === 'poly' && vertex * 2 < chosen.pts.length) {
    const at = (k: 0 | 1, v: number) => {
      const pts = [...chosen.pts];
      pts[vertex * 2 + k] = v + (k ? origin.minY : origin.minX);
      p.setChosen({ kind: 'poly', pts });
    };
    return (
      <div class="ed-props">
        <h3>{t('Corner')}</h3>
        <div class="form-grid">
          <NumberField label={t('From the left')} unit="mm" value={round(chosen.pts[vertex * 2] - origin.minX, 2)} onChange={(v) => at(0, v)} />
          <NumberField label={t('From the top')} unit="mm" value={round(chosen.pts[vertex * 2 + 1] - origin.minY, 2)} onChange={(v) => at(1, v)} />
        </div>
        {cornersUI(() => p.setChosen({ kind: 'poly', pts: cornered(chosen.pts, [vertex], radius, how === 'chamfer') }), t('This corner'))}
        {chosen.pts.length > 6 && (
          <button type="button" class="btn danger-btn" onClick={p.remove}>
            {t('Remove the point')}
          </button>
        )}
      </div>
    );
  }

  if (chosen && pick) {
    const b = boxOf(chosen);
    const hole = pick.kind === 'hole';
    const cx = (b.minX + b.maxX) / 2 - origin.minX,
      cy = (b.minY + b.maxY) / 2 - origin.minY;
    return (
      <div class="ed-props">
        <h3>{hole ? (chosen.kind === 'circle' ? t('Round hole') : t('Hole')) : t('Outline')}</h3>
        <div class="form-grid">
          {chosen.kind === 'circle' ? (
            <NumberField label={t('Diameter')} unit="mm" value={round(chosen.d, 2)} min={0.1} onChange={(d) => p.setChosen({ ...chosen, d })} />
          ) : (
            <>
              <NumberField
                label={t('Width')}
                unit="mm"
                value={round(b.maxX - b.minX, 2)}
                min={0.1}
                onChange={(w) => (hole ? p.setChosen(sized(chosen, w, b.maxY - b.minY)) : change(draftSized(draft, w, b.maxY - b.minY)))}
              />
              <NumberField
                label={t('Height')}
                unit="mm"
                value={round(b.maxY - b.minY, 2)}
                min={0.1}
                onChange={(h) => (hole ? p.setChosen(sized(chosen, b.maxX - b.minX, h)) : change(draftSized(draft, b.maxX - b.minX, h)))}
              />
            </>
          )}
          {hole && <NumberField label={t('Centre from the left')} unit="mm" value={round(cx, 2)} onChange={(x) => p.setChosen(moveShape(chosen, x - cx, 0))} />}
          {hole && <NumberField label={t('Centre from the top')} unit="mm" value={round(cy, 2)} onChange={(y) => p.setChosen(moveShape(chosen, 0, y - cy))} />}
        </div>
        {hole && (
          <div class="row wrap">
            <button type="button" class="btn small-btn" onClick={() => p.setChosen(moveShape(chosen, (origin.minX + origin.maxX) / 2 - origin.minX - cx, 0))}>
              {t('Centre across')}
            </button>
            <button type="button" class="btn small-btn" onClick={() => p.setChosen(moveShape(chosen, 0, (origin.minY + origin.maxY) / 2 - origin.minY - cy))}>
              {t('Centre down')}
            </button>
          </div>
        )}
        {chosen.kind === 'poly' && corners(chosen.pts).length > 0 && cornersUI(() => p.setChosen({ kind: 'poly', pts: cornered(chosen.pts, corners(chosen.pts), radius, how === 'chamfer') }), t('All its corners'))}
        {hole && <Repeat draft={draft} index={pick.i} change={change} />}
        <button type="button" class="btn danger-btn" onClick={p.remove}>
          {hole ? t('Remove the hole') : t('Remove the outline')}
        </button>
      </div>
    );
  }

  return (
    <div class="ed-props">
      <Exact draft={draft} add={p.add} change={change} />
      {draft.outer && (
        <div class="group">
          <span class="field-label">{t('The whole part')}</span>
          <div class="row wrap">
            <button type="button" class="btn small-btn" onClick={() => change(mirrored(draft, true))}>
              {t('Mirror ↔')}
            </button>
            <button type="button" class="btn small-btn" onClick={() => change(mirrored(draft, false))}>
              {t('Mirror ↕')}
            </button>
          </div>
          <div class="row">
            <NumberField label={t('Turn')} unit="°" value={angle} min={-360} max={360} onChange={setAngle} />
            <button type="button" class="btn" onClick={() => change(turned(draft, angle))}>
              {t('Turn')}
            </button>
          </div>
        </div>
      )}
    </div>
  );
}

/** A shape with its measures typed, put in the middle of the part (or as its outline). */
function Exact({ draft, add, change }: { draft: Draft; add: (s: Shape) => void; change: (d: Draft) => void }) {
  const [kind, setKind] = useState<'rect' | 'circle' | 'slot' | 'bolts'>('rect');
  const [w, setW] = useState(draft.outer ? 20 : 200);
  const [h, setH] = useState(draft.outer ? 10 : 100);
  const [d, setD] = useState(10);
  const [n, setN] = useState(6);
  const [bolt, setBolt] = useState(100);
  const o = draft.outer ? boxOf(draft.outer) : null;
  const cx = o ? (o.minX + o.maxX) / 2 : w / 2,
    cy = o ? (o.minY + o.maxY) / 2 : h / 2;
  const make = () => {
    if (kind === 'circle') add({ kind: 'circle', cx, cy, d });
    else if (kind === 'rect') add({ kind: 'poly', pts: [cx - w / 2, cy - h / 2, cx + w / 2, cy - h / 2, cx + w / 2, cy + h / 2, cx - w / 2, cy + h / 2] });
    else if (kind === 'slot') add({ kind: 'poly', pts: Array.from(slotRing(cx, cy, Math.max(w, h), Math.min(w, h))) });
    else {
      const first: Shape = { kind: 'circle', cx, cy: cy - bolt / 2, d };
      change({ ...draft, holes: [...draft.holes, first, ...roundCopies(first, n, 360, cx, cy)] });
    }
  };
  return (
    <div class="group">
      <h3>{draft.outer ? t('A hole with its measures') : t('An outline with its measures')}</h3>
      <SelectField
        label={t('Shape')}
        value={kind}
        onChange={setKind}
        options={[
          { value: 'rect', label: t('Rectangle') },
          { value: 'circle', label: t('Circle') },
          { value: 'slot', label: t('Slot') },
          ...(draft.outer ? [{ value: 'bolts' as const, label: t('Holes on a circle (bolts)') }] : []),
        ]}
      />
      <div class="form-grid">
        {(kind === 'rect' || kind === 'slot') && <NumberField label={kind === 'slot' ? t('Length') : t('Width')} unit="mm" value={w} min={0.1} onChange={setW} />}
        {(kind === 'rect' || kind === 'slot') && <NumberField label={kind === 'slot' ? t('Width') : t('Height')} unit="mm" value={h} min={0.1} onChange={setH} />}
        {(kind === 'circle' || kind === 'bolts') && <NumberField label={t('Diameter')} unit="mm" value={d} min={0.1} onChange={setD} />}
        {kind === 'bolts' && <NumberField label={t('How many')} value={n} min={2} max={120} onChange={(x) => setN(Math.round(x))} />}
        {kind === 'bolts' && <NumberField label={t('Bolt circle Ø')} unit="mm" value={bolt} min={1} onChange={setBolt} />}
      </div>
      <button type="button" class="btn" onClick={make}>
        {t('Put it in the middle')}
      </button>
    </div>
  );
}

function Repeat({ draft, index, change }: { draft: Draft; index: number; change: (d: Draft) => void }) {
  const [open, setOpen] = useState(false);
  const [how, setHow] = useState<'grid' | 'round'>('grid');
  const [cols, setCols] = useState(2);
  const [rows, setRows] = useState(2);
  const s = draft.holes[index];
  const b = boxOf(s);
  const [dx, setDx] = useState(round((b.maxX - b.minX) * 2, 1));
  const [dy, setDy] = useState(round((b.maxY - b.minY) * 2, 1));
  const [n, setN] = useState(6);
  const [sweep, setSweep] = useState(360);
  if (!open)
    return (
      <button type="button" class="btn" onClick={() => setOpen(true)}>
        {t('Repeat the hole…')}
      </button>
    );
  const o = boxOf(draft.outer!);
  const make = () => {
    const more = how === 'grid' ? gridCopies(s, cols, rows, dx, dy) : roundCopies(s, n, sweep, (o.minX + o.maxX) / 2, (o.minY + o.maxY) / 2);
    change({ ...draft, holes: [...draft.holes, ...more] });
    setOpen(false);
  };
  return (
    <div class="group sub">
      <span class="field-label">{t('Repeat the hole')}</span>
      <Chips
        label={t('Repeat the hole')}
        value={how}
        onChange={setHow}
        options={[
          { id: 'grid', label: t('Rows') },
          { id: 'round', label: t('Around') },
        ]}
      />
      <div class="form-grid">
        {how === 'grid' ? (
          <>
            <NumberField label={t('Columns')} value={cols} min={1} max={200} onChange={(x) => setCols(Math.round(x))} />
            <NumberField label={t('Rows')} value={rows} min={1} max={200} onChange={(x) => setRows(Math.round(x))} />
            <NumberField label={t('Every (across)')} unit="mm" value={dx} onChange={setDx} />
            <NumberField label={t('Every (down)')} unit="mm" value={dy} onChange={setDy} />
          </>
        ) : (
          <>
            <NumberField label={t('In all')} value={n} min={2} max={360} onChange={(x) => setN(Math.round(x))} />
            <NumberField label={t('Over')} unit="°" value={sweep} min={-360} max={360} onChange={setSweep} />
          </>
        )}
      </div>
      <button type="button" class="btn" onClick={make}>
        {t('Repeat')}
      </button>
    </div>
  );
}

function toSegment(q: Pt, ax: number, ay: number, bx: number, by: number) {
  const dx = bx - ax,
    dy = by - ay,
    l = dx * dx + dy * dy;
  const k = l > 0 ? Math.max(0, Math.min(1, ((q[0] - ax) * dx + (q[1] - ay) * dy) / l)) : 0;
  return Math.hypot(q[0] - ax - k * dx, q[1] - ay - k * dy);
}
function toRing(q: Pt, r: ArrayLike<number>) {
  let d = Infinity;
  for (let i = 0; i < r.length; i += 2) {
    const j = (i + 2) % r.length;
    d = Math.min(d, toSegment(q, r[i], r[i + 1], r[j], r[j + 1]));
  }
  return d;
}

const DARK = {
  back: '#121822', grid: '#192130', grid2: '#222c3e', fill: 'rgba(74,100,224,.28)', edge: '#8aa2ff', chosen: '#ffffff', accent: '#4a64e0', knob: '#ffffff',
  bad: '#ff5d6c', dim: '#7f8aa0', tag: 'rgba(38,47,66,.94)', text: '#e7ecf4', snap: '#ffb55c', up: '#67b7ff', down: '#ffb55c', mark: '#c7d0de',
};
const LIGHT: typeof DARK = {
  back: '#f7f9fc', grid: '#e9edf4', grid2: '#d8dfea', fill: 'rgba(74,100,224,.16)', edge: '#3a57c8', chosen: '#0d1118', accent: '#4a64e0', knob: '#ffffff',
  bad: '#d8283c', dim: '#66738a', tag: 'rgba(255,255,255,.94)', text: '#1a2233', snap: '#d9780f', up: '#1d74c9', down: '#c76a08', mark: '#55627a',
};
