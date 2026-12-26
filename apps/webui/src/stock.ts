// The sheets and remnants of the workshop, shared by every job; and which sheet suits the job best.
import { signal } from '@preact/signals';
import { engine } from './engine/client';
import { t } from './i18n';
import { MATERIALS } from './quote';
import { currentSheet, nested, newKey, parts, projectName, quoteSettings, remnantCuts, rotations, nestSettings, running, say, sheet } from './state';
import { readSetting, writeSetting } from './store';

export interface StockItem {
  id: string;
  material: string;
  thickness: number;
  width: number;
  height: number;
  quantity: number;
  place: string;
  note: string;
  remnant: boolean;
}

export const stock = signal<StockItem[]>(readSetting<StockItem[]>('stock', []));

/** Remnants first (better used up), then by material, thickness and size. */
export function setStock(list: StockItem[]) {
  stock.value = [...list].sort(
    (a, b) => Number(b.remnant) - Number(a.remnant) || a.material.localeCompare(b.material) || a.thickness - b.thickness || a.width * a.height - b.width * b.height,
  );
  writeSetting('stock', stock.value);
}

export const newItem = (): StockItem => ({
  id: newKey(),
  material: sheet.value.material,
  thickness: sheet.value.thickness,
  width: sheet.value.width,
  height: sheet.value.height,
  quantity: 1,
  place: '',
  note: '',
  remnant: false,
});

export function useStock(it: StockItem) {
  sheet.value = { ...sheet.value, material: it.material, thickness: it.thickness, width: it.width, height: it.height };
  const known = MATERIALS.find((m) => m.id === it.material);
  if (known) quoteSettings.value = { ...quoteSettings.value, density: known.density };
}

/** The remnant the last sheet of the job leaves, into the stock. */
export function keepRemnant(): boolean {
  const n = nested.value;
  if (!n) return false;
  const last = n.solution.sheets - 1;
  const x = remnantCuts()[last];
  if (!(x > 0)) {
    say(t('The last sheet leaves no remnant worth keeping.'), 'error');
    return false;
  }
  const w = Math.floor(n.sheet.width - x);
  setStock([...stock.value, { ...newItem(), width: w, height: n.sheet.height, remnant: true, note: t('Remnant of %1, sheet %2', projectName.value || t('Untitled job'), last + 1) }]);
  say(t('Remnant of %1 × %2 mm kept in the stock.', w, n.sheet.height), 'ok');
  return true;
}

/** Takes the sheets the job uses out of an entry of the stock. */
export function takeSheets(id: string) {
  const n = nested.value;
  const it = stock.value.find((s) => s.id === id);
  if (!n || !it) return;
  const used = n.solution.sheets;
  const left = it.quantity - used;
  setStock(left > 0 ? stock.value.map((s) => (s.id === id ? { ...s, quantity: left } : s)) : stock.value.filter((s) => s.id !== id));
  if (left < 0) say(t('There were %1 in the stock and the job uses %2.', it.quantity, used), 'error');
  else say(t('%1 sheets taken from the stock.', used), 'ok');
}

// ------------------------------------------------------------------------------------- comparing

export interface Candidate {
  name: string;
  width: number;
  height: number;
  item?: StockItem;
  result?: { sheets: number; missing: number; usage: number; kg: number; cost: number };
}
export const candidates = signal<Candidate[]>([]);
export const comparing = signal(false);
let stopped = false;

const FORMATS: [number, number][] = [[2000, 1000], [2500, 1250], [3000, 1500], [4000, 2000], [6000, 2000]];

/** Nests the job (first layout) on each format and on what the stock has of its material. */
export async function compareSheets() {
  if (comparing.value || running.value) return;
  const s = sheet.value;
  const q = quoteSettings.value;
  const list: Candidate[] = stock.value
    .filter((i) => i.material === s.material && Math.abs(i.thickness - s.thickness) < 0.01)
    .map((i) => ({ name: i.remnant ? t('Remnant') : t('Stock'), width: i.width, height: i.height, item: i }));
  if (!FORMATS.some(([w, h]) => w === s.width && h === s.height)) list.push({ name: t('Now'), width: s.width, height: s.height });
  for (const [w, h] of FORMATS) list.push({ name: w === s.width && h === s.height ? t('Now') : t('Format'), width: w, height: h });
  candidates.value = list;
  comparing.value = true;
  stopped = false;
  const todo = parts.value.filter((p) => p.part.copies > 0);
  const area = todo.reduce((a, p) => a + p.area * p.part.copies, 0);
  for (let i = 0; i < list.length && !stopped; i++) {
    const c = list[i];
    try {
      const sol = await engine.nest(
        { parts: todo.map((p) => p.part), sheet: { width: c.width, height: c.height, zones: s.zones }, spacing: s.spacing, margin: s.margin, rotations: rotations(nestSettings.value.rotation), seconds: 0 },
        () => {},
      );
      if (!sol || stopped) break;
      const kg = sol.sheets * c.width * c.height * s.thickness * q.density * 1e-6;
      const missing = sol.unplaced.length;
      const placed = missing ? sol.items.reduce((a, it) => a + todo[it.part].area, 0) : area;
      c.result = { sheets: sol.sheets, missing, usage: sol.sheets ? placed / (sol.sheets * c.width * c.height) : 0, kg, cost: kg * q.pricePerKg };
      candidates.value = [...list];
    } catch {
      break;
    }
  }
  comparing.value = false;
}

export function stopComparing() {
  if (!comparing.value) return;
  stopped = true;
  comparing.value = false;
  engine.stop();
}

/** The best one: everything fits, then the cheapest material, then the fewest sheets. */
export function bestCandidate(list: Candidate[]): Candidate | null {
  const ok = list.filter((c) => c.result && !c.result.missing && c.result.sheets > 0 && (!c.item || c.item.quantity >= c.result.sheets));
  return ok.sort((a, b) => a.result!.cost - b.result!.cost || a.result!.sheets - b.result!.sheets)[0] ?? null;
}

export function useCandidate(c: Candidate) {
  if (c.item) useStock(c.item);
  else sheet.value = { ...sheet.value, width: c.width, height: c.height };
  currentSheet.value = 0;
}
