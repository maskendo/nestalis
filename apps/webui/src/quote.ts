// The price of the job, as the desktop program works it out: the material charged (whole sheets,
// or the length used of the last one) shared out by each part's area, and the machine time by
// each part's own cutting time, plus the margin.
import { computed } from '@preact/signals';
import { partArea, placedBox } from './geometry';
import { cutParams, cutResult, nested, quoteSettings, sheet } from './state';

export interface QuoteLine {
  part: number;
  name: string;
  quantity: number;
  unitKg: number;
  unitMaterial: number;
  unitMachine: number;
  unitPrice: number;
  total: number;
}

export interface Quote {
  sheets: number;
  chargedSheets: number;
  sheetKg: number;
  materialKg: number;
  partsKg: number;
  materialCost: number;
  machineSeconds: number;
  machineCost: number;
  subtotal: number;
  margin: number;
  total: number;
  lines: QuoteLine[];
  unplaced: number;
}

/** The materials offered, with their density (g/cm³) and a usual price (€/kg) to start from. */
export const MATERIALS: { id: string; density: number; price: number }[] = [
  { id: 'S235', density: 7.85, price: 1.2 },
  { id: 'S355', density: 7.85, price: 1.4 },
  { id: 'DC01', density: 7.85, price: 1.3 },
  { id: 'AISI 304', density: 7.93, price: 4.2 },
  { id: 'AISI 316', density: 7.98, price: 6.0 },
  { id: 'AlMg3', density: 2.66, price: 4.5 },
  { id: 'Al 1050', density: 2.71, price: 4.0 },
  { id: 'Cu', density: 8.96, price: 11 },
  { id: 'CuZn', density: 8.5, price: 8 },
];

export const quote = computed<Quote | null>(() => {
  const n = nested.value;
  const c = cutResult.value;
  if (!n) return null;
  const q = quoteSettings.value;
  const thickness = sheet.value.thickness;
  const kgPerMm2 = thickness * q.density * 1e-6;
  const sheetMm2 = n.sheet.width * n.sheet.height;
  const sheets = n.solution.sheets;
  let charged = sheets;
  if (!q.wholeSheets && sheets > 0) {
    let used = 0;
    for (const it of n.solution.items) if (it.sheet === sheets - 1) used = Math.max(used, placedBox(n.parts[it.part], it).maxX);
    charged = sheets - 1 + Math.min(1, Math.max(0, (used + n.sheet.margin) / n.sheet.width));
  }
  const materialKg = charged * sheetMm2 * kgPerMm2;
  const materialCost = materialKg * q.pricePerKg;
  const machineSeconds = c ? c.seconds : 0;
  const machineCost = (machineSeconds / 3600) * cutParams.value.costPerHour;
  const items = n.solution.items;
  const areas = items.map((it) => partArea(n.parts[it.part]));
  const totalArea = areas.reduce((a, b) => a + b, 0);
  const times = c && c.itemSeconds.length === items.length ? Array.from(c.itemSeconds) : areas.map(() => 0);
  const totalTime = times.reduce((a, b) => a + b, 0);
  const lines = new Map<number, QuoteLine>();
  const factor = 1 + q.marginPct / 100;
  items.forEach((it, i) => {
    let l = lines.get(it.part);
    if (!l) {
      l = { part: it.part, name: n.parts[it.part].id, quantity: 0, unitKg: 0, unitMaterial: 0, unitMachine: 0, unitPrice: 0, total: 0 };
      lines.set(it.part, l);
    }
    l.quantity++;
    l.unitKg += areas[i] * kgPerMm2;
    l.unitMaterial += totalArea > 0 ? (materialCost * areas[i]) / totalArea : 0;
    l.unitMachine += totalTime > 0 ? (machineCost * times[i]) / totalTime : 0;
  });
  for (const l of lines.values()) {
    l.total = (l.unitMaterial + l.unitMachine) * factor;
    l.unitKg /= l.quantity;
    l.unitMaterial /= l.quantity;
    l.unitMachine /= l.quantity;
    l.unitPrice = l.total / l.quantity;
  }
  const subtotal = materialCost + machineCost;
  return {
    sheets,
    chargedSheets: charged,
    sheetKg: sheetMm2 * kgPerMm2,
    materialKg,
    partsKg: totalArea * kgPerMm2,
    materialCost,
    machineSeconds,
    machineCost,
    subtotal,
    margin: subtotal * (q.marginPct / 100),
    total: subtotal * factor,
    lines: [...lines.values()].sort((a, b) => a.part - b.part),
    unplaced: n.solution.unplaced.length,
  };
});
