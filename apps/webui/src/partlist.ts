// The list of parts of an ERP or a spreadsheet (CSV): one line per part with its drawing, how many
// and, if given, its name. As the desktop program reads it: semicolon, comma or tab; the header in
// any of the languages, or none. A line with a width and a height instead of a drawing is a
// rectangle, and with a diameter a disc.
import { engine } from './engine/client';
import type { EnginePart } from './engine/types';
import { t } from './i18n';
import { quote } from './quote';
import { addParts, baseName, fileKinds, parts, save, say, setCopies } from './state';

const HEAD = {
  file: ['archivo', 'fichero', 'file', 'filename', 'drawing', 'dibujo', 'plano', 'datei', 'zeichnung', 'fichier', 'plan', '文件', '图纸'],
  qty: ['cantidad', 'cant', 'uds', 'unidades', 'qty', 'quantity', 'copies', 'pcs', 'menge', 'anzahl', 'stück', 'quantité', 'quantite', 'qté', '数量'],
  name: ['nombre', 'pieza', 'referencia', 'ref', 'name', 'part', 'bezeichnung', 'teil', 'nom', 'pièce', 'désignation', '名称', '零件'],
  width: ['ancho', 'anchura', 'largo', 'width', 'length', 'breite', 'länge', 'largeur', 'longueur', '宽', '宽度', '长度'],
  height: ['alto', 'altura', 'height', 'höhe', 'hauteur', '高', '高度'],
  diameter: ['diámetro', 'diametro', 'ø', 'diameter', 'durchmesser', 'diamètre', 'diametre', '直径'],
  filler: ['relleno', 'filler', 'füllteil', 'remplissage', '填充'],
  urgent: ['urgente', 'urgent', 'dringend', '加急'],
};
const clean = (s: string) => s.trim().replace(/^"|"$/g, '').trim();
const yes = (s?: string) => !!s && !/^(0|no|nein|non|false)$/i.test(s);
const stem = (s: string) => s.replace(/^.*[\\/]/, '').replace(/\.(dxf|svg)$/i, '').toLowerCase();

/** A rectangle or a disc of the size a line gives. */
function plain(id: string, w: number, h: number, d: number): EnginePart | null {
  if (d > 0) {
    const n = Math.max(48, Math.min(180, Math.round(d)));
    const outer = new Float64Array(n * 2);
    for (let i = 0; i < n; i++) {
      outer[i * 2] = d / 2 + (d / 2) * Math.cos((2 * Math.PI * i) / n);
      outer[i * 2 + 1] = d / 2 + (d / 2) * Math.sin((2 * Math.PI * i) / n);
    }
    return { id, outer, holes: [], marks: [], copies: 1 } as EnginePart;
  }
  return w > 0 && h > 0 ? ({ id, outer: new Float64Array([0, 0, w, 0, w, h, 0, h]), holes: [], marks: [], copies: 1 } as EnginePart) : null;
}

export async function readList(file: File, drawings: File[]) {
  const lines = (await file.text()).replace(/^\uFEFF/, '').split(/\r?\n/);
  const first = lines.find((l) => l.trim() && !l.startsWith('#')) ?? '';
  const sep = [';', '\t', ','].reduce((a, b) => (first.split(b).length > first.split(a).length ? b : a));
  let col = { file: 0, qty: 1, name: 2, width: -1, height: -1, diameter: -1, filler: -1, urgent: -1 };
  const headCells = first.split(sep).map((c) => clean(c).toLowerCase().replace(/\s*[([]?mm[)\]]?$/, ''));
  const find = (words: string[]) => headCells.findIndex((c) => words.includes(c));
  const header = find(HEAD.file) >= 0 || find(HEAD.qty) >= 0;
  if (header) col = { file: find(HEAD.file), qty: find(HEAD.qty), name: find(HEAD.name), width: find(HEAD.width), height: find(HEAD.height), diameter: find(HEAD.diameter), filler: find(HEAD.filler), urgent: find(HEAD.urgent) };
  if (col.file < 0) col.file = col.name;
  const missing: string[] = [];
  const out: EnginePart[] = [];
  const cache = new Map<string, EnginePart[]>();
  let updated = 0,
    seenHeader = !header;
  for (let i = 0; i < lines.length; i++) {
    const line = lines[i];
    if (!line.trim() || line.startsWith('#')) continue;
    if (!seenHeader) {
      seenHeader = true;
      continue;
    }
    const cells = line.split(sep).map(clean);
    const name = cells[col.file] ?? '';
    const qty = col.qty >= 0 ? parseInt((cells[col.qty] ?? '').replace(/[^\d]/g, ''), 10) : 1;
    if (!name || !Number.isFinite(qty)) {
      missing.push(t('line %1', i + 1));
      continue;
    }
    const mm = (c: number) => (c >= 0 ? parseFloat((cells[c] ?? '').replace(',', '.')) || 0 : 0);
    const drawing = drawings.find((d) => stem(d.name) === stem(name));
    if (!drawing) {
      // Not among the files chosen: perhaps it is in the list of the job already.
      const here = parts.value.filter((p) => p.part.id.toLowerCase() === stem(name) || p.part.id.toLowerCase() === (cells[col.name] ?? '').toLowerCase());
      here.forEach((p) => setCopies(p.key, qty));
      const made = here.length ? null : plain((col.name >= 0 && cells[col.name]) || name, mm(col.width), mm(col.height), mm(col.diameter));
      if (here.length) updated++;
      else if (made) out.push({ ...made, copies: qty, ...(yes(cells[col.filler]) ? { filler: true } : {}), ...(yes(cells[col.urgent]) ? { urgent: true } : {}) });
      else missing.push(name);
      continue;
    }
    let list = cache.get(drawing.name);
    if (!list) {
      const r = await engine.importFile(drawing.name, await drawing.arrayBuffer());
      list = r.parts;
      cache.set(drawing.name, list);
    }
    if (!list.length) {
      missing.push(name);
      continue;
    }
    const label = col.name >= 0 && col.name !== col.file ? cells[col.name] : '';
    for (const p of list)
      out.push({
        ...p,
        id: list.length === 1 && label ? label : p.id,
        copies: list.length === 1 ? qty : p.copies * qty,
        ...(yes(cells[col.filler]) ? { filler: true } : {}),
        ...(yes(cells[col.urgent]) ? { urgent: true } : {}),
      });
  }
  // Drawings chosen that the list does not name are parts too.
  for (const d of drawings) if (!cache.has(d.name)) out.push(...(await engine.importFile(d.name, await d.arrayBuffer())).parts);
  addParts(out);
  if (missing.length) say(t('Choose the drawings together with the list. Not found: %1', missing.slice(0, 6).join(', ') + (missing.length > 6 ? '…' : '')), 'error', 9000);
  else if (!out.length && updated) say(t('%1 quantities updated.', updated), 'ok');
}
fileKinds.list = readList;

/** The parts with their weight and price, for a spreadsheet. */
export function saveCosts() {
  const q = quote.value;
  if (!q) return;
  const n = (v: number, d: number) => v.toFixed(d).replace('.', ',');
  const rows = [
    [t('Part'), t('Copies'), t('kg each'), t('Material'), t('Machine'), t('Price each'), t('Amount')],
    ...q.lines.map((l) => [l.name, String(l.quantity), n(l.unitKg, 3), n(l.unitMaterial, 2), n(l.unitMachine, 2), n(l.unitPrice, 2), n(l.total, 2)]),
    [t('Total'), '', '', n(q.materialCost, 2), n(q.machineCost, 2), '', n(q.total, 2)],
  ];
  const cell = (s: string) => (/[;"\n]/.test(s) ? '"' + s.replace(/"/g, '""') + '"' : s);
  save(`${baseName()}.csv`, '\uFEFF' + rows.map((r) => r.map(cell).join(';')).join('\r\n') + '\r\n', 'text/csv');
}
