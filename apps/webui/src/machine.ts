// The machine: its cutting table (the speeds follow the material and the thickness), the machines
// one keeps with their settings, and the postprocessors of one's own.
import { computed, effect, signal } from '@preact/signals';
import { engine } from './engine/client';
import type { CutParams, CutTable, PostInfo, TableMatch } from './engine/types';
import { num, size, t } from './i18n';
import { cutExtras, cutParams, newKey, ownPosts, postId, posts, say, sheet, type CutExtras, type OwnPost } from './state';
import { readSetting, writeSetting } from './store';

// ------------------------------------------------------------------------------------- tables

export const builtInTables = signal<CutTable[]>([]);
export const ownTables = signal<CutTable[]>(readSetting<CutTable[]>('tables', []));
export const tables = computed(() => [...builtInTables.value, ...ownTables.value]);
/** The table the machine follows ('': none, the speeds are the ones written). */
export const tableId = signal(readSetting('table', ''));
export const tableMatch = signal<TableMatch | null>(null);

export const FAMILIES = ['steel', 'stainless', 'aluminium', 'copper', 'titanium', 'wood', 'plastic'];
export const familyName = (f: string) =>
  ({ steel: t('Steel'), stainless: t('Stainless steel'), aluminium: t('Aluminium'), copper: t('Copper'), titanium: t('Titanium'), wood: t('Wood'), plastic: t('Plastic') })[f] ?? f;

/** A material's name as the engine knows its family by. */
export const engineMaterial = (m: string) => ({ Cu: 'copper', CuZn: 'brass' })[m] ?? m;

export function setOwnTables(list: CutTable[]) {
  ownTables.value = list;
  writeSetting('tables', list);
}

export const editableTable = (id: string) => ownTables.value.some((x) => x.id === id);

export function copyTable(from: CutTable): CutTable {
  const copy = { ...structuredClone(from), id: 'own-' + newKey(), name: t('%1 (copy)', t(from.name)) };
  setOwnTables([...ownTables.value, copy]);
  return copy;
}

/** What the table gives now, in words. */
export function describeMatch(m: TableMatch): string {
  if (m.kind === 'none') return t('The table has nothing for this material and thickness: the speeds stay as they are.');
  const s = m.setting;
  const from =
    m.kind === 'between' ? t('Between %1 and %2 mm: ', num(m.below, m.below % 1 ? 1 : 0), num(m.above, m.above % 1 ? 1 : 0)) : m.kind === 'thinner' ? t('As for %1 mm: ', num(m.above || s.thickness, 1)) : '';
  return from + [`${num(s.feed)} mm/min`, s.gas && s.pressure ? t('%1 at %2 bar', s.gas, num(s.pressure, s.pressure % 1 ? 1 : 0)) : s.gas, t('pierce %1 s', size(s.pierceSeconds)), t('kerf %1 mm', size(s.kerf))].filter(Boolean).join(' · ');
}

function followTable() {
  let ask = 0;
  effect(() => {
    const table = tables.value.find((x) => x.id === tableId.value);
    const { material, thickness } = sheet.value;
    writeSetting('table', tableId.value);
    const mine = ++ask;
    if (!table) {
      tableMatch.value = null;
      return;
    }
    engine
      .cutSetting(table, engineMaterial(material), thickness)
      .then((m) => {
        if (mine !== ask) return;
        tableMatch.value = m;
        if (m.kind === 'none') return;
        const s = m.setting;
        const next: CutParams = {
          ...cutParams.peek(),
          feed: Math.round(s.feed),
          pierceSeconds: +s.pierceSeconds.toFixed(3),
          kerf: +s.kerf.toFixed(3),
          leadIn: +s.leadIn.toFixed(2),
          power: s.power,
          gas: s.gas,
          gasPressure: +s.pressure.toFixed(2),
          markHolesBelow: +s.drillBelow.toFixed(2),
        };
        if (JSON.stringify(next) !== JSON.stringify(cutParams.peek())) cutParams.value = next;
      })
      .catch(() => {});
  });
}

// ------------------------------------------------------------------------------------- machines

export interface Machine {
  id: string;
  name: string;
  cut: CutParams;
  post: string;
  table: string;
  extras: CutExtras;
}
export const machines = signal<Machine[]>(readSetting<Machine[]>('machines', []));
export const machineId = signal(readSetting('machine', ''));

export function keepMachine(name: string, id = 'm-' + newKey()) {
  const m: Machine = { id, name, cut: cutParams.value, post: postId.value, table: tableId.value, extras: cutExtras.value };
  machines.value = [...machines.value.filter((x) => x.id !== id), m].sort((a, b) => a.name.localeCompare(b.name));
  machineId.value = id;
  writeSetting('machines', machines.value);
  writeSetting('machine', id);
  say(t('Machine saved: %1.', name), 'ok');
}

export function chooseMachine(id: string) {
  machineId.value = id;
  writeSetting('machine', id);
  const m = machines.value.find((x) => x.id === id);
  if (!m) return;
  cutParams.value = { ...cutParams.value, ...m.cut };
  cutExtras.value = { ...cutExtras.value, ...m.extras };
  postId.value = m.post;
  tableId.value = m.table;
}

export function forgetMachine(id: string) {
  machines.value = machines.value.filter((x) => x.id !== id);
  machineId.value = '';
  writeSetting('machines', machines.value);
  writeSetting('machine', '');
}

/** The machine chosen has been changed since it was saved. */
export const machineChanged = computed(() => {
  const m = machines.value.find((x) => x.id === machineId.value);
  if (!m) return false;
  const now = { cut: cutParams.value, post: postId.value, table: tableId.value, extras: cutExtras.value };
  return m.post !== now.post || m.table !== now.table || !same(m.cut, now.cut) || !same(m.extras, now.extras);
});
const same = (a: object, b: object) => Object.entries(b).every(([k, v]) => (a as Record<string, unknown>)[k] === v);

// ------------------------------------------------------------------------------------- posts

export const allPosts = computed<(PostInfo & { own?: boolean })[]>(() => [
  ...posts.value,
  ...ownPosts.value.map((p) => ({ id: p.id, name: p.nombre, description: String(p.descripcion ?? ''), extension: p.extension, own: true })),
]);

export async function copyPost(id: string): Promise<OwnPost> {
  const own = ownPosts.value.find((p) => p.id === id);
  const base = (own ? structuredClone(own) : await engine.postDefinition(id)) as OwnPost;
  const copy = { ...base, id: 'propio-' + newKey(), nombre: t('%1 (copy)', t(base.nombre)), descripcion: t(String(base.descripcion ?? '')) };
  ownPosts.value = [...ownPosts.value, copy];
  return copy;
}

export function setPost(post: OwnPost) {
  ownPosts.value = ownPosts.value.map((p) => (p.id === post.id ? post : p));
}

export function forgetPost(id: string) {
  ownPosts.value = ownPosts.value.filter((p) => p.id !== id);
  if (postId.value === id) postId.value = 'iso';
}

/** Postprocessors from a file of the desktop program (one or several). */
export function importPosts(json: string): number {
  const data = JSON.parse(json);
  const list = (Array.isArray(data) ? data : [data]).filter((p) => p && typeof p.nombre === 'string' && typeof p.extension === 'string');
  const added = list.map((p) => ({ ...p, id: posts.value.some((b) => b.id === p.id) || !p.id ? 'propio-' + newKey() : p.id }));
  ownPosts.value = [...ownPosts.value.filter((p) => !added.some((a) => a.id === p.id)), ...added];
  if (added.length) postId.value = added[added.length - 1].id;
  return added.length;
}

export function startMachine() {
  engine.cutTables().then((l) => (builtInTables.value = l)).catch(() => {});
  ownPosts.value = [...readSetting<OwnPost[]>('posts', []), ...ownPosts.value];
  let first = true;
  effect(() => {
    const l = ownPosts.value;
    if (!first) writeSetting('posts', l);
    first = false;
  });
  followTable();
}
