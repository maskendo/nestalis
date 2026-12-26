// The sheet and its parts on a canvas: drag the sheet to move it, wheel or pinch to zoom, double
// click to fit. A part is chosen with a click (or a tap) and dragged to another place; it goes to
// the free place nearest to where it is dropped. On a touch screen a part is dragged once chosen.
// On a tall screen a wide sheet is shown turned a quarter, so it fills the screen.
import { effect } from '@preact/signals';
import { useEffect, useRef } from 'preact/hooks';
import type { EnginePart, Placement } from '../engine/types';
import { STEP_CUT, STEP_MARK, STEP_PIERCE, STEP_RAPID } from '../engine/types';
import { partPath, placedBox } from '../geometry';
import { fitHeight, labelSpot } from '../label';
import { theme, viewOptions } from '../view';
import { num, size as mm, t } from '../i18n';
import { busy, moveItem, nudge, removeItem, turnItem } from '../manual';
import { simPlan, simPlaying, simTime } from '../sim';
import { conflicts, currentSheet, cutExtras, nested, parts, running, selectedItem, selectedPart, sheet, showCutOrder, stale, step } from '../state';
import { IconFit, IconMinus, IconPlus, IconRuler, IconTag } from './icons';

const DARK = {
  fill: ['#3a57c8', '#6a4cc6', '#26798d'], edge: ['#8aa2ff', '#ad94ff', '#67cbe0'], sheet: '#1b2230', border: '#3b465b', margin: '#2c3548', chosen: '#ffffff', on: '#e7ecf4',
  simFill: '#2a3550', simEdge: '#3d4a66', remnant: '#e0a64a', text: '#7f8aa0', name: '#ffffff', path: 'rgba(255,255,255,.9)', travel: 'rgba(224,166,74,.75)', simTravel: 'rgba(154,165,184,.45)',
  cut: '#ffb55c', mark: '#f5e26b', zone: 'rgba(224,130,90,.5)', tag: 'rgba(38,47,66,.94)', tagText: '#e7ecf4', measure: '#ffd28a',
};
const LIGHT: typeof DARK = {
  fill: ['#8ea4f5', '#b8a2f3', '#7cc9d8'], edge: ['#2f49b5', '#5a3cb0', '#1d6a7c'], sheet: '#ffffff', border: '#b4bfd0', margin: '#d9e0ea', chosen: '#0d1118', on: '#26314a',
  simFill: '#e6ebf6', simEdge: '#b9c5dd', remnant: '#c27a12', text: '#5f6c84', name: '#101828', path: 'rgba(20,28,46,.9)', travel: 'rgba(194,122,18,.8)', simTravel: 'rgba(95,108,132,.5)',
  cut: '#d9560f', mark: '#a88a00', zone: 'rgba(200,90,40,.45)', tag: 'rgba(255,255,255,.95)', tagText: '#1a2233', measure: '#b45f06',
};

type M = [number, number, number, number, number, number];

export function SheetView({ compact = false, insetLeft = 0 }: { compact?: boolean; insetLeft?: number }) {
  const host = useRef<HTMLDivElement>(null);
  const canvas = useRef<HTMLCanvasElement>(null);
  const api = useRef<{ zoom: (k: number) => void; fit: () => void } | null>(null);

  useEffect(() => {
    const el = canvas.current!;
    const box = host.current!;
    const ctx = el.getContext('2d')!;
    const probe = document.createElement('canvas').getContext('2d')!;
    let m: M = [1, 0, 0, 1, 0, 0];
    let moved = false;
    let rotated = false;
    let hover = -1;
    let frame = 0;
    let w = 0,
      h = 0,
      dpr = 1;
    // The part being dragged: its item, and how far it has gone (mm).
    let drag: { index: number; dx: number; dy: number } | null = null;
    const paths = new Map<EnginePart, Path2D>();
    const pathOf = (p: EnginePart) => {
      let path = paths.get(p);
      if (!path) paths.set(p, (path = partPath(p)));
      return path;
    };

    const size = () => {
      const n = nested.value;
      return n ? n.sheet : sheet.value;
    };
    const fit = () => {
      const s = size();
      const free = Math.max(w * 0.4, w - insetLeft);
      // A wide sheet on a tall screen is turned a quarter, so it fills it.
      rotated = s.width > s.height && (compact ? h > free * 1.15 || innerHeight > innerWidth : h > free * 1.6);
      const pad = compact ? 12 : 28;
      const sw = rotated ? s.height : s.width,
        sh = rotated ? s.width : s.height;
      const k = Math.max(1e-4, Math.min((free - pad * 2) / sw, (h - pad * 2) / sh));
      const ox = w - free + (free - sw * k) / 2,
        oy = (h - sh * k) / 2;
      m = rotated ? [0, k, -k, 0, ox + k * s.height, oy] : [k, 0, 0, k, ox, oy];
      moved = false;
      draw();
    };
    const zoomAt = (k: number, px: number, py: number) => {
      const scale = Math.hypot(m[0], m[1]);
      const nk = Math.max(0.01, Math.min(400, scale * k)) / scale;
      m = [m[0] * nk, m[1] * nk, m[2] * nk, m[3] * nk, px + nk * (m[4] - px), py + nk * (m[5] - py)];
      moved = true;
      draw();
    };
    api.current = { zoom: (k) => zoomAt(k, w / 2, h / 2), fit };

    const toWorld = (sx: number, sy: number): [number, number] => {
      const [a, b, c, d, e, f] = m;
      const det = a * d - b * c;
      const x = sx - e,
        y = sy - f;
      return [(d * x - c * y) / det, (-b * x + a * y) / det];
    };
    /** A distance on the screen as a distance on the sheet. */
    const toWorldDelta = (dx: number, dy: number): [number, number] => {
      const [a, b, c, d] = m;
      const det = a * d - b * c;
      return [(d * dx - c * dy) / det, (-b * dx + a * dy) / det];
    };

    const draw = () => {
      cancelAnimationFrame(frame);
      frame = requestAnimationFrame(paint);
    };
    const world = () => ctx.setTransform(m[0] * dpr, m[1] * dpr, m[2] * dpr, m[3] * dpr, m[4] * dpr, m[5] * dpr);

    const tag = (text: string, x: number, y: number, C: typeof DARK) => {
      ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
      ctx.font = '600 12px "Inter Variable", Inter, system-ui, sans-serif';
      const tw = ctx.measureText(text).width + 14;
      const tx = Math.max(4, Math.min(w - tw - 4, x - tw / 2)),
        ty = Math.max(4, Math.min(h - 26, y - 11));
      ctx.fillStyle = C.tag;
      ctx.beginPath();
      ctx.roundRect(tx, ty, tw, 22, 7);
      ctx.fill();
      ctx.fillStyle = C.tagText;
      ctx.textAlign = 'left';
      ctx.textBaseline = 'middle';
      ctx.fillText(text, tx + 7, ty + 11.5);
      world();
    };
    const toScreen = (x: number, y: number): [number, number] => [m[0] * x + m[2] * y + m[4], m[1] * x + m[3] * y + m[5]];

    const paint = () => {
      const C = theme.value === 'light' ? LIGHT : DARK;
      const s = size();
      const n = nested.value;
      const index = currentSheet.value;
      const scale = Math.hypot(m[0], m[1]);
      ctx.setTransform(1, 0, 0, 1, 0, 0);
      ctx.clearRect(0, 0, el.width, el.height);
      world();
      const px = 1 / scale; // one screen pixel, in mm
      ctx.fillStyle = C.sheet;
      ctx.strokeStyle = C.border;
      ctx.lineWidth = 1.5 * px;
      ctx.beginPath();
      ctx.rect(0, 0, s.width, s.height);
      ctx.fill();
      ctx.stroke();
      // The margin, faint.
      const margin = (n ? n.sheet.margin : sheet.value.margin) || 0;
      if (margin > 0 && margin * scale > 3) {
        ctx.setLineDash([4 * px, 4 * px]);
        ctx.strokeStyle = C.margin;
        ctx.lineWidth = px;
        ctx.strokeRect(margin, margin, s.width - 2 * margin, s.height - 2 * margin);
        ctx.setLineDash([]);
      }
      paintZones((n && !stale.value ? n.sheet.zones : sheet.value.zones) ?? [], px, C);
      if (!n) return;
      const plan = step.value === 'cut' && showCutOrder.value && !running.value ? simPlan.value : null;
      const simulating = !!plan && plan.index === index && (simTime.value > 0 || simPlaying.value);
      const colorOf = new Map<string, number>();
      for (const p of parts.value) colorOf.set(p.key, p.color);
      const selPart = selectedPart.value;
      const selItem = selectedItem.value;
      const bad = conflicts.value;
      let usedX = 0;
      const items = n.solution.items;
      for (let i = 0; i < items.length; i++) {
        const it = items[i];
        if (it.sheet !== index) continue;
        const p = n.parts[it.part];
        const key = n.keys[it.part];
        const color = colorOf.get(key) ?? it.part % 3;
        const dragged = drag && drag.index === i;
        ctx.save();
        ctx.translate(it.x + (dragged ? drag!.dx : 0), it.y + (dragged ? drag!.dy : 0));
        ctx.rotate((it.rot * Math.PI) / 180);
        const path = pathOf(p);
        const chosen = !simulating && i === selItem;
        const on = !simulating && (chosen || key === selPart || i === hover);
        if (dragged) ctx.globalAlpha = 0.75;
        ctx.fillStyle = simulating ? C.simFill : on ? lighten(C.fill[color]) : C.fill[color];
        ctx.fill(path, 'evenodd');
        ctx.strokeStyle = bad && bad[i] ? '#ff5d6c' : chosen ? C.chosen : on ? C.on : simulating ? C.simEdge : C.edge[color];
        ctx.lineWidth = (chosen || (bad && bad[i]) ? 2.5 : on ? 2 : 1.2) * px;
        ctx.stroke(path);
        if (p.marks?.length && !simulating) {
          // Bend and marking lines.
          ctx.setLineDash([6 * px, 4 * px]);
          ctx.strokeStyle = C.mark;
          ctx.lineWidth = 1.2 * px;
          for (const k of p.marks) {
            ctx.beginPath();
            for (let q = 0; q + 1 < k.length; q += 2) (q ? ctx.lineTo : ctx.moveTo).call(ctx, k[q], k[q + 1]);
            ctx.stroke();
          }
          ctx.setLineDash([]);
        }
        ctx.restore();
        if (!dragged) usedX = Math.max(usedX, placedBox(p, it).maxX);
      }
      const opt = viewOptions.value;
      if (opt.names && !simulating) paintNames(n, index, scale, C);
      if (opt.sizes && selItem !== null && !simulating && !drag && items[selItem]?.sheet === index) {
        // The size of the chosen part, along its sides as it lies.
        const b = placedBox(n.parts[items[selItem].part], items[selItem]);
        const p0 = toScreen(b.minX, b.minY),
          p1 = toScreen(b.maxX, b.maxY);
        const bottom = Math.max(p0[1], p1[1]);
        tag(`${mm(b.maxX - b.minX)} × ${mm(b.maxY - b.minY)} mm`, (p0[0] + p1[0]) / 2, bottom + 18, C);
      }
      // What is left of the sheet past the parts, if it is worth keeping.
      const remnant = s.width - usedX - n.sheet.spacing;
      if ((!plan || cutExtras.value.remnant) && !simulating && usedX > 0 && remnant > Math.min(100, s.width * 0.05)) {
        const x = usedX + n.sheet.spacing / 2;
        ctx.setLineDash([10 * px, 6 * px]);
        ctx.strokeStyle = C.remnant;
        ctx.lineWidth = 2 * px;
        ctx.beginPath();
        ctx.moveTo(x, 0);
        ctx.lineTo(x, s.height);
        ctx.stroke();
        ctx.setLineDash([]);
        const cx = (x + s.width) / 2,
          cy = s.height / 2;
        const room = (rotated ? s.height : s.width - x) * scale;
        if (room > 120 && (rotated ? (s.width - x) * scale : s.height * scale) > 40) {
          const sx = m[0] * cx + m[2] * cy + m[4],
            sy = m[1] * cx + m[3] * cy + m[5];
          ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
          ctx.fillStyle = C.text;
          ctx.font = '500 13px "Inter Variable", Inter, system-ui, sans-serif';
          ctx.textAlign = 'center';
          ctx.textBaseline = 'middle';
          ctx.fillText(t('Reusable remnant · %1 × %2', num(Math.floor(s.width - x)), num(s.height)), sx, sy);
          world();
        }
      }
      if (plan && plan.index === index) paintPlan(plan, simulating, px, s.height, C);
      paintMeasure(px, C);
    };

    // The cutting: every contour and the travel between them; while simulating, what is done so
    // far, and the head.
    const paintPlan = (plan: NonNullable<typeof simPlan.value>, simulating: boolean, px: number, height: number, C: typeof DARK) => {
      const st = plan.steps;
      const now = simTime.value;
      if (!simulating) {
        let lastX = 0,
          lastY = height;
        ctx.lineWidth = 1.2 * px;
        for (const c of plan.contours) {
          const path = c.path;
          if (path.length < 4) continue;
          ctx.setLineDash([5 * px, 4 * px]);
          ctx.strokeStyle = C.travel;
          ctx.beginPath();
          ctx.moveTo(lastX, lastY);
          ctx.lineTo(path[0], path[1]);
          ctx.stroke();
          ctx.setLineDash([]);
          ctx.strokeStyle = C.path;
          ctx.beginPath();
          ctx.moveTo(path[0], path[1]);
          for (let i = 2; i + 1 < path.length; i += 2) ctx.lineTo(path[i], path[i + 1]);
          ctx.stroke();
          ctx.fillStyle = '#ff6b6b';
          ctx.beginPath();
          ctx.arc(path[0], path[1], 2.5 * px, 0, Math.PI * 2);
          ctx.fill();
          lastX = path[path.length - 2];
          lastY = path[path.length - 1];
        }
        ctx.strokeStyle = C.mark;
        for (const k of plan.marks ?? []) {
          ctx.beginPath();
          for (let i = 0; i + 1 < k.length; i += 2) (i ? ctx.lineTo : ctx.moveTo).call(ctx, k[i], k[i + 1]);
          ctx.stroke();
        }
        return;
      }
      // Done so far: cuts bright, marks yellow, travel faint.
      const cut = new Path2D(),
        mark = new Path2D(),
        travel = new Path2D();
      let headX = 0,
        headY = height,
        kind = STEP_RAPID;
      for (let i = 0; i + 7 < st.length; i += 8) {
        const t0 = st[i + 5],
          t1 = st[i + 6];
        if (t0 > now) break;
        const k = st[i];
        const f = t1 > t0 ? Math.min(1, (now - t0) / (t1 - t0)) : 1;
        const x0 = st[i + 1],
          y0 = st[i + 2];
        const x1 = x0 + (st[i + 3] - x0) * f,
          y1 = y0 + (st[i + 4] - y0) * f;
        const target = k === STEP_CUT ? cut : k === STEP_MARK ? mark : k === STEP_RAPID ? travel : null;
        if (target) {
          target.moveTo(x0, y0);
          target.lineTo(x1, y1);
        }
        headX = x1;
        headY = y1;
        kind = k;
      }
      ctx.lineCap = 'round';
      ctx.setLineDash([4 * px, 4 * px]);
      ctx.strokeStyle = C.simTravel;
      ctx.lineWidth = px;
      ctx.stroke(travel);
      ctx.setLineDash([]);
      ctx.strokeStyle = C.cut;
      ctx.lineWidth = 2.2 * px;
      ctx.stroke(cut);
      ctx.strokeStyle = C.mark;
      ctx.lineWidth = 1.6 * px;
      ctx.stroke(mark);
      // The head: a ring, glowing while it cuts or pierces.
      const hot = kind === STEP_CUT || kind === STEP_PIERCE || kind === STEP_MARK;
      ctx.fillStyle = hot ? 'rgba(255,140,60,.35)' : 'rgba(138,162,255,.25)';
      ctx.beginPath();
      ctx.arc(headX, headY, 10 * px, 0, Math.PI * 2);
      ctx.fill();
      ctx.strokeStyle = hot ? '#ffd2a8' : '#c3d0ff';
      ctx.lineWidth = 2 * px;
      ctx.beginPath();
      ctx.arc(headX, headY, 6 * px, 0, Math.PI * 2);
      ctx.stroke();
      ctx.lineCap = 'butt';
    };

    const paintZones = (zones: { x: number; y: number; w: number; h: number }[], px: number, C: typeof DARK) => {
      for (const z of zones) {
        ctx.save();
        ctx.beginPath();
        ctx.rect(z.x, z.y, z.w, z.h);
        ctx.clip();
        ctx.strokeStyle = C.zone;
        ctx.lineWidth = 2 * px;
        const gap = 10 * px;
        ctx.beginPath();
        for (let k = -z.h; k < z.w; k += gap) {
          ctx.moveTo(z.x + k, z.y + z.h);
          ctx.lineTo(z.x + k + z.h, z.y);
        }
        ctx.stroke();
        ctx.restore();
        ctx.strokeStyle = C.zone;
        ctx.lineWidth = 1.5 * px;
        ctx.strokeRect(z.x, z.y, z.w, z.h);
      }
    };
    /** The name of each part, where it fits; its number where the name does not. */
    const paintNames = (n: NonNullable<typeof nested.value>, index: number, scale: number, C: typeof DARK) => {
      ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
      ctx.textAlign = 'center';
      ctx.textBaseline = 'middle';
      ctx.fillStyle = C.name;
      n.solution.items.forEach((it) => {
        if (it.sheet !== index) return;
        const p = n.parts[it.part];
        const spot = labelSpot(p);
        const a = (it.rot * Math.PI) / 180;
        const [x, y] = toScreen(spot.x * Math.cos(a) - spot.y * Math.sin(a) + it.x, spot.x * Math.sin(a) + spot.y * Math.cos(a) + it.y);
        if (x < -20 || y < -20 || x > w + 20 || y > h + 20) return;
        const onScreen = { ...spot, r: spot.r * scale };
        for (const text of [p.id, String(it.part + 1)]) {
          const f = fitHeight(onScreen, text.length, 8, 15);
          if (!f) continue;
          ctx.font = `600 ${f}px "Inter Variable", Inter, system-ui, sans-serif`;
          ctx.fillText(text, x, y);
          break;
        }
      });
      world();
    };
    // Measuring: two points of the sheet; it catches corners and centres.
    let ruler: [number, number][] = [];
    let ruling = false;
    const catchPoint = (sx: number, sy: number): [number, number] => {
      const [x, y] = toWorld(sx, sy);
      const n = nested.value;
      const scale = Math.hypot(m[0], m[1]);
      let best: [number, number] = [x, y],
        bd = 12 / scale;
      const look = (px: number, py: number) => {
        const d = Math.hypot(px - x, py - y);
        if (d < bd) {
          bd = d;
          best = [px, py];
        }
      };
      const s = size();
      for (const c of [[0, 0], [s.width, 0], [s.width, s.height], [0, s.height]]) look(c[0], c[1]);
      if (n)
        for (const it of n.solution.items) {
          if (it.sheet !== currentSheet.value) continue;
          const p = n.parts[it.part];
          const b = placedBox(p, it);
          if (x < b.minX - bd || x > b.maxX + bd || y < b.minY - bd || y > b.maxY + bd) continue;
          const a = (it.rot * Math.PI) / 180,
            c = Math.cos(a),
            q = Math.sin(a);
          for (const r of [p.outer, ...p.holes]) {
            let cx = 0,
              cy = 0;
            for (let i = 0; i < r.length; i += 2) {
              look(r[i] * c - r[i + 1] * q + it.x, r[i] * q + r[i + 1] * c + it.y);
              cx += r[i];
              cy += r[i + 1];
            }
            if (r !== p.outer) {
              cx /= r.length / 2;
              cy /= r.length / 2;
              look(cx * c - cy * q + it.x, cx * q + cy * c + it.y);
            }
          }
        }
      return best;
    };
    const paintMeasure = (px: number, C: typeof DARK) => {
      if (!viewOptions.value.measure || !ruler.length) return;
      ctx.strokeStyle = C.measure;
      ctx.fillStyle = C.measure;
      ctx.lineWidth = 2 * px;
      if (ruler.length === 2) {
        ctx.beginPath();
        ctx.moveTo(...ruler[0]);
        ctx.lineTo(...ruler[1]);
        ctx.stroke();
      }
      for (const p of ruler) {
        ctx.beginPath();
        ctx.arc(p[0], p[1], 4 * px, 0, Math.PI * 2);
        ctx.fill();
      }
      if (ruler.length === 2) {
        const [a, b] = ruler;
        const dx = Math.abs(b[0] - a[0]),
          dy = Math.abs(b[1] - a[1]);
        const [x, y] = toScreen((a[0] + b[0]) / 2, (a[1] + b[1]) / 2);
        tag(`${mm(Math.hypot(dx, dy))} mm${dx > 0.01 && dy > 0.01 ? `  (${num(dx, 1)} × ${num(dy, 1)})` : ''}`, x, y - 20, C);
      }
    };

    const resize = () => {
      const r = box.getBoundingClientRect();
      dpr = Math.min(3, window.devicePixelRatio || 1);
      w = Math.max(1, r.width);
      h = Math.max(1, r.height);
      el.width = Math.round(w * dpr);
      el.height = Math.round(h * dpr);
      el.style.width = w + 'px';
      el.style.height = h + 'px';
      if (!moved) fit();
      else draw();
    };
    const ro = new ResizeObserver(resize);
    ro.observe(box);

    // Redraw whenever what is shown changes; fit again when the sheet changes size.
    let lastSize = '';
    const stop = effect(() => {
      const s = size();
      void [
        nested.value,
        currentSheet.value,
        parts.value,
        selectedPart.value,
        selectedItem.value,
        conflicts.value,
        step.value,
        showCutOrder.value,
        running.value,
        simPlan.value,
        simTime.value,
        simPlaying.value,
        theme.value,
        viewOptions.value,
        cutExtras.value,
        sheet.value,
      ];
      if (!viewOptions.value.measure) ruler = [];
      const key = s.width + 'x' + s.height;
      if (key !== lastSize) {
        lastSize = key;
        if (w > 1) fit();
      } else draw();
    });

    const hit = (sx: number, sy: number): number => {
      const n = nested.value;
      if (!n) return -1;
      const [x, y] = toWorld(sx, sy);
      const items = n.solution.items;
      for (let i = items.length - 1; i >= 0; i--) {
        const it: Placement = items[i];
        if (it.sheet !== currentSheet.value) continue;
        const p = n.parts[it.part];
        const b = placedBox(p, it);
        if (x < b.minX || x > b.maxX || y < b.minY || y > b.maxY) continue;
        const a = (-it.rot * Math.PI) / 180;
        const dx = x - it.x,
          dy = y - it.y;
        const lx = dx * Math.cos(a) - dy * Math.sin(a),
          ly = dx * Math.sin(a) + dy * Math.cos(a);
        if (probe.isPointInPath(pathOf(p), lx, ly, 'evenodd')) return i;
      }
      return -1;
    };
    const editable = () => !!nested.value && !running.value && !busy.value && step.value !== 'cut';
    const choose = (i: number) => {
      const n = nested.value;
      selectedItem.value = i >= 0 ? i : null;
      selectedPart.value = i >= 0 && n ? n.keys[n.solution.items[i].part] : null;
    };

    // Pointers: one drags the view (or a part), two pinch it.
    const pointers = new Map<number, { x: number; y: number }>();
    let downAt: { x: number; y: number; t: number; item: number } | null = null;
    let travelled = 0;
    const local = (e: PointerEvent | WheelEvent | MouseEvent) => {
      const r = el.getBoundingClientRect();
      return { x: e.clientX - r.left, y: e.clientY - r.top };
    };
    const onDown = (e: PointerEvent) => {
      el.setPointerCapture(e.pointerId);
      el.focus({ preventScroll: true });
      const p = local(e);
      pointers.set(e.pointerId, p);
      if (pointers.size === 1 && viewOptions.value.measure && e.button === 0) {
        ruler = [catchPoint(p.x, p.y)];
        ruling = true;
        draw();
        return;
      }
      if (ruling) {
        ruling = false;
        ruler = [];
      }
      if (pointers.size === 1) {
        const i = editable() ? hit(p.x, p.y) : -1;
        // With a mouse any part is dragged; with a finger, the one chosen (else the sheet moves).
        const grab = i >= 0 && (e.pointerType === 'mouse' || i === selectedItem.value) ? i : -1;
        downAt = { ...p, t: performance.now(), item: grab };
        travelled = 0;
      } else {
        drag = null; // a second finger: pinch, not drag
        if (downAt) downAt.item = -1;
      }
    };
    const onMove = (e: PointerEvent) => {
      const p = local(e);
      if (ruling && pointers.size === 1) {
        ruler = [ruler[0], catchPoint(p.x, p.y)];
        draw();
        return;
      }
      const prev = pointers.get(e.pointerId);
      if (!prev) {
        if (viewOptions.value.measure) {
          el.style.cursor = 'crosshair';
          return;
        }
        if (e.pointerType === 'mouse') {
          const i = hit(p.x, p.y);
          if (i !== hover) {
            hover = i;
            el.style.cursor = i >= 0 ? (editable() ? 'move' : 'pointer') : 'grab';
            const n = nested.value;
            el.title = i >= 0 && n ? n.parts[n.solution.items[i].part].id : '';
            draw();
          }
        }
        return;
      }
      if (pointers.size === 1) {
        const ddx = p.x - prev.x,
          ddy = p.y - prev.y;
        travelled += Math.abs(ddx) + Math.abs(ddy);
        pointers.set(e.pointerId, p);
        if (downAt && downAt.item >= 0) {
          if (travelled > 4) {
            const [dx, dy] = toWorldDelta(p.x - downAt.x, p.y - downAt.y);
            drag = { index: downAt.item, dx, dy };
            draw();
          }
          return;
        }
        m[4] += ddx;
        m[5] += ddy;
        moved = true;
        draw();
      } else if (pointers.size === 2) {
        const [a, b] = [...pointers.entries()];
        const other = a[0] === e.pointerId ? b[1] : a[1];
        const d0 = Math.hypot(prev.x - other.x, prev.y - other.y);
        const d1 = Math.hypot(p.x - other.x, p.y - other.y);
        const mx0 = (prev.x + other.x) / 2,
          my0 = (prev.y + other.y) / 2;
        const mx1 = (p.x + other.x) / 2,
          my1 = (p.y + other.y) / 2;
        m[4] += mx1 - mx0;
        m[5] += my1 - my0;
        pointers.set(e.pointerId, p);
        travelled += 100;
        if (d0 > 0) zoomAt(d1 / d0, mx1, my1);
      }
    };
    const onUp = (e: PointerEvent) => {
      const p = local(e);
      const single = pointers.size === 1;
      pointers.delete(e.pointerId);
      if (ruling) {
        ruling = false;
        if (ruler.length < 2) ruler = [];
        draw();
        return;
      }
      if (drag) {
        const d = drag;
        drag = null;
        const it = nested.value?.solution.items[d.index];
        if (it && e.type === 'pointerup') {
          choose(d.index);
          moveItem(d.index, it.x + d.dx, it.y + d.dy).then(() => draw());
        }
        draw();
      } else if (single && downAt && travelled < 6 && performance.now() - downAt.t < 600) {
        choose(hit(p.x, p.y));
      }
      if (!pointers.size) downAt = null;
    };
    const onWheel = (e: WheelEvent) => {
      e.preventDefault();
      const p = local(e);
      const k = Math.exp(-e.deltaY * (e.deltaMode === 1 ? 0.05 : 0.0015));
      zoomAt(k, p.x, p.y);
    };
    const onKey = (e: KeyboardEvent) => {
      const sel = selectedItem.value;
      if (sel !== null && editable()) {
        const stepMm = e.shiftKey ? 10 : 1;
        // Arrows move the part on the sheet as it looks on the screen.
        const arrow = (sx: number, sy: number) => {
          const [dx, dy] = toWorldDelta(sx, sy);
          const len = Math.hypot(dx, dy) || 1;
          nudge(sel, (dx / len) * stepMm, (dy / len) * stepMm);
          e.preventDefault();
        };
        if (e.key === 'ArrowLeft') return arrow(-1, 0);
        if (e.key === 'ArrowRight') return arrow(1, 0);
        if (e.key === 'ArrowUp') return arrow(0, -1);
        if (e.key === 'ArrowDown') return arrow(0, 1);
        if (e.key === 'r' || e.key === 'R') return turnItem(sel, e.shiftKey ? -90 : 90);
        if (e.key === 'Delete' || e.key === 'Backspace') {
          e.preventDefault();
          return removeItem(sel);
        }
      }
      if (e.key === 'Escape') {
        choose(-1);
        ruler = [];
        if (viewOptions.value.measure) viewOptions.value = { ...viewOptions.value, measure: false };
      }
      else if (e.key === '+' || e.key === '=') zoomAt(1.25, w / 2, h / 2);
      else if (e.key === '-') zoomAt(0.8, w / 2, h / 2);
      else if (e.key === '0') fit();
    };
    el.addEventListener('pointerdown', onDown);
    el.addEventListener('pointermove', onMove);
    el.addEventListener('pointerup', onUp);
    el.addEventListener('pointercancel', onUp);
    el.addEventListener('wheel', onWheel, { passive: false });
    el.addEventListener('dblclick', fit);
    el.addEventListener('keydown', onKey);
    el.addEventListener('pointerleave', () => {
      if (hover >= 0) {
        hover = -1;
        draw();
      }
    });
    return () => {
      stop();
      ro.disconnect();
      cancelAnimationFrame(frame);
    };
  }, [compact, insetLeft]);

  return (
    <div class="view" ref={host}>
      <canvas ref={canvas} tabIndex={0} role="img" aria-label={t('The nested sheet')} />
      <div class={compact ? 'viewtools viewtools-compact' : 'viewtools'} role="toolbar" aria-label={t('View')}>
        <button type="button" aria-pressed={viewOptions.value.names} title={t('Names on the parts (N)')} aria-label={t('Names on the parts')} onClick={() => (viewOptions.value = { ...viewOptions.value, names: !viewOptions.value.names })}>
          <IconTag size={18} />
        </button>
        <button type="button" aria-pressed={viewOptions.value.measure} title={t('Measure (M)')} aria-label={t('Measure')} onClick={() => (viewOptions.value = { ...viewOptions.value, measure: !viewOptions.value.measure })}>
          <IconRuler size={18} />
        </button>
      </div>
      <div class={compact ? 'zoom zoom-compact' : 'zoom'}>
        {!compact && (
          <button aria-label={t('Zoom out')} title={t('Zoom out')} onClick={() => api.current?.zoom(0.8)}>
            <IconMinus size={18} />
          </button>
        )}
        <button aria-label={t('Fit the sheet to the screen')} title={t('Fit')} onClick={() => api.current?.fit()} class="zoom-fit">
          {compact ? <IconFit /> : t('Fit')}
        </button>
        {!compact && (
          <button aria-label={t('Zoom in')} title={t('Zoom in')} onClick={() => api.current?.zoom(1.25)}>
            <IconPlus size={18} />
          </button>
        )}
      </div>
    </div>
  );
}

function lighten(hex: string) {
  const v = parseInt(hex.slice(1), 16);
  const f = (c: number) => Math.min(255, Math.round(c + (255 - c) * 0.25));
  return `rgb(${f(v >> 16)},${f((v >> 8) & 255)},${f(v & 255)})`;
}
