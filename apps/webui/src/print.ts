// Documents to print or save as PDF (the browser's own print window): the shop sheet, with a
// drawing of each sheet and its parts, and the quote.
import { asCircle, marksPath, partPath, ringBox, svgPath } from './geometry';
import { duration, money, num, percent, t } from './i18n';
import { quote } from './quote';
import { cutParams, cutResult, nested, parts, projectName, quoteSettings, sheet } from './state';
import { materialName } from './ui/names';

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

function page(title: string, body: string, kind = '') {
  let box = document.getElementById('print');
  if (!box) {
    box = document.createElement('div');
    box.id = 'print';
    document.body.appendChild(box);
  }
  const date = new Date().toLocaleDateString(document.documentElement.lang || undefined);
  // Labels go edge to edge on the sheet: no header, no margins.
  box.className = kind;
  document.documentElement.classList.toggle('print-labels', kind === 'labels');
  box.innerHTML = kind === 'labels' ? body : `<header class="p-head"><div><b>${esc(title)}</b><br><span>${esc(projectName.value || t('Untitled job'))} · ${esc(date)}</span></div><div class="p-brand">Nestalis</div></header>${body}`;
  const done = () => {
    box!.innerHTML = '';
    document.documentElement.classList.remove('print-labels');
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

// ------------------------------------------------------------------------------------- labels

/** Bar and space widths of the 107 Code 128 symbols (the last one, stop, has 7). */
const CODE128 =
  '212222 222122 222221 121223 121322 131222 122213 122312 132212 221213 221312 231212 112232 122132 122231 113222 123122 123221 223211 221132 221231 213212 223112 312131 311222 321122 321221 312212 322112 322211 212123 212321 232121 111323 131123 131321 112313 132113 132311 211313 231113 231311 112133 112331 132131 113123 113321 133121 313121 211331 231131 213113 213311 213131 311123 311321 331121 312113 312311 332111 314111 221411 431111 111224 111422 121124 121421 141122 141221 112214 112412 122114 122411 142112 142211 241211 221114 413111 241112 134111 111242 121142 121241 114212 124112 124211 411212 421112 421211 212141 214121 412121 111143 111341 131141 114113 114311 411113 411311 113141 114131 311141 411131 211412 211214 211232 2331112'.split(
    ' ',
  );
/** A Code 128 (set B) as an SVG `width` mm wide at most and `height` mm high. */
export function barcode(text: string, width: number, height: number): string {
  const values = [...text].map((c) => Math.max(0, Math.min(94, c.charCodeAt(0) - 32)));
  const sum = values.reduce((s, v, i) => s + v * (i + 1), 104) % 103;
  let x = 0,
    bars = '';
  for (const v of [104, ...values, sum, 106])
    [...CODE128[v]].forEach((w, i) => {
      if (i % 2 === 0) bars += `M${x} 0h${w}v1h-${w}z`;
      x += Number(w);
    });
  const module = Math.min(0.33, width / (x + 20));
  return `<svg width="${(x * module).toFixed(2)}mm" height="${height}mm" viewBox="0 0 ${x} 1" preserveAspectRatio="none"><path d="${bars}" fill="#000"/></svg>`;
}

/** Sticky labels (A4, 3 × 8 of 70 × 37 mm): one per kind of part and sheet, with its barcode. */
export function printLabels() {
  const n = nested.value;
  if (!n) return;
  const cells: string[] = [];
  n.parts.forEach((p, i) => {
    const on = n.solution.items.filter((it) => it.part === i);
    if (!on.length) return;
    const b = ringBox(p.outer);
    const sheets = [...new Set(on.map((it) => it.sheet + 1))].sort((a, c) => a - c);
    const code = `S${i + 1}-X${on.length}`;
    cells.push(`<div class="p-label"><div class="p-label-head"><span class="p-chip">${i + 1}</span><div><b>${esc(p.id)}</b><br><span>${num(b.maxX - b.minX)} × ${num(b.maxY - b.minY)} mm · ${esc(t('%1 pcs', num(on.length)))} · ${esc(sheets.length === 1 ? t('sheet %1', sheets[0]) : t('sheets %1', sheets.join(', ')))}</span></div></div>
<div class="p-label-job">${esc(projectName.value || t('Untitled job'))} · ${esc(materialName(sheet.value.material))} ${num(sheet.value.thickness, sheet.value.thickness % 1 ? 1 : 0)} mm</div>${barcode(code, 62, 9)}<div class="p-code">${code}</div></div>`);
  });
  page(t('Labels'), `<div class="p-labels">${cells.join('')}</div>`, 'labels');
}

// ------------------------------------------------------------------------------------- part drawings

/** One drawing per part, two to a page: its shape with its size, and its holes in a table. */
export function printParts() {
  const s = sheet.value;
  const density = quoteSettings.value.density;
  const body = parts.value
    .map((u) => {
      const { d, w, h } = svgPath(u.part);
      const pad = Math.max(w, h) * 0.14;
      const f = Math.max(w, h) * 0.034;
      const line = (x1: number, y1: number, x2: number, y2: number) => `<line x1="${x1}" y1="${y1}" x2="${x2}" y2="${y2}" stroke="#444" stroke-width="${f * 0.06}"/>`;
      const y = h + pad * 0.45,
        x = -pad * 0.45;
      const dims = `${line(0, y, w, y)}${line(0, y - f * 0.5, 0, y + f * 0.5)}${line(w, y - f * 0.5, w, y + f * 0.5)}<text x="${w / 2}" y="${y + f * 1.3}" font-size="${f}" text-anchor="middle">${num(w, w % 1 ? 1 : 0)}</text>
${line(x, 0, x, h)}${line(x - f * 0.5, 0, x + f * 0.5, 0)}${line(x - f * 0.5, h, x + f * 0.5, h)}<text transform="translate(${x - f * 0.5} ${h / 2}) rotate(-90)" font-size="${f}" text-anchor="middle">${num(h, h % 1 ? 1 : 0)}</text>`;
      const box = ringBox(u.part.outer);
      const rounds = new Map<string, number>();
      let marks = '';
      let others = 0;
      for (const r of u.part.holes) {
        const c = asCircle(r);
        if (!c) {
          others++;
          continue;
        }
        const key = num(c.d, 1);
        rounds.set(key, (rounds.get(key) ?? 0) + 1);
        const cx = c.cx - box.minX,
          cy = c.cy - box.minY,
          q = c.d * 0.65;
        if (u.part.holes.length <= 60) marks += line(cx - q, cy, cx + q, cy) + line(cx, cy - q, cx, cy + q);
      }
      const holes = [...rounds.entries()].map(([dd, k]) => `${k} × Ø ${dd}`).concat(others ? [t('%1 other holes', others)] : []);
      return `<section class="p-part"><h2>${esc(u.part.id)} <span>· ${esc(t('%1 pcs', num(u.part.copies)))}</span></h2>
<svg viewBox="${-pad} ${-pad * 0.3} ${w + pad * 1.3} ${h + pad * 1.4}"><path d="${d}" fill="#eef1fb" fill-rule="evenodd" stroke="#1a2a6c" stroke-width="${f * 0.12}"/><path d="${marksPath(u.part)}" fill="none" stroke="#c0651a" stroke-width="${f * 0.1}" stroke-dasharray="${f * 0.5} ${f * 0.3}"/>${marks}${dims}</svg>
<table class="p-facts"><tr><td>${esc(t('Material'))}</td><td>${esc(materialName(s.material))} · ${num(s.thickness, s.thickness % 1 ? 1 : 0)} mm</td><td>${esc(t('Weight'))}</td><td>${esc(t('%1 kg', num(u.area * s.thickness * density * 1e-6, 3)))}</td></tr>
<tr><td>${esc(t('Size'))}</td><td>${num(w, 1)} × ${num(h, 1)} mm</td><td>${esc(t('Holes'))}</td><td>${esc(holes.join(', ') || '—')}</td></tr></table></section>`;
    })
    .join('');
  if (body) page(t('Part drawings'), body);
}
