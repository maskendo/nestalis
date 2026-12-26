// The jobs kept in this browser: every job with parts is in the list by itself, with a picture,
// and opens where it was left. And the parts of one's own library.
import { effect, signal } from '@preact/signals';
import type { EnginePart } from './engine/types';
import { partPath } from './geometry';
import { t } from './i18n';
import { jobId, json2part, nested, newKey, newProject, part2json, parts, projectName, restore, savedAt, say, sheet, snapshot, step, stopNesting } from './state';
import { get, put, readSetting, remove, writeSetting } from './store';

export interface JobEntry {
  id: string;
  name: string;
  updated: number;
  kinds: number;
  copies: number;
  sheets: number;
  density: number;
  material: string;
  thickness: number;
  picture: string;
}

export const jobs = signal<JobEntry[]>(readSetting<JobEntry[]>('jobs', []));

function picture(): string {
  const n = nested.value;
  const W = 240,
    H = 132;
  const c = document.createElement('canvas');
  c.width = W;
  c.height = H;
  const ctx = c.getContext('2d')!;
  const FILL = ['#5b77e6', '#8b6be0', '#3fa3b8'];
  const colors = new Map(parts.value.map((p) => [p.key, p.color]));
  if (n && n.solution.items.length) {
    const k = Math.min((W - 8) / n.sheet.width, (H - 8) / n.sheet.height);
    ctx.translate((W - n.sheet.width * k) / 2, (H - n.sheet.height * k) / 2);
    ctx.scale(k, k);
    ctx.fillStyle = 'rgba(130,145,175,.22)';
    ctx.fillRect(0, 0, n.sheet.width, n.sheet.height);
    for (const it of n.solution.items) {
      if (it.sheet) continue;
      ctx.save();
      ctx.translate(it.x, it.y);
      ctx.rotate((it.rot * Math.PI) / 180);
      ctx.fillStyle = FILL[colors.get(n.keys[it.part]) ?? 0];
      ctx.fill(partPath(n.parts[it.part]), 'evenodd');
      ctx.restore();
    }
  } else {
    // Not nested yet: the first parts, in a row.
    const list = parts.value.slice(0, 5);
    const cell = W / Math.max(1, list.length);
    list.forEach((p, i) => {
      const k = Math.min((cell - 10) / p.w, (H - 30) / p.h);
      ctx.save();
      ctx.translate(i * cell + (cell - p.w * k) / 2, (H - p.h * k) / 2);
      ctx.scale(k, k);
      ctx.fillStyle = FILL[p.color];
      ctx.fill(partPath(p.part), 'evenodd');
      ctx.restore();
    });
  }
  return c.toDataURL('image/webp', 0.8);
}

/** Keeps the list of jobs up to date, each time the job is saved. */
export function startJobs() {
  effect(() => {
    if (!savedAt.value) return;
    keep().catch(() => {});
  });
}

async function keep() {
  const id = jobId.peek();
  if (!id || !parts.peek().length) return;
  const n = nested.peek();
  const s = sheet.peek();
  const entry: JobEntry = {
    id,
    name: projectName.peek(),
    updated: Date.now(),
    kinds: parts.peek().length,
    copies: parts.peek().reduce((a, p) => a + p.part.copies, 0),
    sheets: n?.solution.sheets ?? 0,
    density: n?.solution.density ?? 0,
    material: s.material,
    thickness: s.thickness,
    picture: picture(),
  };
  await put('job:' + id, snapshot());
  jobs.value = [entry, ...jobs.peek().filter((j) => j.id !== id)].slice(0, 200);
  writeSetting('jobs', jobs.peek());
}

export async function openJob(id: string) {
  const d = await get<any>('job:' + id);
  if (!d) {
    say(t('That job is no longer in this browser.'), 'error');
    return;
  }
  stopNesting();
  restore({ ...d, id });
  step.value = nested.value ? 'nest' : 'parts';
}

export async function removeJob(id: string) {
  await remove('job:' + id);
  jobs.value = jobs.value.filter((j) => j.id !== id);
  writeSetting('jobs', jobs.value);
  if (jobId.value === id) newProject();
}

/** A copy of a job, to change it without losing the first one. */
export async function duplicateJob(id: string) {
  const d = await get<any>('job:' + id);
  const e = jobs.value.find((j) => j.id === id);
  if (!d || !e) return;
  const copy = { ...e, id: newKey(), name: t('%1 (copy)', e.name || t('Untitled job')), updated: Date.now() };
  await put('job:' + copy.id, { ...d, id: copy.id, name: copy.name });
  jobs.value = [copy, ...jobs.value];
  writeSetting('jobs', jobs.value);
}

// ------------------------------------------------------------------------------------- my parts

export const myParts = signal<EnginePart[]>([]);

export async function loadMyParts() {
  try {
    myParts.value = ((await get<any[]>('my-parts')) ?? []).map(json2part);
  } catch {
    /* storage may be off */
  }
}

export async function keepPart(p: EnginePart) {
  const { rotations, filler, urgent, ...plain } = p;
  myParts.value = [{ ...plain, copies: 1 }, ...myParts.value.filter((m) => m.id !== p.id)];
  await put('my-parts', myParts.value.map(part2json));
  say(t('%1 is in your library, for any other job.', p.id), 'ok');
}

export async function forgetPart(id: string) {
  myParts.value = myParts.value.filter((m) => m.id !== id);
  await put('my-parts', myParts.value.map(part2json));
}
