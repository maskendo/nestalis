// Documents to print or save as PDF (the browser's own print window): the shop sheet, with a
// drawing of each sheet and its parts, and the quote.
import { partPath, ringBox } from './geometry';
import { duration, money, num, percent, t } from './i18n';
import { quote } from './quote';
import { cutParams, cutResult, nested, parts, projectName, quoteSettings, sheet } from './state';
import { materialName } from './ui/Panels';

const FILL = ['#c9d3ff', '#ddd0ff', '#c4ebf2'];
const EDGE = ['#2c46b8', '#5a3cb0', '#1d6a7c'];

function esc(s: string) {
  return s.replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c]!);
}

/** A picture of one sheet, with the parts numbered as in the list. */
function sheetImage(index: number, numbers: Map<number, number>): string {
  const n = nested.value!;
  const W = 1600;
  const k = W / n.sheet.width;
  const H = Math.round(n.sheet.height * k);
  const c = document.createElement('canvas');
  c.width = W + 8;
  c.height = H + 8;
  const ctx = c.getContext('2d')!;
  ctx.fillStyle = '#fff';
  ctx.fillRect(0, 0, c.width, c.height);
  ctx.translate(4, 4);
  ctx.strokeStyle = '#555';
  ctx.lineWidth = 2;
  ctx.strokeRect(0, 0, W, H);
  const colorOf = new Map(parts.value.map((p) => [p.key, p.color]));
  const labels: [number, number, string][] = [];
  n.solution.items.forEach((it) => {
    if (it.sheet !== index) return;
    const p = n.parts[it.part];
    const color = colorOf.get(n.keys[it.part]) ?? 0;
    ctx.save();
    ctx.scale(k, k);
    ctx.translate(it.x, it.y);
    ctx.rotate((it.rot * Math.PI) / 180);
    const path = partPath(p);
    ctx.fillStyle = FILL[color];
    ctx.fill(path, 'evenodd');
    ctx.strokeStyle = EDGE[color];
    ctx.lineWidth = 1.5 / k;
    ctx.stroke(path);
    ctx.restore();
    const b = ringBox(p.outer);
    const a = (it.rot * Math.PI) / 180;
    const cx = (b.minX + b.maxX) / 2,
      cy = (b.minY + b.maxY) / 2;
    labels.push([(cx * Math.cos(a) - cy * Math.sin(a) + it.x) * k, (cx * Math.sin(a) + cy * Math.cos(a) + it.y) * k, String(numbers.get(it.part) ?? '')]);
  });
  ctx.font = '600 22px Inter, Arial, sans-serif';
  ctx.textAlign = 'center';
  ctx.textBaseline = 'middle';
  for (const [x, y, label] of labels) {
    ctx.lineWidth = 5;
    ctx.strokeStyle = '#fff';
    ctx.strokeText(label, x, y);
    ctx.fillStyle = '#111';
    ctx.fillText(label, x, y);
  }
  return c.toDataURL('image/png');
}

function page(title: string, body: string) {
  let box = document.getElementById('print');
  if (!box) {
    box = document.createElement('div');
    box.id = 'print';
    document.body.appendChild(box);
  }
  const date = new Date().toLocaleDateString(document.documentElement.lang || undefined);
  box.innerHTML = `<header class="p-head"><div><b>${esc(title)}</b><br><span>${esc(projectName.value || t('Untitled job'))} · ${esc(date)}</span></div><div class="p-brand">Nestalis</div></header>${body}`;
  const done = () => {
    box!.innerHTML = '';
    removeEventListener('afterprint', done);
  };
  addEventListener('afterprint', done);
  // Give the pictures a moment to be laid out.
  setTimeout(() => print(), 50);
}

/** The shop sheet: the job, then each sheet drawn with its parts and its cutting. */
export function printShopSheet() {
  const n = nested.value;
  if (!n) return;
  const s = sheet.value;
  const c = cutResult.value;
  const numbers = new Map<number, number>();
  n.parts.forEach((_, i) => numbers.set(i, i + 1));
  let body = `<table class="p-facts"><tr><td>${esc(t('Material'))}</td><td>${esc(materialName(s.material))} · ${num(s.thickness, s.thickness % 1 ? 1 : 0)} mm</td>
<td>${esc(t('Sheets'))}</td><td>${num(n.solution.sheets)} × ${num(n.sheet.width)} × ${num(n.sheet.height)} mm</td></tr>
<tr><td>${esc(t('Material used'))}</td><td>${percent(n.solution.density)}</td><td>${esc(t('Cutting time'))}</td><td>${c ? duration(c.seconds) : '—'}</td></tr></table>`;
  for (let i = 0; i < n.solution.sheets; i++) {
    const counts = new Map<number, number>();
    for (const it of n.solution.items) if (it.sheet === i) counts.set(it.part, (counts.get(it.part) ?? 0) + 1);
    const sc = c?.sheets[i];
    const rows = [...counts.entries()]
      .sort((a, b) => a[0] - b[0])
      .map(([p, q]) => `<tr><td class="n">${numbers.get(p)}</td><td>${esc(n.parts[p].id)}</td><td class="n">${num(q)}</td></tr>`)
      .join('');
    body += `<section class="p-sheet"><h2>${esc(t('Sheet %1', i + 1))}${sc ? ` <span>· ${esc(duration(sc.seconds))} · ${esc(t('%1 pierces', num(sc.pierces)))} · ${esc(t('%1 m', num(sc.cutLength / 1000, 1)))}</span>` : ''}</h2>
<img src="${sheetImage(i, numbers)}" alt="">
<table class="p-list"><thead><tr><th>#</th><th>${esc(t('Part'))}</th><th>${esc(t('Copies'))}</th></tr></thead><tbody>${rows}</tbody></table>
<div class="p-check">${esc(t('Cut by'))}: ________________ &nbsp; ${esc(t('Date'))}: ________ &nbsp; ${esc(t('Checked'))}: ☐</div></section>`;
  }
  page(t('Shop sheet'), body);
}

/** The quote: what the job costs, part by part, and in all. */
export function printQuote() {
  const q = quote.value;
  const n = nested.value;
  if (!q || !n) return;
  const qs = quoteSettings.value;
  const s = sheet.value;
  const rows = q.lines
    .map(
      (l) =>
        `<tr><td>${esc(l.name)}</td><td class="n">${num(l.quantity)}</td><td class="n">${num(l.unitKg, 3)}</td><td class="n">${money(l.unitPrice)}</td><td class="n">${money(l.total)}</td></tr>`,
    )
    .join('');
  const body = `${qs.customer ? `<p class="p-to">${esc(t('For'))}: <b>${esc(qs.customer)}</b></p>` : ''}
<table class="p-facts"><tr><td>${esc(t('Material'))}</td><td>${esc(materialName(s.material))} · ${num(s.thickness, s.thickness % 1 ? 1 : 0)} mm</td><td>${esc(t('Sheets'))}</td><td>${num(q.chargedSheets, q.chargedSheets % 1 ? 2 : 0)} × ${num(n.sheet.width)} × ${num(n.sheet.height)} mm</td></tr></table>
<table class="p-list p-quote"><thead><tr><th>${esc(t('Part'))}</th><th>${esc(t('Copies'))}</th><th>${esc(t('kg each'))}</th><th>${esc(t('Price each'))}</th><th>${esc(t('Amount'))}</th></tr></thead><tbody>${rows}</tbody></table>
<table class="p-total">
<tr><td>${esc(t('Material: %1 kg at %2/kg', num(q.materialKg, 1), money(qs.pricePerKg)))}</td><td class="n">${money(q.materialCost)}</td></tr>
<tr><td>${esc(t('Machine: %1 at %2/h', duration(q.machineSeconds), money(cutParams.value.costPerHour)))}</td><td class="n">${money(q.machineCost)}</td></tr>
<tr><td>${esc(t('Margin %1 %', num(qs.marginPct, qs.marginPct % 1 ? 1 : 0)))}</td><td class="n">${money(q.margin)}</td></tr>
<tr class="p-grand"><td>${esc(t('Total (taxes not included)'))}</td><td class="n">${money(q.total)}</td></tr></table>
${q.unplaced ? `<p class="p-note">${esc(t('%1 parts do not fit on the sheet and are not in this quote.', q.unplaced))}</p>` : ''}`;
  page(t('Quote'), body);
}
