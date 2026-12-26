// The library of shapes: the same forty as the desktop program (apps/gui/PartLibrary.cpp), with
// the same measures, checks and names. Built in the page, so the preview follows every key.
import { circle } from './geometry';
import { t } from './i18n';

type Pt = [number, number];
export interface Outline {
  outer: Float64Array;
  holes: Float64Array[];
}
export interface ShapeParam {
  name: string;
  min: number;
  max: number;
  value: number;
  unit: 'mm' | '°' | '';
}
export interface Shape {
  id: string;
  group: string;
  name: string;
  description: string;
  params: ShapeParam[];
  build: (v: number[]) => Outline;
  check: (v: number[]) => string;
  part: (v: number[]) => string;
}

export const GROUPS = ['Plates', 'Round', 'Flanges and joints', 'Profiles and stiffeners', 'Mechanical', 'Decoration and signs'];

const PI = Math.PI;
const mm = (name: string, min: number, max: number, value: number): ShapeParam => ({ name, min, max, value, unit: 'mm' });
const count = (name: string, min: number, max: number, value: number): ShapeParam => ({ name, min, max, value, unit: '' });
const n0 = (v: number) => String(Math.round(v));
const flat = (pts: Pt[]) => Float64Array.from(pts.flat());
const only = (pts: Pt[]): Outline => ({ outer: flat(pts), holes: [] });
const disc = (cx: number, cy: number, d: number) => circle(d, cx, cy);
const holes = (...list: (Float64Array | false | null)[]) => list.filter(Boolean) as Float64Array[];
/** Steps for an arc within 0.02 mm of the true curve. */
const steps = (r: number, sweep: number) => Math.max(4, Math.min(720, Math.ceil(Math.abs(sweep) / (2 * Math.acos(Math.max(-1, 1 - 0.02 / Math.max(r, 0.1)))))));
function arc(cx: number, cy: number, r: number, a0: number, a1: number, n = steps(r, a1 - a0)): Pt[] {
  return Array.from({ length: n + 1 }, (_, i) => {
    const a = a0 + ((a1 - a0) * i) / n;
    return [cx + r * Math.cos(a), cy + r * Math.sin(a)] as Pt;
  });
}
/** A rectangle with its corners rounded (r limited to what fits). */
export function roundRect(w: number, h: number, r: number, x = 0, y = 0): Float64Array {
  const q = Math.max(0, Math.min(r, Math.min(w, h) / 2));
  if (q <= 0) return flat([[x, y], [x + w, y], [x + w, y + h], [x, y + h]]);
  return flat([
    ...arc(x + q, y + q, q, PI, 1.5 * PI),
    ...arc(x + w - q, y + q, q, 1.5 * PI, 2 * PI),
    ...arc(x + w - q, y + h - q, q, 0, 0.5 * PI),
    ...arc(x + q, y + h - q, q, 0.5 * PI, PI),
  ]);
}
export const slotRing = (cx: number, cy: number, length: number, width: number) => {
  const l = Math.max(length, width);
  return roundRect(l, width, width / 2, cx - l / 2, cy - width / 2);
};
function hull(pts: Pt[]): Pt[] {
  const p = [...pts].sort((a, b) => a[0] - b[0] || a[1] - b[1]);
  const cross = (o: Pt, a: Pt, b: Pt) => (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]);
  const half = (list: Pt[]) => {
    const h: Pt[] = [];
    for (const q of list) {
      while (h.length >= 2 && cross(h[h.length - 2], h[h.length - 1], q) <= 0) h.pop();
      h.push(q);
    }
    h.pop();
    return h;
  };
  return [...half(p), ...half([...p].reverse())];
}
const ring = (cx: number, cy: number, r: number): Pt[] => {
  const n = Math.max(96, steps(r, 2 * PI));
  return arc(cx, cy, r, 0, 2 * PI, n).slice(0, n);
};
const spread = (length: number, n: number) => (n > 1 ? length / (n - 1) : 0);
const ok = () => '';

const S = (
  group: number,
  id: string,
  name: string,
  description: string,
  params: ShapeParam[],
  build: Shape['build'],
  check: Shape['check'],
  part: Shape['part'],
): Shape => ({ id, group: GROUPS[group], name, description, params, build, check, part });

export const SHAPES: Shape[] = [
  // ------------------------------------------------------------------ plates
  S(0, 'rect', 'Rectangle', 'Rectangular plate, with rounded corners if you like.',
    [mm('Width', 1, 6000, 200), mm('Height', 1, 6000, 100), mm('Corner radius', 0, 1000, 10)],
    (v) => ({ outer: roundRect(v[0], v[1], v[2]), holes: [] }),
    (v) => (v[2] * 2 > Math.min(v[0], v[1]) + 1e-9 ? t('The radius does not fit: at most half of the short side.') : ''),
    (v) => t('plate_%1x%2', n0(v[0]), n0(v[1]))),
  S(0, 'rect_holes', 'Plate with a grid of holes', 'Plate with rows and columns of holes: splice plates, joint plates, bolted covers.',
    [mm('Width', 10, 6000, 300), mm('Height', 10, 6000, 200), mm('Corner radius', 0, 500, 5), count('Hole columns', 1, 100, 4), count('Hole rows', 1, 100, 3), mm('Hole Ø', 1, 500, 13), mm('Distance from centre to edge', 1, 1000, 30)],
    (v) => {
      const sx = spread(v[0] - 2 * v[6], v[3]), sy = spread(v[1] - 2 * v[6], v[4]);
      const h: Float64Array[] = [];
      for (let i = 0; i < v[3]; i++) for (let j = 0; j < v[4]; j++) h.push(disc(v[3] === 1 ? v[0] / 2 : v[6] + i * sx, v[4] === 1 ? v[1] / 2 : v[6] + j * sy, v[5]));
      return { outer: roundRect(v[0], v[1], v[2]), holes: h };
    },
    (v) => {
      if (v[6] - v[5] / 2 < 1) return t('The holes go out over the edge.');
      if ((v[3] > 1 && spread(v[0] - 2 * v[6], v[3]) < v[5] + 1) || (v[4] > 1 && spread(v[1] - 2 * v[6], v[4]) < v[5] + 1)) return t('The holes touch: fewer holes, or smaller ones.');
      return v[2] * 2 > Math.min(v[0], v[1]) ? t('The radius does not fit.') : '';
    },
    (v) => t('plate_%1x%2_%3h', n0(v[0]), n0(v[1]), v[3] * v[4])),
  S(0, 'slot_plate', 'Plate with slots', 'Plate with four slots in the corners, to adjust its position when bolting it.',
    [mm('Width', 20, 6000, 220), mm('Height', 20, 6000, 140), mm('Corner radius', 0, 500, 6), mm('Slot length', 1, 1000, 30), mm('Slot width', 1, 200, 11), mm('Distance from centre to edge', 1, 1000, 22)],
    (v) => {
      const cx = v[5] + Math.max(v[3], v[4]) / 2;
      return { outer: roundRect(v[0], v[1], v[2]), holes: [cx, v[0] - cx].flatMap((x) => [v[5], v[1] - v[5]].map((y) => slotRing(x, y, v[3], v[4]))) };
    },
    (v) => {
      if (v[5] - v[4] / 2 < 1) return t('The slots go out over the edge.');
      if (v[0] - 2 * (v[5] + Math.max(v[3], v[4])) < 2 || v[1] - 2 * v[5] < v[4] + 2) return t('The slots touch: the plate is small.');
      return v[2] * 2 > Math.min(v[0], v[1]) ? t('The radius does not fit.') : '';
    },
    (v) => t('slotted_plate_%1x%2', n0(v[0]), n0(v[1]))),
  S(0, 'chamfer_rect', 'Chamfered plate', 'Rectangle with the four corners cut at 45°, and a centre hole if you like.',
    [mm('Width', 2, 6000, 200), mm('Height', 2, 6000, 120), mm('Chamfer', 0, 1000, 20), mm('Centre hole (Ø, 0 = none)', 0, 6000, 0)],
    ([w, h, c, d]) => ({
      outer: flat(c > 0 ? [[c, 0], [w - c, 0], [w, c], [w, h - c], [w - c, h], [c, h], [0, h - c], [0, c]] : [[0, 0], [w, 0], [w, h], [0, h]]),
      holes: holes(d > 0 && disc(w / 2, h / 2, d)),
    }),
    (v) => (v[2] * 2 >= Math.min(v[0], v[1]) ? t('The chamfer is too big.') : v[3] > Math.min(v[0], v[1]) - 4 ? t('The hole does not fit.') : ''),
    (v) => t('chamfered_plate_%1x%2', n0(v[0]), n0(v[1]))),
  S(0, 'baseplate', 'Base plate', 'Rectangular plate with a hole in each corner (for anchors).',
    [mm('Width', 10, 6000, 250), mm('Height', 10, 6000, 250), mm('Corner radius', 0, 500, 10), mm('Hole Ø', 1, 200, 18), mm('Distance from centre to edge', 1, 1000, 30), mm('Centre hole (Ø, 0 = none)', 0, 3000, 0)],
    (v) => ({
      outer: roundRect(v[0], v[1], v[2]),
      holes: holes(...[v[4], v[0] - v[4]].flatMap((x) => [v[4], v[1] - v[4]].map((y) => disc(x, y, v[3]))), v[5] > 0 && disc(v[0] / 2, v[1] / 2, v[5])),
    }),
    (v) => {
      if (v[4] - v[3] / 2 < 1) return t('The holes go out over the edge.');
      if (v[0] - 2 * v[4] < v[3] + 1 || v[1] - 2 * v[4] < v[3] + 1) return t('The holes touch: the plate is small for that edge distance.');
      if (v[5] > 0 && v[5] > Math.min(v[0], v[1]) - 2 * v[4] - v[3] - 2) return t('The centre hole touches the corner ones.');
      return v[2] * 2 > Math.min(v[0], v[1]) ? t('The radius does not fit.') : '';
    },
    (v) => t('base_plate_%1x%2', n0(v[0]), n0(v[1]))),
  S(0, 'frame', 'Frame', 'Rectangular frame (a plate with a window): frames, access covers, trims.',
    [mm('Width', 10, 6000, 400), mm('Height', 10, 6000, 300), mm('Frame width', 1, 3000, 40), mm('Outer radius', 0, 1000, 0), mm('Inner radius', 0, 1000, 0)],
    (v) => ({ outer: roundRect(v[0], v[1], v[3]), holes: [roundRect(v[0] - 2 * v[2], v[1] - 2 * v[2], v[4], v[2], v[2])] }),
    (v) => {
      if (2 * v[2] >= Math.min(v[0], v[1]) - 2) return t('The frame is wider than half the plate: there is no window left.');
      return v[3] * 2 > Math.min(v[0], v[1]) || v[4] * 2 > Math.min(v[0], v[1]) - 2 * v[2] ? t('The radius does not fit.') : '';
    },
    (v) => t('frame_%1x%2', n0(v[0]), n0(v[1]))),
  S(0, 'perforated', 'Perforated sheet', 'Round holes in a staggered pattern (at 60°): ventilation grilles, filters, guards.',
    [mm('Width', 10, 6000, 300), mm('Height', 10, 6000, 200), mm('Hole Ø', 1, 200, 8), mm('Centre pitch', 1, 500, 14), mm('Margin without holes', 0, 1000, 15)],
    (v) => {
      const row = (v[3] * Math.sqrt(3)) / 2, lo = v[4] + v[2] / 2;
      const h: Float64Array[] = [];
      let k = 0;
      for (let y = lo; y <= v[1] - lo + 1e-9; y += row, k++) for (let x = lo + (k % 2 ? v[3] / 2 : 0); x <= v[0] - lo + 1e-9; x += v[3]) h.push(disc(x, y, v[2]));
      return { outer: roundRect(v[0], v[1], 0), holes: h };
    },
    (v) => {
      if (v[3] < v[2] + 1) return t('The pitch must be greater than the Ø: the holes touch.');
      if (2 * v[4] + v[2] > Math.min(v[0], v[1])) return t('The margin leaves no room for any hole.');
      return (((v[0] - 2 * v[4]) / v[3]) * (v[1] - 2 * v[4])) / (v[3] * 0.866) > 20000 ? t('There are more than 20 000 holes: use a bigger pitch.') : '';
    },
    (v) => t('perforated_%1x%2_d%3', n0(v[0]), n0(v[1]), n0(v[2]))),
  S(0, 'trapezoid', 'Trapezoid', 'Four sides, two of them parallel: hoppers, skirts, transition pieces.',
    [mm('Long base', 2, 6000, 200), mm('Short base', 1, 6000, 120), mm('Height', 1, 6000, 100), mm('Offset of the short base', -3000, 3000, 0)],
    (v) => {
      const x0 = (v[0] - v[1]) / 2 + v[3];
      return only([[0, v[2]], [v[0], v[2]], [x0 + v[1], 0], [x0, 0]]);
    },
    (v) => (Math.abs(v[3]) > v[0] ? t('The offset is too big.') : ''),
    (v) => t('trapezoid_%1_%2x%3', n0(v[0]), n0(v[1]), n0(v[2]))),
  S(0, 'triangle', 'Triangle', 'Any triangle from its base, its height and where the apex falls.',
    [mm('Base', 2, 6000, 200), mm('Height', 2, 6000, 150), mm('Apex from the left', -3000, 6000, 100)],
    (v) => only([[0, v[1]], [v[0], v[1]], [v[2], 0]]), ok, (v) => t('triangle_%1x%2', n0(v[0]), n0(v[1]))),
  // ------------------------------------------------------------------ round
  S(1, 'washer', 'Washer', 'Disc with a centred hole.', [mm('Outer Ø', 2, 3000, 60), mm('Inner Ø', 0, 3000, 25)],
    (v) => ({ outer: disc(v[0] / 2, v[0] / 2, v[0]), holes: holes(v[1] > 0 && disc(v[0] / 2, v[0] / 2, v[1])) }),
    (v) => (v[1] >= v[0] - 1 ? t('The inner Ø must be smaller than the outer one.') : ''),
    (v) => t('washer_%1x%2', n0(v[0]), n0(v[1]))),
  S(1, 'split_washer', 'Open washer (C)', 'Washer with a slot to the edge: fits and comes off without dismounting the shaft.',
    [mm('Outer Ø', 4, 3000, 50), mm('Inner Ø', 1, 3000, 20), mm('Gap width', 0.5, 3000, 16)],
    (v) => {
      const R = v[0] / 2, r = v[1] / 2, a = Math.asin(v[2] / 2 / R), b = Math.asin(Math.min(1, v[2] / 2 / r));
      return only([...arc(R, R, R, -PI / 2 + a, 1.5 * PI - a), ...arc(R, R, r, 1.5 * PI - b, -PI / 2 + b)]);
    },
    (v) => (v[1] >= v[0] - 2 ? t('The inner Ø must be smaller than the outer one.') : v[2] > v[1] ? t('The slot cannot be wider than the hole.') : ''),
    (v) => t('washer_C_%1x%2', n0(v[0]), n0(v[1]))),
  S(1, 'ellipse', 'Ellipse', 'Oval, with a centred hole if you like.',
    [mm('Width', 2, 6000, 200), mm('Height', 2, 6000, 120), mm('Centre hole (Ø, 0 = none)', 0, 6000, 0)],
    (v) => {
      const n = Math.max(48, steps(Math.max(v[0], v[1]) / 2, 2 * PI) * 2);
      return { outer: flat(Array.from({ length: n }, (_, i) => [(v[0] / 2) * (1 + Math.cos((2 * PI * i) / n)), (v[1] / 2) * (1 + Math.sin((2 * PI * i) / n))] as Pt)), holes: holes(v[2] > 0 && disc(v[0] / 2, v[1] / 2, v[2])) };
    },
    (v) => (v[2] > Math.min(v[0], v[1]) - 4 ? t('The hole does not fit.') : ''),
    (v) => t('ellipse_%1x%2', n0(v[0]), n0(v[1]))),
  S(1, 'half_disc', 'Semicircle', 'Half disc, with a hole if you like: covers, end caps, lugs.', [mm('Ø', 4, 6000, 200), mm('Hole (Ø, 0 = none)', 0, 3000, 0)],
    (v) => ({ outer: flat(arc(v[0] / 2, v[0] / 2, v[0] / 2, PI, 2 * PI)), holes: holes(v[1] > 0 && disc(v[0] / 2, (v[0] / 2) * 0.55, v[1])) }),
    (v) => (v[1] > v[0] * 0.35 ? t('The hole does not fit.') : ''),
    (v) => t('semicircle_%1', n0(v[0]))),
  S(1, 'eccentric', 'Eccentric', 'Disc with the hole off centre: cams, tensioners, adjustable stops.', [mm('Ø', 4, 3000, 120), mm('Eccentricity', 0, 1500, 15), mm('Hole Ø', 1, 3000, 25)],
    (v) => ({ outer: disc(v[0] / 2, v[0] / 2, v[0]), holes: [disc(v[0] / 2 + v[1], v[0] / 2, v[2])] }),
    (v) => (v[1] + v[2] / 2 > v[0] / 2 - 3 ? t('The hole goes out: less eccentricity, or a bigger disc.') : ''),
    (v) => t('eccentric_%1_e%2', n0(v[0]), n0(v[1]))),
  S(1, 'spoked', 'Lightened wheel', 'Disc with spokes: rim, hub and windows between the spokes (flywheels, pulleys, decoration).',
    [mm('Outer Ø', 20, 6000, 300), mm('Rim width', 1, 1000, 25), mm('Hub Ø', 2, 3000, 80), mm('Shaft Ø (0 = none)', 0, 3000, 30), count('Spokes', 2, 24, 5), mm('Spoke width', 1, 500, 25)],
    (v) => {
      const c = v[0] / 2, ro = c - v[1], ri = v[2] / 2, n = v[4];
      const dOut = Math.asin(Math.min(1, v[5] / 2 / ro)), dIn = Math.asin(Math.min(1, v[5] / 2 / ri));
      const h = holes(v[3] > 0 && disc(c, c, v[3]));
      for (let i = 0; i < n; i++) {
        const a0 = (2 * PI * i) / n - PI / 2, a1 = (2 * PI * (i + 1)) / n - PI / 2;
        h.push(flat([...arc(c, c, ro, a0 + dOut, a1 - dOut), ...arc(c, c, ri, a1 - dIn, a0 + dIn)]));
      }
      return { outer: disc(c, c, v[0]), holes: h };
    },
    (v) => {
      const ro = v[0] / 2 - v[1], ri = v[2] / 2;
      if (ro - ri < 8) return t('There is no room left for the windows: a smaller rim or hub.');
      if (v[3] > v[2] - 6) return t('The shaft is too big for the hub.');
      return v[5] / 2 >= ri || 2 * Math.asin(v[5] / 2 / ri) * v[4] > 2 * PI * 0.85 ? t('The spokes do not fit in the hub: fewer spokes, narrower ones, or a bigger hub.') : '';
    },
    (v) => t('wheel_%1_%2s', n0(v[0]), v[4])),
  S(1, 'arc', 'Ring sector', 'Piece of a ring: for shells, split flanges or sign arcs.',
    [mm('Outer radius', 5, 6000, 200), mm('Inner radius', 0, 6000, 150), { name: 'Angle', min: 1, max: 359, value: 90, unit: '°' }],
    (v) => {
      const a = (v[2] * PI) / 360;
      return only([...arc(0, 0, v[0], -PI / 2 - a, -PI / 2 + a), ...(v[1] > 0 ? arc(0, 0, v[1], -PI / 2 + a, -PI / 2 - a) : ([[0, 0]] as Pt[]))]);
    },
    (v) => (v[1] >= v[0] - 1 ? t('The inner radius must be smaller than the outer one.') : ''),
    (v) => t('sector_R%1_%2deg', n0(v[0]), n0(v[2]))),
  S(1, 'polygon', 'Regular polygon', 'Hexagon, octagon… with an optional centre hole.', [count('Sides', 3, 64, 6), mm('Ø across corners', 2, 6000, 100), mm('Centre hole (Ø, 0 = none)', 0, 6000, 0)],
    (v) => ({
      outer: flat(Array.from({ length: v[0] }, (_, i) => {
        const a = (2 * PI * i) / v[0] - PI / 2 + (v[0] % 2 === 0 ? PI / v[0] : 0);
        return [(v[1] / 2) * (1 + Math.cos(a)), (v[1] / 2) * (1 + Math.sin(a))] as Pt;
      })),
      holes: holes(v[2] > 0 && disc(v[1] / 2, v[1] / 2, v[2])),
    }),
    (v) => (v[2] >= v[1] * Math.cos(PI / v[0]) - 1 ? t('The hole does not fit.') : ''),
    (v) => t('polygon_%1s_%2', v[0], n0(v[1]))),
  // ------------------------------------------------------------------ flanges and joints
  S(2, 'flange', 'Flange', 'Disc with a centre hole and bolt holes on a circle.',
    [mm('Outer Ø', 10, 3000, 160), mm('Inner Ø', 0, 3000, 80), mm('Bolt circle Ø', 1, 3000, 125), count('Number of bolts', 0, 64, 6), mm('Hole Ø', 1, 200, 13)],
    (v) => {
      const c = v[0] / 2;
      return {
        outer: disc(c, c, v[0]),
        holes: holes(v[1] > 0 && disc(c, c, v[1]), ...Array.from({ length: v[3] }, (_, i) => {
          const a = (2 * PI * i) / v[3] - PI / 2;
          return disc(c + (v[2] / 2) * Math.cos(a), c + (v[2] / 2) * Math.sin(a), v[4]);
        })),
      };
    },
    (v) => {
      if (v[1] >= v[0] - 1) return t('The inner Ø must be smaller than the outer one.');
      if (v[3] > 0 && (v[2] + v[4] > v[0] - 2 || v[2] - v[4] < v[1] + 2)) return t('The holes do not fit between the centre hole and the edge.');
      return v[3] > 1 && v[2] * Math.sin(PI / v[3]) < v[4] + 1 ? t('There are too many bolts: the holes touch.') : '';
    },
    (v) => t('flange_%1_%2b', n0(v[0]), v[3])),
  S(2, 'square_flange', 'Square flange', 'Square sheet flange: centre hole and four bolts in a square.',
    [mm('Side', 10, 3000, 150), mm('Corner radius', 0, 500, 12), mm('Centre Ø (0 = blind)', 0, 3000, 60), mm('Distance between bolts', 1, 3000, 110), mm('Hole Ø', 1, 200, 13)],
    (v) => {
      const c = v[0] / 2, k = v[3] / 2;
      return { outer: roundRect(v[0], v[0], v[1]), holes: holes(v[2] > 0 && disc(c, c, v[2]), ...[c - k, c + k].flatMap((x) => [c - k, c + k].map((y) => disc(x, y, v[4])))) };
    },
    (v) => {
      if ((v[0] - v[3]) / 2 - v[4] / 2 < 1) return t('The holes go out over the edge.');
      if (v[2] > 0 && v[3] * Math.SQRT1_2 - v[4] / 2 < v[2] / 2 + 2) return t('The bolts touch the centre hole.');
      return v[1] * 2 > v[0] ? t('The radius does not fit.') : '';
    },
    (v) => t('square_flange_%1', n0(v[0]))),
  S(2, 'oval_flange', 'Oval flange', 'Two-bolt flange (as on hydraulic cylinders and small pipes).',
    [mm('Distance between bolts', 10, 3000, 90), mm('Ear radius', 2, 1000, 18), mm('Ø of the centre part', 4, 3000, 70), mm('Centre Ø (0 = blind)', 0, 3000, 35), mm('Hole Ø', 1, 200, 11)],
    (v) => {
      const cx = v[0] / 2 + v[1], cy = Math.max(v[1], v[2] / 2);
      return {
        outer: flat(hull([...ring(cx - v[0] / 2, cy, v[1]), ...ring(cx + v[0] / 2, cy, v[1]), ...ring(cx, cy, v[2] / 2)])),
        holes: holes(v[3] > 0 && disc(cx, cy, v[3]), disc(cx - v[0] / 2, cy, v[4]), disc(cx + v[0] / 2, cy, v[4])),
      };
    },
    (v) => (v[4] > 2 * v[1] - 4 ? t('The holes do not fit in the ears.') : v[3] > v[2] - 4 ? t('The centre hole does not fit.') : v[0] / 2 - v[4] / 2 < v[3] / 2 + 2 ? t('The bolts touch the centre hole.') : ''),
    (v) => t('oval_flange_%1', n0(v[0]))),
  S(2, 'lug', 'Lug', 'Lifting lug or pin lug: straight base and round head with a hole.',
    [mm('Base width', 4, 3000, 100), mm('Height to the hole', 2, 3000, 110), mm('Head radius', 2, 1500, 45), mm('Hole Ø', 1, 1000, 30)],
    (v) => {
      const base = Math.max(v[1], 0) + v[2], cx = Math.max(v[0] / 2, v[2]);
      return { outer: flat(hull([[cx - v[0] / 2, base], [cx + v[0] / 2, base], ...ring(cx, v[2], v[2])])), holes: [disc(cx, v[2], v[3])] };
    },
    (v) => (v[3] > 2 * v[2] - 8 ? t('The hole does not fit in the head: leave at least 4 mm of material.') : v[1] < v[3] / 2 + 4 ? t('The hole is too close to the base.') : ''),
    (v) => t('lug_%1_d%2', n0(v[0]), n0(v[3]))),
  S(2, 'corner_plate', 'Corner plate', 'Triangular plate with the tips cut off and three holes: bolted reinforcement of corners and frames.',
    [mm('Side', 20, 3000, 160), mm('Tip cut', 0, 1000, 20), mm('Hole Ø (0 = none)', 0, 200, 11), mm('Distance of the holes to the edge', 1, 500, 20)],
    ([a, c, d, e]) => ({
      outer: flat(c > 0 ? [[0, c], [c, c], [a - c, a - c], [a - c, a], [0, a]] : [[0, 0], [a, a], [0, a]]),
      holes: holes(...(d > 0 ? [disc(e, a - e, d), disc(e, c + e + d, d), disc(a - c - e - d, a - e, d)] : [])),
    }),
    (v) => {
      if (2 * v[1] >= v[0] - 10) return t('The tip cut is too big.');
      return v[2] > 0 && (v[3] - v[2] / 2 < 1 || v[0] - v[1] - 2 * v[3] - 2 * v[2] < v[2] + 2 || (v[1] + v[2]) / Math.SQRT2 < v[2] / 2 + 2) ? t('The holes do not fit: a longer side, or smaller holes.') : '';
    },
    (v) => t('corner_plate_%1', n0(v[0]))),
  // ------------------------------------------------------------------ profiles
  S(3, 'angle', 'Angle bracket (L)', 'L part, with holes in each leg.', [mm('Horizontal leg', 10, 6000, 120), mm('Vertical leg', 10, 6000, 80), mm('Leg width', 2, 3000, 30), mm('Hole Ø (0 = none)', 0, 500, 8)],
    ([a, b, w, d]) => ({ outer: flat([[0, 0], [w, 0], [w, b - w], [a, b - w], [a, b], [0, b]]), holes: holes(d > 0 && disc(w / 2, (b - w) / 2, d), d > 0 && disc(w + (a - w) / 2, b - w / 2, d)) }),
    (v) => (v[2] >= Math.min(v[0], v[1]) - 1 ? t('The legs are wider than they are long.') : v[3] >= v[2] - 2 ? t('The holes do not fit in the flanges.') : ''),
    (v) => t('bracket_%1x%2', n0(v[0]), n0(v[1]))),
  S(3, 'slotted', 'Flat bar with slot', 'Flat bar with rounded ends and a slot along it.', [mm('Length', 10, 6000, 160), mm('Width', 4, 3000, 40), mm('Slot length', 0, 6000, 80), mm('Slot width', 1, 3000, 12)],
    (v) => ({ outer: roundRect(v[0], v[1], v[1] / 2), holes: [slotRing(v[0] / 2, v[1] / 2, v[2], v[3])] }),
    (v) => (v[1] > v[0] ? t('The width cannot exceed the length.') : v[3] >= v[1] - 2 ? t('The slot is wider than the flat bar.') : Math.max(v[2], v[3]) >= v[0] - v[1] + v[3] - 2 ? t('The slot is too long.') : ''),
    (v) => t('flat_bar_%1x%2', n0(v[0]), n0(v[1]))),
  S(3, 'gusset', 'Gusset', 'Right-angled reinforcing triangle, with the inner corner chamfered for the weld.', [mm('Horizontal side', 10, 6000, 150), mm('Vertical side', 10, 6000, 150), mm('Corner chamfer', 0, 500, 15)],
    ([a, b, c]) => only(c > 0 ? [[c, b], [0, b - c], [0, 0], [a, b]] : [[0, b], [0, 0], [a, b]]),
    (v) => (v[2] >= Math.min(v[0], v[1]) / 2 ? t('The chamfer is too big.') : ''),
    (v) => t('gusset_%1x%2', n0(v[0]), n0(v[1]))),
  S(3, 't_plate', 'T plate', 'T part: three-bar joints, brackets, gusset plates.', [mm('Flange width', 4, 6000, 200), mm('Total height', 4, 6000, 150), mm('Flange thickness', 1, 3000, 40), mm('Web width', 1, 6000, 50)],
    ([W, H, a, s]) => {
      const x = (W - s) / 2;
      return only([[0, 0], [W, 0], [W, a], [x + s, a], [x + s, H], [x, H], [x, a], [0, a]]);
    },
    (v) => (v[3] >= v[0] || v[2] >= v[1] ? t('The web must be narrower than the flange, and the flange lower than the total.') : ''),
    (v) => t('T_plate_%1x%2', n0(v[0]), n0(v[1]))),
  S(3, 'u_shape', 'U part', 'Fork or U part: brackets, flat clamps, spacers.', [mm('Width', 4, 6000, 200), mm('Height', 4, 6000, 150), mm('Arm width', 1, 3000, 30), mm('Base width', 1, 3000, 30)],
    ([W, H, a, b]) => only([[0, 0], [a, 0], [a, H - b], [W - a, H - b], [W - a, 0], [W, 0], [W, H], [0, H]]),
    (v) => (2 * v[2] >= v[0] - 1 || v[3] >= v[1] - 1 ? t('The arms or the base leave no gap.') : ''),
    (v) => t('U_part_%1x%2', n0(v[0]), n0(v[1]))),
  S(3, 'z_shape', 'Z part', 'Z part: steps, offset brackets, stops.', [mm('Top flange', 2, 6000, 80), mm('Bottom flange', 2, 6000, 80), mm('Height', 2, 6000, 120), mm('Width', 1, 3000, 25)],
    ([a, b, h, w]) => only([[0, 0], [a, 0], [a, h - w], [a - w + b, h - w], [a - w + b, h], [a - w, h], [a - w, w], [0, w]]),
    (v) => (v[3] >= Math.min(v[0], v[1], v[2] / 2) ? t('The width is too big for the flanges.') : ''),
    (v) => t('Z_part_%1', n0(v[2]))),
  S(3, 'cross', 'Cross', 'Cross: stiffeners, four-bar joints, signs.', [mm('Width', 4, 6000, 200), mm('Height', 4, 6000, 200), mm('Arm width', 1, 3000, 50)],
    ([W, H, a]) => {
      const x = (W - a) / 2, y = (H - a) / 2;
      return only([[x, 0], [x + a, 0], [x + a, y], [W, y], [W, y + a], [x + a, y + a], [x + a, H], [x, H], [x, y + a], [0, y + a], [0, y], [x, y]]);
    },
    (v) => (v[2] >= Math.min(v[0], v[1]) ? t('The arms are wider than the cross.') : ''),
    (v) => t('cross_%1x%2', n0(v[0]), n0(v[1]))),
  // ------------------------------------------------------------------ mechanical
  S(4, 'gear', 'Gear', 'Spur gear (approximate profile, for cutting) with a hole for the shaft.', [count('Teeth', 6, 200, 24), mm('Module', 0.5, 50, 4), mm('Shaft Ø', 0, 2000, 20)],
    ([z, m, d]) => {
      const rp = (m * z) / 2, ra = rp + m, rf = rp - 1.25 * m, p = (2 * PI) / z;
      const pts: Pt[] = [];
      const at = (r: number, a: number) => pts.push([ra + r * Math.cos(a), ra + r * Math.sin(a)]);
      for (let i = 0; i < z; i++) {
        const c = i * p;
        for (let k = 0; k <= 2; k++) at(rf, c - 0.5 * p + 0.1 * p * k);
        at(rp, c - 0.25 * p);
        for (let k = 0; k <= 3; k++) at(ra, c - 0.13 * p + (0.26 * p * k) / 3);
        at(rp, c + 0.25 * p);
        for (let k = 0; k < 2; k++) at(rf, c + 0.3 * p + 0.1 * p * k);
      }
      return { outer: flat(pts), holes: holes(d > 0 && disc(ra, ra, d)) };
    },
    (v) => (v[2] >= v[1] * v[0] - 2.5 * v[1] - 2 * v[1] ? t('The shaft is too big for the gear.') : ''),
    (v) => t('gear_z%1_m%2', v[0], v[1])),
  S(4, 'sprocket', 'Chain sprocket', 'Sprocket for roller chain (ISO 606), with the seat of each roller and a hole for the shaft.',
    [count('Teeth', 6, 150, 18), mm('Chain pitch', 4, 120, 12.7), mm('Roller Ø', 2, 80, 8.51), mm('Shaft Ø (0 = none)', 0, 2000, 20)],
    ([z, p, dr, d]) => {
      const rp = p / (2 * Math.sin(PI / z)), ro = (p * (0.6 + 1 / Math.tan(PI / z))) / 2, rs = (dr * 1.02) / 2;
      const h = holes(d > 0 && disc(ro, ro, d));
      const pts: Pt[] = [];
      // Where each roller's seat meets the outside circle; a seat that does not reach it is a hole.
      const cosA = (ro * ro + rp * rp - rs * rs) / (2 * ro * rp);
      const cuts = rp + rs > ro && cosA < 1;
      const half = cuts ? Math.acos(cosA) : 0;
      const seat = cuts ? Math.acos((rp * rp + rs * rs - ro * ro) / (2 * rp * rs)) : 0;
      if (!cuts) {
        for (let i = 0; i < z; i++) {
          const a = (2 * PI * i) / z - PI / 2;
          h.push(disc(ro + rp * Math.cos(a), ro + rp * Math.sin(a), rs * 2));
        }
        return { outer: disc(ro, ro, 2 * ro), holes: h };
      }
      for (let i = 0; i < z; i++) {
        const a = (2 * PI * i) / z - PI / 2;
        const cx = ro + rp * Math.cos(a), cy = ro + rp * Math.sin(a);
        // Round the seat on the inside, then along the outside circle to the next one.
        pts.push(...arc(cx, cy, rs, a + PI + seat, a + PI - seat).map((q) => q));
        pts.push(...arc(ro, ro, ro, a + half, a + (2 * PI) / z - half));
      }
      return { outer: flat(pts), holes: h };
    },
    (v) => (v[2] >= v[1] * 0.85 ? t('The roller is too big for that pitch.') : v[3] > 2 * (v[1] / (2 * Math.sin(PI / v[0])) - v[2]) - 6 ? t('The shaft is too big for the sprocket.') : ''),
    (v) => t('sprocket_z%1_p%2', v[0], v[1])),
  S(4, 'keyed', 'Wheel with keyway', 'Disc with a hole for the shaft and its keyway (DIN 6885), so it does not turn on the shaft.',
    [mm('Outer Ø', 4, 3000, 120), mm('Shaft Ø', 1, 2000, 30), mm('Key width', 0.5, 200, 8), mm('Keyway depth', 0.1, 200, 3.3)],
    ([D, d, b, k]) => {
      const c = D / 2, r = d / 2, a = Math.asin(Math.min(1, b / 2 / r));
      return { outer: disc(c, c, D), holes: [flat([...arc(c, c, r, -PI / 2 + a, 1.5 * PI - a), [c - b / 2, c - r - k], [c + b / 2, c - r - k]])] };
    },
    (v) => (v[2] >= v[1] ? t('The key is wider than the shaft.') : v[1] / 2 + v[3] > v[0] / 2 - 3 ? t('The keyway goes out: a bigger disc.') : ''),
    (v) => t('keyed_wheel_%1_d%2', n0(v[0]), n0(v[1]))),
  S(4, 'rack', 'Rack', 'Straight toothed bar (20° pressure angle) that meshes with a gear of the same module.', [mm('Length', 10, 6000, 200), mm('Module', 0.5, 50, 2), mm('Height of the bar under the teeth', 1, 1000, 20)],
    ([len, m, H]) => {
      const p = PI * m, tn = Math.tan((20 * PI) / 180), root = 2.25 * m, n = Math.floor(len / p), L = n * p;
      const pts: Pt[] = [[0, root + H], [0, root]];
      for (let i = 0; i < n; i++) {
        const c = i * p + p / 2;
        pts.push([c - (p / 4 + 1.25 * m * tn), root], [c - (p / 4 - m * tn), 0], [c + (p / 4 - m * tn), 0], [c + (p / 4 + 1.25 * m * tn), root]);
      }
      pts.push([L, root], [L, root + H]);
      return only(pts);
    },
    (v) => (v[0] < 2 * PI * v[1] ? t('Too short for that module: fewer than two teeth fit.') : ''),
    (v) => t('rack_m%1_%2', v[1], n0(v[0]))),
  S(4, 'link', 'Link', 'Flat bar with rounded ends and a hole at each end: connecting rods, ties, links.', [mm('Distance between holes', 1, 6000, 120), mm('Width', 2, 1000, 30), mm('Hole 1 Ø', 0, 500, 12), mm('Hole 2 Ø', 0, 500, 12)],
    ([L, w, a, b]) => ({ outer: roundRect(L + w, w, w / 2), holes: holes(a > 0 && disc(w / 2, w / 2, a), b > 0 && disc(w / 2 + L, w / 2, b)) }),
    (v) => (Math.max(v[2], v[3]) > v[1] - 4 ? t('The holes do not fit in the width.') : v[0] < (v[2] + v[3]) / 2 + 2 ? t('The holes touch.') : ''),
    (v) => t('link_%1x%2', n0(v[0]), n0(v[1]))),
  S(4, 'lever', 'Lever', 'Two hubs of different size joined: levers, cranks, rockers.', [mm('Centre distance', 1, 6000, 150), mm('Big hub Ø', 2, 2000, 50), mm('Small hub Ø', 2, 2000, 30), mm('Big hole Ø', 0, 2000, 20), mm('Small hole Ø', 0, 2000, 10)],
    (v) => {
      const a = v[1] / 2, b = v[2] / 2, cy = Math.max(a, b);
      return { outer: flat(hull([...ring(a, cy, a), ...ring(a + v[0], cy, b)])), holes: holes(v[3] > 0 && disc(a, cy, v[3]), v[4] > 0 && disc(a + v[0], cy, v[4])) };
    },
    (v) => (v[3] > v[1] - 4 || v[4] > v[2] - 4 ? t('The holes do not fit in the hubs.') : v[0] < (v[3] + v[4]) / 2 + 2 ? t('The holes touch.') : ''),
    (v) => t('lever_%1', n0(v[0]))),
  // ------------------------------------------------------------------ decoration
  S(5, 'star', 'Star', 'Pointed star, for decoration and signs.', [count('Points', 3, 64, 5), mm('Ø of the points', 5, 6000, 120), mm('Ø of the valleys', 1, 6000, 50)],
    (v) => only(Array.from({ length: 2 * v[0] }, (_, i) => {
      const r = (i % 2 === 0 ? v[1] : v[2]) / 2, a = (PI * i) / v[0] - PI / 2;
      return [v[1] / 2 + r * Math.cos(a), v[1] / 2 + r * Math.sin(a)] as Pt;
    })),
    (v) => (v[2] >= v[1] ? t('The valleys must stay inside the points.') : ''),
    (v) => t('star_%1p_%2', v[0], n0(v[1]))),
  S(5, 'arrow', 'Arrow', 'Arrow for signage and signs.', [mm('Length', 4, 6000, 200), mm('Shaft width', 1, 3000, 40), mm('Head width', 2, 3000, 100), mm('Head length', 1, 3000, 70)],
    ([L, w, H, hl]) => {
      const c = H / 2;
      return only([[0, c - w / 2], [L - hl, c - w / 2], [L - hl, 0], [L, c], [L - hl, H], [L - hl, c + w / 2], [0, c + w / 2]]);
    },
    (v) => (v[1] >= v[2] || v[3] >= v[0] ? t('The head must be wider than the shaft and shorter than the arrow.') : ''),
    (v) => t('arrow_%1', n0(v[0]))),
  S(5, 'heart', 'Heart', 'Heart, for decoration, gifts and signs.', [mm('Width', 5, 6000, 120)],
    (v) => only(Array.from({ length: 240 }, (_, i) => {
      const a = (2 * PI * i) / 240, k = v[0] / 34;
      return [(16 * Math.sin(a) ** 3 + 17) * k, (13 - (13 * Math.cos(a) - 5 * Math.cos(2 * a) - 2 * Math.cos(3 * a) - Math.cos(4 * a))) * k] as Pt;
    })),
    ok, (v) => t('heart_%1', n0(v[0]))),
  S(5, 'crescent', 'Moon', 'Crescent moon: a disc with another, offset one taken away.', [mm('Ø', 4, 6000, 150), mm('Cut Ø', 2, 6000, 130), mm('Offset of the cut', 0, 6000, 50)],
    (v) => {
      const r = v[0] / 2, c = v[1] / 2, o = v[2];
      // Where the two circles cross, as angles from each centre.
      const a = Math.acos(Math.max(-1, Math.min(1, (r * r + o * o - c * c) / (2 * r * o))));
      const b = Math.acos(Math.max(-1, Math.min(1, (o * o + c * c - r * r) / (2 * o * c))));
      return only([...arc(r, r, r, a, 2 * PI - a), ...arc(r + o, r, c, PI + b, PI - b)]);
    },
    (v) => {
      const r = v[0] / 2, c = v[1] / 2;
      if (v[2] + c <= r + 1) return t('The cut is inside the disc: it would be a hole. More offset.');
      if (v[2] - c >= r - 1) return t('The cut does not touch the disc: less offset.');
      return v[2] - c <= -r + 1 ? t('The cut splits the disc in two.') : '';
    },
    (v) => t('moon_%1', n0(v[0]))),
  S(5, 'drop', 'Drop', 'Water drop: decoration, pendants, signage.', [mm('Ø of the round part', 2, 3000, 80), mm('Total length', 2, 6000, 130)],
    (v) => only(hull([...ring(v[0] / 2, v[1] - v[0] / 2, v[0] / 2), [v[0] / 2, 0]])),
    (v) => (v[1] < v[0] + 2 ? t('The length must be greater than the Ø.') : ''),
    (v) => t('drop_%1', n0(v[1]))),
];
