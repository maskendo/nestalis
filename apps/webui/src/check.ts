// What may not cut well in each part, for the material, the machine and the sheet of the job:
// looked at by the engine every time something changes.
import { computed, effect, signal } from '@preact/signals';
import { engine } from './engine/client';
import type { PartIssue } from './engine/types';
import { num, t } from './i18n';
import { cutParams, nestSettings, parts, rotations, running, sheet } from './state';

export const issues = signal<Map<string, PartIssue[]>>(new Map());
/** The worst of a part's: 2 error, 1 warning, 0 note or nothing. */
export const worst = (list?: PartIssue[]) => Math.max(0, ...(list ?? []).map((i) => i.severity));
export const flagged = computed(() => parts.value.filter((p) => p.part.copies > 0 && worst(issues.value.get(p.key)) > 0));

export function startCheck() {
  let timer = 0,
    ask = 0;
  effect(() => {
    const list = parts.value;
    const s = sheet.value;
    const kerf = cutParams.value.kerf;
    const turns = rotations(nestSettings.value.rotation);
    if (running.value) return;
    clearTimeout(timer);
    const mine = ++ask;
    timer = window.setTimeout(() => {
      if (!list.length) {
        issues.value = new Map();
        return;
      }
      engine
        .checkParts({ parts: list.map((p) => p.part), sheet: { width: s.width, height: s.height }, margin: s.margin, thickness: s.thickness, kerf, rotations: turns })
        .then((r) => {
          if (mine === ask) issues.value = new Map(list.map((p, i) => [p.key, r[i]]));
        })
        .catch(() => {});
    }, 400);
  });
}

export function describe(i: PartIssue): string {
  const mm = num(i.size, i.size % 1 ? 1 : 0);
  const one = i.count === 1;
  switch (i.kind) {
    case 'tooBig':
      return t('Bigger than the sheet in every turn it may take (%1 mm long).', mm);
    case 'belowKerf':
      return one ? t('One place thinner than the beam (%1 mm): it will be burnt away.', mm) : t('%1 places thinner than the beam (%2 mm): they will be burnt away.', i.count, mm);
    case 'smallHoles':
      return one
        ? t('One hole smaller than the thickness (%1 mm): it may come out conical, or not at all.', mm)
        : t('%1 holes smaller than the thickness (the smallest, %2 mm): they may come out conical, or not at all.', i.count, mm);
    case 'narrowSlots':
      return one
        ? t('One slot in a hole narrower than the thickness (%1 mm): the beam may not get through cleanly.', mm)
        : t('%1 slots in the holes narrower than the thickness (%2 mm): the beam may not get through cleanly.', i.count, mm);
    case 'narrowNotches':
      return one ? t('One notch in the outline narrower than the thickness (%1 mm).', mm) : t('%1 notches in the outline narrower than the thickness (%2 mm).', i.count, mm);
    case 'thinWebs':
      return one
        ? t('One place where the material is narrower than the thickness (%1 mm): between holes or near the edge.', mm)
        : t('%1 places where the material is narrower than the thickness (%2 mm): between holes or near the edge.', i.count, mm);
    case 'smallPart':
      return t('Small part (%1 mm): it may tip or fall between the slats. Micro-joints help.', mm);
    case 'holeNearBend':
      return one ? t('One hole %1 mm from a bend line: the bend will pull it out of shape.', mm) : t('%1 holes too near a bend line (the nearest, %2 mm): the bend will pull them out of shape.', i.count, mm);
    case 'shortFlange':
      return one ? t('One flange too short for the die (%1 mm).', mm) : t('%1 flanges too short for the die (the shortest, %2 mm).', i.count, mm);
    case 'bendThroughHole':
      return t('A bend line runs across a hole: the bend will not be straight there. A relief cut along the line helps.');
    case 'bendsCross':
      return t('Bend lines cross on the part: it cannot be bent like that. Cut a relief where they meet, or check the lines.');
    default:
      return i.kind;
  }
}
