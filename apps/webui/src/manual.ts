// Placing parts by hand on the nested sheets, as in the desktop program: every move, turn or new
// copy goes to the free place nearest to where it was asked (the engine's ManualLayout, in the
// worker). The page's layout is what counts: the worker's copy is made again when it is gone.
import { batch, signal } from '@preact/signals';
import { engine } from './engine/client';
import type { LayoutState, Placement } from './engine/types';
import { placedBox } from './geometry';
import { t } from './i18n';
import { conflicts, currentSheet, nested, rotations, running, say, selectedItem, updateCut } from './state';

/** Working on a change by hand (filling a sheet can take some seconds). */
export const busy = signal(false);

let synced = -1; // the worker generation that has the layout
let syncedLayout: unknown = null; // and which layout it has

async function ensure() {
  const n = nested.value;
  if (!n) throw new Error('no layout');
  if (synced === engine.generation && syncedLayout === n.solution) return;
  await engine.layoutReset({
    parts: n.parts,
    sheet: { width: n.sheet.width, height: n.sheet.height, zones: n.sheet.zones },
    spacing: n.sheet.spacing,
    margin: n.sheet.margin,
    items: n.solution.items,
    sheets: n.solution.sheets,
  });
  synced = engine.generation;
  syncedLayout = n.solution;
}

/** The engine's layout becomes the page's. */
function apply(st: LayoutState) {
  const n = nested.value;
  if (!n) return;
  const placed = new Array(n.parts.length).fill(0);
  for (const it of st.items) placed[it.part]++;
  const unplaced: number[] = [];
  const fillersLeft: number[] = [];
  n.parts.forEach((p, i) => {
    for (let k = placed[i]; k < p.copies; k++) (p.filler ? fillersLeft : unplaced).push(i);
  });
  const solution = {
    ...n.solution,
    items: st.items,
    sheets: st.sheets,
    density: st.density,
    utilization: st.utilization,
    usedWidth: st.usedWidth,
    unplaced,
    fillersLeft,
    cancelled: false,
  };
  batch(() => {
    nested.value = { ...n, solution };
    conflicts.value = st.conflicts.some((c) => c) ? st.conflicts : null;
    if (currentSheet.value >= st.sheets) currentSheet.value = st.sheets - 1;
  });
  syncedLayout = solution;
  updateCut();
}

async function run(op: () => Promise<LayoutState>, refused?: string): Promise<LayoutState | null> {
  if (running.value || !nested.value || busy.value) return null;
  busy.value = true;
  try {
    await ensure();
    const st = await op();
    apply(st);
    if (st.ok === false && refused) say(refused, 'error');
    return st;
  } catch (e) {
    if ((e as Error).message !== 'stopped') say(t('That could not be done: %1', String((e as Error).message)), 'error');
    return null;
  } finally {
    busy.value = false;
  }
}

/** Moves item `index` to (x, y) (its reference point), or as near as there is room. */
export function moveItem(index: number, x: number, y: number, rot?: number, sheet?: number) {
  const it = nested.value?.solution.items[index];
  if (!it) return Promise.resolve(null);
  return run(() => engine.layoutMove(index, x, y, rot ?? it.rot, sheet ?? it.sheet), t('There is no room for it there.'));
}

/** Where to put a part turned to `rot` so that its box keeps the centre it has now. */
function sameCentre(index: number, rot: number): { x: number; y: number } | null {
  const n = nested.value;
  const it = n?.solution.items[index];
  if (!n || !it) return null;
  const p = n.parts[it.part];
  const now = placedBox(p, it);
  const turned = placedBox(p, { ...it, rot, x: 0, y: 0 });
  return {
    x: (now.minX + now.maxX) / 2 - (turned.minX + turned.maxX) / 2,
    y: (now.minY + now.maxY) / 2 - (turned.minY + turned.maxY) / 2,
  };
}

/** Turns item `index` a quarter (or `step` degrees) about its centre. */
export function turnItem(index: number, step = 90) {
  const n = nested.value;
  const it = n?.solution.items[index];
  if (!n || !it) return;
  const allowed = n.parts[it.part].rotations;
  let rot = (((it.rot + step) % 360) + 360) % 360;
  if (allowed && allowed.length) {
    // The next turn the part may take.
    const norm = allowed.map((a) => ((a % 360) + 360) % 360).sort((a, b) => a - b);
    rot = norm.find((a) => a > it.rot + 1e-6) ?? norm[0];
    if (Math.abs(rot - it.rot) < 1e-6) {
      say(t('This part may not be turned.'), 'error');
      return;
    }
  }
  const at = sameCentre(index, rot);
  if (at) moveItem(index, at.x, at.y, rot);
}

export async function removeItem(index: number) {
  const st = await run(() => engine.layoutRemove(index));
  if (st) selectedItem.value = null;
}

/** One more copy of the part of item `index` (or of part `part`), where there is room. */
export async function addCopy(part: number, rot = 0) {
  const st = await run(() => engine.layoutAdd(part, rot), t('There is no room for another one.'));
  if (st?.ok) {
    const last = st.items.length - 1;
    selectedItem.value = last;
    currentSheet.value = st.items[last].sheet;
  }
}

/** Fills the room left on the current sheet with copies of `part`. */
export async function fillSheet(part: number) {
  const n = nested.value;
  if (!n) return;
  const own = n.parts[part].rotations;
  say(t('Filling the sheet…'), 'info', 60000);
  const st = await run(() => engine.layoutFill(part, currentSheet.value, own?.length ? own : rotations('90'), 2000));
  if (st) say(st.added ? (st.added === 1 ? t('1 copy added.') : t('%1 copies added.', st.added)) : t('There is no room for another one.'), st.added ? 'ok' : 'error');
}

/** Puts item `index` on another sheet (a new one past the last), where there is room. */
export function toSheet(index: number, sheet: number) {
  const n = nested.value;
  const it = n?.solution.items[index];
  if (!n || !it) return;
  const b = placedBox(n.parts[it.part], { ...it, x: 0, y: 0 });
  return moveItem(index, n.sheet.margin - b.minX, n.sheet.margin - b.minY, it.rot, sheet).then((st) => {
    if (st?.ok) currentSheet.value = Math.min(sheet, st.sheets - 1);
  });
}

export function nudge(index: number, dx: number, dy: number) {
  const it: Placement | undefined = nested.value?.solution.items[index];
  if (it) moveItem(index, it.x + dx, it.y + dy);
}
