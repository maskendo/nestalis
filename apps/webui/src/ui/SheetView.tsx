// The sheet and its parts on a canvas: drag to move, wheel or pinch to zoom, double click to fit.
// On a tall screen a wide sheet is shown turned a quarter, so it fills the screen.
import { effect } from '@preact/signals';
import { useEffect, useRef } from 'preact/hooks';
import type { EnginePart, Placement } from '../engine/types';
import { partPath, placedBox } from '../geometry';
import { num, t } from '../i18n';
import { currentSheet, cutPaths, nested, parts, running, selectedPart, sheet, showCutOrder, step } from '../state';
import { IconFit, IconMinus, IconPlus } from './icons';

const FILL = ['#3a57c8', '#6a4cc6', '#26798d'];
const EDGE = ['#8aa2ff', '#ad94ff', '#67cbe0'];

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

    const draw = () => {
      cancelAnimationFrame(frame);
      frame = requestAnimationFrame(paint);
    };

    const paint = () => {
      const s = size();
      const n = nested.value;
      const index = currentSheet.value;
      const scale = Math.hypot(m[0], m[1]);
      ctx.setTransform(1, 0, 0, 1, 0, 0);
      ctx.clearRect(0, 0, el.width, el.height);
      ctx.setTransform(m[0] * dpr, m[1] * dpr, m[2] * dpr, m[3] * dpr, m[4] * dpr, m[5] * dpr);
      const px = 1 / scale; // one screen pixel, in mm
      ctx.fillStyle = '#1b2230';
      ctx.strokeStyle = '#3b465b';
      ctx.lineWidth = 1.5 * px;
      ctx.beginPath();
      ctx.rect(0, 0, s.width, s.height);
      ctx.fill();
      ctx.stroke();
      // The margin, faint.
      const margin = (n ? n.sheet.margin : sheet.value.margin) || 0;
      if (margin > 0 && margin * scale > 3) {
        ctx.setLineDash([4 * px, 4 * px]);
        ctx.strokeStyle = '#2c3548';
        ctx.lineWidth = px;
        ctx.strokeRect(margin, margin, s.width - 2 * margin, s.height - 2 * margin);
        ctx.setLineDash([]);
      }
      if (!n) return;
      const colorOf = new Map<string, number>();
      for (const p of parts.value) colorOf.set(p.key, p.color);
      const sel = selectedPart.value;
      let usedX = 0;
      const items = n.solution.items;
      for (let i = 0; i < items.length; i++) {
        const it = items[i];
        if (it.sheet !== index) continue;
        const p = n.parts[it.part];
        const key = n.keys[it.part];
        const color = colorOf.get(key) ?? it.part % 3;
        const a = (it.rot * Math.PI) / 180;
        ctx.save();
        ctx.translate(it.x, it.y);
        ctx.rotate(a);
        const path = pathOf(p);
        const on = key === sel || i === hover;
        ctx.fillStyle = on ? lighten(FILL[color]) : FILL[color];
        ctx.fill(path, 'evenodd');
        ctx.strokeStyle = on ? '#ffffff' : EDGE[color];
        ctx.lineWidth = (on ? 2 : 1.2) * px;
        ctx.stroke(path);
        ctx.restore();
        usedX = Math.max(usedX, placedBox(p, it).maxX);
      }
      // What is left of the sheet past the parts, if it is worth keeping.
      const remnant = s.width - usedX - n.sheet.spacing;
      if (usedX > 0 && remnant > Math.min(100, s.width * 0.05)) {
        const x = usedX + n.sheet.spacing / 2;
        ctx.setLineDash([10 * px, 6 * px]);
        ctx.strokeStyle = '#e0a64a';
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
          ctx.fillStyle = '#7f8aa0';
          ctx.font = '500 13px "Inter Variable", Inter, system-ui, sans-serif';
          ctx.textAlign = 'center';
          ctx.textBaseline = 'middle';
          ctx.fillText(t('Reusable remnant · %1 × %2', num(Math.floor(s.width - x)), num(s.height)), sx, sy);
          ctx.setTransform(m[0] * dpr, m[1] * dpr, m[2] * dpr, m[3] * dpr, m[4] * dpr, m[5] * dpr);
        }
      }
      // The cutting order: each contour in turn, and the travel between them.
      const cp = cutPaths.value;
      if (step.value === 'cut' && showCutOrder.value && cp && cp.sheet === index && !running.value) {
        let lastX = 0,
          lastY = s.height;
        ctx.lineWidth = 1.2 * px;
        cp.paths.forEach((path) => {
          if (path.length < 4) return;
          ctx.setLineDash([5 * px, 4 * px]);
          ctx.strokeStyle = 'rgba(224,166,74,.75)';
          ctx.beginPath();
          ctx.moveTo(lastX, lastY);
          ctx.lineTo(path[0], path[1]);
          ctx.stroke();
          ctx.setLineDash([]);
          ctx.strokeStyle = 'rgba(255,255,255,.9)';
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
        });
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
      void [nested.value, currentSheet.value, parts.value, selectedPart.value, cutPaths.value, step.value, showCutOrder.value, running.value];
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

    // Pointers: one drags the view, two pinch it.
    const pointers = new Map<number, { x: number; y: number }>();
    let downAt: { x: number; y: number; t: number } | null = null;
    let travelled = 0;
    const local = (e: PointerEvent | WheelEvent | MouseEvent) => {
      const r = el.getBoundingClientRect();
      return { x: e.clientX - r.left, y: e.clientY - r.top };
    };
    const onDown = (e: PointerEvent) => {
      el.setPointerCapture(e.pointerId);
      const p = local(e);
      pointers.set(e.pointerId, p);
      if (pointers.size === 1) {
        downAt = { ...p, t: performance.now() };
        travelled = 0;
      }
    };
    const onMove = (e: PointerEvent) => {
      const p = local(e);
      const prev = pointers.get(e.pointerId);
      if (!prev) {
        if (e.pointerType === 'mouse') {
          const i = hit(p.x, p.y);
          if (i !== hover) {
            hover = i;
            el.style.cursor = i >= 0 ? 'pointer' : 'grab';
            const n = nested.value;
            el.title = i >= 0 && n ? n.parts[n.solution.items[i].part].id : '';
            draw();
          }
        }
        return;
      }
      if (pointers.size === 1) {
        m[4] += p.x - prev.x;
        m[5] += p.y - prev.y;
        travelled += Math.abs(p.x - prev.x) + Math.abs(p.y - prev.y);
        moved = true;
        pointers.set(e.pointerId, p);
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
      if (single && downAt && travelled < 6 && performance.now() - downAt.t < 500) {
        const i = hit(p.x, p.y);
        const n = nested.value;
        selectedPart.value = i >= 0 && n ? n.keys[n.solution.items[i].part] : null;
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
      if (e.key === '+' || e.key === '=') zoomAt(1.25, w / 2, h / 2);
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
