// Checks the web engine (apps/webengine) in Node.js: a drawing is read, nested and turned into a
// program, and every part placed the way the page draws it (turned about the origin, then moved)
// lies inside the sheet's margin.
//   node apps/webui/scripts/engine-check.mjs build-web/engine-st/apps/webengine/nestalis-engine.js drawing.dxf
import fs from 'node:fs';
import path from 'node:path';
import { pathToFileURL } from 'node:url';

const [enginePath, drawing] = process.argv.slice(2);
const create = (await import(pathToFileURL(path.resolve(enginePath)).href)).default;
const E = await create();
const fail = (what) => {
  console.error('FAILED:', what);
  process.exit(1);
};
const r = E.importFile(path.basename(drawing), new Uint8Array(fs.readFileSync(drawing)));
if (r.error || !r.parts.length) fail('import: ' + r.error);
const parts = r.parts.map((p) => ({ ...p, copies: 4 }));
const sheet = { width: 1200, height: 800 };
const margin = 10;
let improved = 0;
const sol = E.nest({ parts, sheet, spacing: 5, margin, rotations: [0, 90, 180, 270], seconds: 1 }, (kind) => kind === 'improved' && improved++);
if (!improved) fail('no layout reported while nesting');
if (sol.unplaced.length) fail(sol.unplaced.length + ' parts not placed');
if (sol.items.length !== parts.length * 4) fail('placed ' + sol.items.length);
for (const it of sol.items) {
  const p = parts[it.part];
  const a = (it.rot * Math.PI) / 180;
  for (let i = 0; i < p.outer.length; i += 2) {
    const x = p.outer[i] * Math.cos(a) - p.outer[i + 1] * Math.sin(a) + it.x;
    const y = p.outer[i] * Math.sin(a) + p.outer[i + 1] * Math.cos(a) + it.y;
    if (x < margin - 0.01 || y < margin - 0.01 || x > sheet.width - margin + 0.01 || y > sheet.height - margin + 0.01)
      fail(`part ${p.id} at (${x.toFixed(2)}, ${y.toFixed(2)}) is outside the margin`);
  }
}
const c = E.cut({ parts, sheet, sheets: sol.sheets, items: sol.items, spacing: 5, post: 'iso', params: { feed: 3000 } });
if (!(c.seconds > 0) || !/G0?1 /.test(c.program ?? '')) fail('program');
if (!E.sheetDxf({ parts, sheet, items: sol.items, index: 0 }).includes('ENTITIES')) fail('DXF');
// The cutting step by step (the simulation) takes as long as the plan says.
const plan = E.sheetPlan({ parts, sheet, sheets: sol.sheets, items: sol.items, spacing: 5, params: { feed: 3000 }, index: 0 });
if (!plan.contours.length || Math.abs(plan.steps[plan.steps.length - 2] - plan.seconds) > 1e-6) fail('sheet plan');
// By hand: every move goes to a free place, and nothing overlaps.
let st = E.layoutReset({ parts, sheet, spacing: 5, margin, items: sol.items, sheets: sol.sheets });
st = E.layoutMove(0, sheet.width / 2, sheet.height / 2, 90, 0);
st = E.layoutAdd(1, 0);
if (!st.ok || st.items.length !== sol.items.length + 1) fail('adding a copy by hand');
st = E.layoutFill(2, st.items[st.items.length - 1].sheet, [0, 90], 5);
if (Array.from(st.conflicts).some((c) => c)) fail('parts placed by hand overlap');
// Zones no part may use, 45 degree turns, the remnant cut and a post written as a definition.
const zoned = { ...sheet, zones: [{ x: 0, y: 0, w: 300, h: sheet.height }] };
const zs = E.nest({ parts, sheet: zoned, spacing: 5, margin, rotations: [0, 45, 90], seconds: 0 }, () => {});
for (const it of zs.items) {
  const p = parts[it.part];
  const a = (it.rot * Math.PI) / 180;
  for (let i = 0; i < p.outer.length; i += 2)
    if (p.outer[i] * Math.cos(a) - p.outer[i + 1] * Math.sin(a) + it.x < 300 - 0.01) fail('a part lies in a zone');
}
const own = { ...E.postDefinition('iso'), fin: ['M30 (OWN END)'] };
const oc = E.cut({ parts, sheet, sheets: sol.sheets, items: sol.items, spacing: 5, post: own, params: { feed: 3000 }, extras: { remnants: Array(sol.sheets).fill(1100), skeletonStep: 0 } });
if (!oc.program.includes('OWN END')) fail('own post');
if (!oc.check?.ok) fail('program check: ' + (oc.check?.problems ?? []).join('; '));
// Cutting tables: the setting for a thickness, and there and back as CSV.
const table = E.cutTables()[0];
if (!(E.cutSetting({ table, material: 'steel', thickness: 3 }).setting.feed > 0)) fail('cutting table');
if (!E.tableFromCsv(E.tableToCsv(table)).ok) fail('cutting table as CSV');
// A part bigger than the sheet is reported; a picture becomes a part of its size.
const big = { id: 'big', outer: new Float64Array([0, 0, 5000, 0, 5000, 10, 0, 10]), holes: [], marks: [], copies: 1 };
if (!E.checkParts({ parts: [big], sheet, margin, thickness: 3, kerf: 0, rotations: [0, 90] })[0].some((i) => i.kind === 'tooBig')) fail('part check');
const traced = E.traceImage({ mask: new Uint8Array(400).fill(1), width: 20, height: 20, mmPerPixel: 5, smooth: 0, name: 'square' });
if (!(traced.parts ?? traced).length) fail('picture to part');
console.log(`engine ${E.version()}: ${r.parts.length} kinds, ${sol.items.length} placed on ${sol.sheets} sheet(s), ${(sol.density * 100).toFixed(1)} %, program of ${c.program.split('\n').length} lines: correct`);
process.exit(0);
