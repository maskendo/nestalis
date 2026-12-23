// The job: parts, sheet, nesting, cutting, machine. Kept in the browser (IndexedDB) as it changes.
import { batch, computed, effect, signal } from '@preact/signals';
import { engine } from './engine/client';
import type { CutParams, CutResult, EngineInfo, EnginePart, Placement, PostInfo, Solution } from './engine/types';
import { circle, partArea, rectangle, ringBox, toOrigin } from './geometry';
import { t } from './i18n';
import { loadProject, saveProject } from './store';

export type Step = 'parts' | 'sheet' | 'nest' | 'cut' | 'machine';
export const STEPS: Step[] = ['parts', 'sheet', 'nest', 'cut', 'machine'];

export interface UiPart {
  key: string;
  part: EnginePart;
  area: number;
  w: number;
  h: number;
  color: number;
}

export interface SheetSettings {
  material: string;
  thickness: number;
  width: number;
  height: number;
  spacing: number;
  margin: number;
}

export type RotationMode = 'none' | '180' | '90' | '15';

export interface NestSettings {
  rotation: RotationMode;
  seconds: number;
}

export interface Nested {
  parts: EnginePart[];
  keys: string[];
  sheet: SheetSettings;
  solution: Solution;
}

export interface Notice {
  kind: 'info' | 'error' | 'ok';
  text: string;
}

export const projectName = signal('');
export const parts = signal<UiPart[]>([]);
export const sheet = signal<SheetSettings>({ material: 'S235', thickness: 3, width: 3000, height: 1500, spacing: 5, margin: 10 });
export const nestSettings = signal<NestSettings>({ rotation: '90', seconds: 10 });
export const DEFAULT_CUT: CutParams = {
  feed: 3000,
  rapid: 20000,
  pierceSeconds: 0.5,
  leadIn: 2,
  kerf: 0,
  costPerHour: 60,
  tabs: 0,
  tabWidth: 0.6,
  tabMinSize: 40,
  commonLine: false,
  order: 0,
  leadArc: false,
  leadOut: 0,
  overcut: 0,
  entryOnEdges: false,
  markHolesBelow: 0,
  sheetChange: 0,
};
export const cutParams = signal<CutParams>({ ...DEFAULT_CUT });
export const postId = signal('iso');
export const step = signal<Step>('parts');
export const currentSheet = signal(0);
export const selectedPart = signal<string | null>(null);
export const nested = signal<Nested | null>(null);
export const cutResult = signal<CutResult | null>(null);
export const showCutOrder = signal(true);
export const cutPaths = signal<{ sheet: number; paths: Float64Array[] } | null>(null);
export const notice = signal<Notice | null>(null);
export const savedAt = signal<number | null>(null);
/** The program's comments in the page's language (set by words.ts). */
export const commentWords: { current: () => Record<string, string> } = { current: () => ({}) };
export const engineInfo = signal<EngineInfo | null>(null);
export const posts = signal<PostInfo[]>([]);

export interface QuoteSettings {
  /** €/kg of the material, and its density (g/cm³). */
  pricePerKg: number;
  density: number;
  /** Charge whole sheets, or only the length used of the last one. */
  wholeSheets: boolean;
  marginPct: number;
  customer: string;
}
export const quoteSettings = signal<QuoteSettings>({ pricePerKg: 1.2, density: 7.85, wholeSheets: true, marginPct: 20, customer: '' });

/** Per item of the layout: 1 where it overlaps another or sticks out (after editing by hand). */
export const conflicts = signal<Uint8Array | null>(null);
/** The item of the layout chosen on the sheet (to move, turn or remove it). */
export const selectedItem = signal<number | null>(null);

export interface Running {
  started: number;
  done: number;
  total: number;
  improvements: number;
  best: Solution | null;
}
export const running = signal<Running | null>(null);

export const totalCopies = computed(() => parts.value.reduce((s, p) => s + p.part.copies, 0));

/** The settings the layout was made with differ from the ones now: nest again to apply them. */
export const stale = computed(() => {
  const n = nested.value;
  if (!n) return false;
  const s = sheet.value;
  if (n.sheet.width !== s.width || n.sheet.height !== s.height || n.sheet.spacing !== s.spacing || n.sheet.margin !== s.margin) return true;
  const now = parts.value.filter((p) => p.part.copies > 0);
  if (now.length !== n.keys.length) return true;
  return now.some((p, i) => p.key !== n.keys[i] || p.part.copies !== n.parts[i].copies);
});

let noticeTimer = 0;
export function say(text: string, kind: Notice['kind'] = 'info', ms = 4500) {
  notice.value = { kind, text };
  clearTimeout(noticeTimer);
  noticeTimer = window.setTimeout(() => (notice.value = null), ms);
}

let keyCounter = 0;
function newKey() {
  return Date.now().toString(36) + '-' + (keyCounter++).toString(36);
}

export function uiPart(p: EnginePart, color: number, key = newKey()): UiPart {
  const part = toOrigin(p);
  const b = ringBox(part.outer);
  return { key, part, area: partArea(part), w: b.maxX - b.minX, h: b.maxY - b.minY, color: color % 3 };
}

export function rotations(mode: RotationMode): number[] {
  switch (mode) {
    case 'none':
      return [0];
    case '180':
      return [0, 180];
    case '15':
      return Array.from({ length: 24 }, (_, i) => i * 15);
    default:
      return [0, 90, 180, 270];
  }
}

// ------------------------------------------------------------------------------------- parts

export async function addFiles(files: File[]) {
  const accepted = files.filter((f) => /\.(dxf|svg)$/i.test(f.name));
  const project = files.find((f) => /\.json$/i.test(f.name));
  if (project) {
    await openProjectFile(project);
  }
  if (!accepted.length) {
    if (!project && files.length) say(t('Only DXF and SVG drawings can be added.'), 'error');
    return;
  }
  let added = 0;
  const problems: string[] = [];
  for (const f of accepted) {
    try {
      const r = await engine.importFile(f.name, await f.arrayBuffer());
      if (r.error || !r.parts.length) {
        problems.push(f.name);
        continue;
      }
      const start = parts.value.length;
      parts.value = [...parts.value, ...r.parts.map((p, i) => uiPart(p, start + i))];
      added += r.parts.length;
      if (!projectName.value) projectName.value = f.name.replace(/\.[^.]+$/, '');
    } catch {
      problems.push(f.name);
    }
  }
  if (problems.length) say(t('No closed parts found in %1.', problems.join(', ')), 'error', 7000);
  else if (added) say(added === 1 ? t('1 part added.') : t('%1 parts added.', added), 'ok');
}

export function addRectangle(w: number, h: number, copies: number, name?: string) {
  const p: EnginePart = { id: name || t('Rectangle %1 × %2', w, h), copies, outer: rectangle(w, h), holes: [] };
  parts.value = [...parts.value, uiPart(p, parts.value.length)];
}

export function addDisc(d: number, inner: number, copies: number, name?: string) {
  const holes = inner > 0 && inner < d ? [circle(inner, d / 2, d / 2, true)] : [];
  const p: EnginePart = { id: name || (holes.length ? t('Washer Ø%1 / Ø%2', d, inner) : t('Disc Ø%1', d)), copies, outer: circle(d), holes };
  parts.value = [...parts.value, uiPart(p, parts.value.length)];
}

export function setCopies(key: string, copies: number) {
  const n = Math.max(0, Math.min(99999, Math.round(copies || 0)));
  parts.value = parts.value.map((p) => (p.key === key ? { ...p, part: { ...p.part, copies: n } } : p));
}

export function renamePart(key: string, id: string) {
  parts.value = parts.value.map((p) => (p.key === key ? { ...p, part: { ...p.part, id } } : p));
}

/** Per-part options: its own turns (undefined: those of the nesting), filler, urgent. */
export function setPartOptions(key: string, options: Partial<Pick<EnginePart, 'rotations' | 'filler' | 'urgent'>>) {
  parts.value = parts.value.map((p) => {
    if (p.key !== key) return p;
    const part = { ...p.part, ...options };
    if ('rotations' in options && options.rotations === undefined) delete part.rotations;
    return { ...p, part };
  });
}

/** The part mirrored (turned over): left becomes right. */
export function mirrorPart(key: string) {
  const flip = (r: Float64Array) => {
    const n = r.length / 2;
    const o = new Float64Array(r.length);
    for (let i = 0; i < n; i++) {
      // Reversed, so the outline keeps its turning sense.
      o[i * 2] = -r[(n - 1 - i) * 2];
      o[i * 2 + 1] = r[(n - 1 - i) * 2 + 1];
    }
    return o;
  };
  parts.value = parts.value.map((p) =>
    p.key === key ? uiPart({ ...p.part, outer: flip(p.part.outer), holes: p.part.holes.map(flip), marks: (p.part.marks ?? []).map(flip) }, p.color, p.key) : p,
  );
}

export function duplicatePart(key: string) {
  const i = parts.value.findIndex((p) => p.key === key);
  if (i < 0) return;
  const p = parts.value[i];
  const copy = uiPart({ ...p.part, id: t('%1 (copy)', p.part.id) }, p.color + 1);
  parts.value = [...parts.value.slice(0, i + 1), copy, ...parts.value.slice(i + 1)];
  selectedPart.value = copy.key;
}

export function removePart(key: string) {
  parts.value = parts.value.filter((p) => p.key !== key);
  if (selectedPart.value === key) selectedPart.value = null;
}

export async function loadExample() {
  const r = await fetch(new URL('examples/cad_parts.dxf', document.baseURI));
  const blob = await r.blob();
  const before = parts.value.length;
  await addFiles([new File([blob], 'cad_parts.dxf')]);
  // Enough copies to fill a small sheet.
  parts.value = parts.value.map((p, i) => (i >= before ? { ...p, part: { ...p.part, copies: p.part.copies * 6 } } : p));
  projectName.value = t('Example: brackets and flanges');
  sheet.value = { ...sheet.value, width: 1000, height: 500 };
}

export function newProject() {
  stopNesting();
  batch(() => {
    parts.value = [];
    nested.value = null;
    cutResult.value = null;
    cutPaths.value = null;
    projectName.value = '';
    currentSheet.value = 0;
    step.value = 'parts';
  });
}

// ------------------------------------------------------------------------------------- nesting

export async function startNesting() {
  if (running.value) return;
  const list = parts.value.filter((p) => p.part.copies > 0);
  if (!list.length) {
    say(t('Add some parts first.'), 'error');
    step.value = 'parts';
    return;
  }
  const s = { ...sheet.value };
  const request = {
    parts: list.map((p) => p.part),
    sheet: { width: s.width, height: s.height },
    spacing: s.spacing,
    margin: s.margin,
    rotations: rotations(nestSettings.value.rotation),
    seconds: nestSettings.value.seconds,
  };
  const keys = list.map((p) => p.key);
  if (step.value === 'parts' || step.value === 'sheet') step.value = 'nest';
  running.value = { started: performance.now(), done: 0, total: totalCopies.value, improvements: 0, best: null };
  cutPaths.value = null;
  conflicts.value = null;
  selectedItem.value = null;
  let solution: Solution | null = null;
  try {
    solution = await engine.nest(request, (ev) => {
      const r = running.value;
      if (!r) return;
      if (ev.kind === 'progress') running.value = { ...r, done: ev.done, total: ev.total };
      else if (ev.kind === 'improved') {
        running.value = { ...r, improvements: r.improvements + 1, best: ev.solution };
        nested.value = { parts: request.parts, keys, sheet: s, solution: ev.solution };
        if (currentSheet.value >= ev.solution.sheets) currentSheet.value = 0;
      }
    });
  } catch (e) {
    say(t('The nesting failed: %1', String((e as Error).message)), 'error', 8000);
  }
  running.value = null;
  if (!solution) return;
  nested.value = { parts: request.parts, keys, sheet: s, solution };
  if (currentSheet.value >= solution.sheets) currentSheet.value = 0;
  const missing = solution.unplaced.length;
  if (missing) say(missing === 1 ? t('1 part does not fit on the sheet.') : t('%1 parts do not fit on the sheet.', missing), 'error', 7000);
  updateCut();
}

export function stopNesting() {
  if (running.value) engine.stop();
}

// ------------------------------------------------------------------------------------- cutting

export function cutRequest(extra: Partial<Parameters<typeof engine.cut>[0]> = {}) {
  const n = nested.value!;
  return {
    parts: n.parts,
    sheet: { width: n.sheet.width, height: n.sheet.height },
    sheets: n.solution.sheets,
    items: n.solution.items,
    spacing: n.sheet.spacing,
    params: cutParams.value,
    material: sheet.value.material,
    thickness: sheet.value.thickness,
    comments: commentWords.current(),
    title: projectName.value || 'Nestalis',
    date: new Date().toISOString().slice(0, 10),
    ...extra,
  };
}

let cutTimer = 0;
export function updateCut() {
  clearTimeout(cutTimer);
  cutTimer = window.setTimeout(async () => {
    if (!nested.value || running.value) return;
    try {
      cutResult.value = await engine.cut(cutRequest());
    } catch {
      /* the engine was restarted */
    }
  }, 120);
}

export async function updateCutPaths() {
  if (!nested.value) return;
  const index = currentSheet.value;
  const paths = await engine.cutPaths(cutRequest({ index }));
  cutPaths.value = { sheet: index, paths };
}

export function save(name: string, data: BlobPart, type: string) {
  const blob = new Blob([data], { type });
  const picker = (window as any).showSaveFilePicker;
  if (picker && window.isSecureContext && self === top) {
    const ext = name.slice(name.lastIndexOf('.'));
    picker({ suggestedName: name, types: [{ description: name, accept: { [type]: [ext] } }] })
      .then(async (h: any) => {
        const w = await h.createWritable();
        await w.write(blob);
        await w.close();
        say(t('Saved %1.', h.name), 'ok');
      })
      .catch((e: Error) => {
        if (e.name !== 'AbortError') download(name, blob);
      });
    return;
  }
  download(name, blob);
}

function download(name: string, blob: Blob) {
  const a = document.createElement('a');
  a.href = URL.createObjectURL(blob);
  a.download = name;
  document.body.appendChild(a);
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(a.href), 30000);
}

export function baseName() {
  return (projectName.value || 'nestalis').replace(/[\\/:*?"<>|]+/g, '_').trim() || 'nestalis';
}

export async function downloadProgram() {
  if (!nested.value) {
    say(t('Nest the parts first.'), 'error');
    return;
  }
  const r = await engine.cut(cutRequest({ post: postId.value }));
  save(`${baseName()}.${r.extension || 'nc'}`, r.program ?? '', 'text/plain');
}

export async function programPreview(): Promise<string> {
  if (!nested.value) return '';
  const r = await engine.cut(cutRequest({ post: postId.value }));
  return r.program ?? '';
}

export async function downloadSheetDxf(index = currentSheet.value) {
  if (!nested.value) {
    say(t('Nest the parts first.'), 'error');
    return;
  }
  const text = await engine.sheetDxf(cutRequest({ index }));
  save(`${baseName()}_${t('sheet')}${index + 1}.dxf`, text, 'application/dxf');
}

export function downloadSheetSvg(index = currentSheet.value) {
  const n = nested.value;
  if (!n) return;
  const { width, height } = n.sheet;
  let body = '';
  for (const it of n.solution.items) {
    if (it.sheet !== index) continue;
    const p = n.parts[it.part];
    const ring = (r: Float64Array) => {
      let d = '';
      for (let i = 0; i + 1 < r.length; i += 2) d += (i ? 'L' : 'M') + +r[i].toFixed(3) + ' ' + +r[i + 1].toFixed(3);
      return d + 'Z';
    };
    body += `<path transform="translate(${+it.x.toFixed(3)} ${+it.y.toFixed(3)}) rotate(${it.rot})" d="${ring(p.outer)}${p.holes.map(ring).join('')}" fill="none" stroke="#000" stroke-width="0.3"/>\n`;
  }
  const svg = `<?xml version="1.0" encoding="UTF-8"?>\n<svg xmlns="http://www.w3.org/2000/svg" width="${width}mm" height="${height}mm" viewBox="0 0 ${width} ${height}">\n<rect width="${width}" height="${height}" fill="none" stroke="#888" stroke-width="0.5"/>\n${body}</svg>\n`;
  save(`${baseName()}_${t('sheet')}${index + 1}.svg`, svg, 'image/svg+xml');
}

// ------------------------------------------------------------------------------------- project file

export function downloadProject() {
  save(`${baseName()}.nestalis.json`, JSON.stringify(snapshot()), 'application/json');
}

async function openProjectFile(f: File) {
  try {
    const data = JSON.parse(await f.text());
    restore(data);
    say(t('Opened %1.', f.name), 'ok');
  } catch {
    say(t('%1 is not a Nestalis project.', f.name), 'error');
  }
}

const arr = (a: ArrayLike<number>) => Array.from(a, (v) => Math.round(v * 1e4) / 1e4);
const part2json = (p: EnginePart) => ({ ...p, outer: arr(p.outer), holes: p.holes.map(arr), marks: (p.marks ?? []).map(arr) });
const json2part = (p: any): EnginePart => ({
  id: String(p.id ?? ''),
  copies: Number(p.copies ?? 1),
  outer: new Float64Array(p.outer),
  holes: (p.holes ?? []).map((h: number[]) => new Float64Array(h)),
  marks: (p.marks ?? []).map((h: number[]) => new Float64Array(h)),
  ...(Array.isArray(p.rotations) ? { rotations: p.rotations.map(Number) } : {}),
  ...(p.filler ? { filler: true } : {}),
  ...(p.urgent ? { urgent: true } : {}),
});

export function snapshot() {
  const n = nested.value;
  return {
    format: 'nestalis-web',
    version: 1,
    name: projectName.value,
    parts: parts.value.map((p) => ({ key: p.key, color: p.color, part: part2json(p.part) })),
    sheet: sheet.value,
    nest: nestSettings.value,
    cut: cutParams.value,
    post: postId.value,
    quote: quoteSettings.value,
    nested: n && { keys: n.keys, sheet: n.sheet, parts: n.parts.map(part2json), solution: n.solution },
  };
}

export function restore(d: any) {
  if (!d || d.format !== 'nestalis-web') throw new Error('format');
  batch(() => {
    projectName.value = String(d.name ?? '');
    parts.value = (d.parts ?? []).map((p: any) => uiPart(json2part(p.part), p.color ?? 0, p.key));
    if (d.sheet) sheet.value = { ...sheet.value, ...d.sheet };
    if (d.nest) nestSettings.value = { ...nestSettings.value, ...d.nest };
    if (d.cut) cutParams.value = { ...cutParams.value, ...d.cut };
    if (d.post) postId.value = d.post;
    if (d.quote) quoteSettings.value = { ...quoteSettings.value, ...d.quote };
    nested.value = d.nested ? { keys: d.nested.keys, sheet: d.nested.sheet, parts: d.nested.parts.map(json2part), solution: d.nested.solution } : null;
    currentSheet.value = 0;
    cutResult.value = null;
    cutPaths.value = null;
    conflicts.value = null;
    selectedItem.value = null;
  });
  if (nested.value) updateCut();
}

// ------------------------------------------------------------------------------------- start

export async function init() {
  engine.info.then((info) => {
    engineInfo.value = info;
    posts.value = info.posts;
  });
  try {
    const d = await loadProject();
    if (d) restore(d);
  } catch {
    /* nothing kept, or kept by another version */
  }
  if (parts.value.length && nested.value) step.value = 'nest';
  let timer = 0;
  let first = true;
  effect(() => {
    // Everything that is kept: read here so a change saves it.
    void [projectName.value, parts.value, sheet.value, nestSettings.value, cutParams.value, postId.value, nested.value, quoteSettings.value];
    if (first) {
      first = false;
      return;
    }
    if (running.value) return;
    clearTimeout(timer);
    timer = window.setTimeout(() => {
      saveProject(snapshot())
        .then(() => (savedAt.value = Date.now()))
        .catch(() => {});
    }, 600);
  });
  effect(() => {
    void [cutParams.value];
    if (nested.value && !running.value) updateCut();
  });
}

export function itemsOnSheet(index: number): Placement[] {
  return nested.value?.solution.items.filter((i) => i.sheet === index) ?? [];
}
