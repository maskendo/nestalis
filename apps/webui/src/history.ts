// Undo and redo: the parts, the sheet and the layout as they were before each change.
import { batch, computed, effect, signal } from '@preact/signals';
import type { Nested, SheetSettings, UiPart } from './state';
import { conflicts, cutPaths, nested, parts, running, selectedItem, sheet, updateCut } from './state';

interface State {
  parts: UiPart[];
  sheet: SheetSettings;
  nested: Nested | null;
}

const past = signal<State[]>([]);
const future = signal<State[]>([]);
export const canUndo = computed(() => past.value.length > 0);
export const canRedo = computed(() => future.value.length > 0);

let current: State | null = null;
let restoring = false;
let timer = 0;

/** Starts keeping the history (after the job kept in the browser is loaded). */
export function startHistory() {
  current = { parts: parts.value, sheet: sheet.value, nested: nested.value };
  effect(() => {
    const now: State = { parts: parts.value, sheet: sheet.value, nested: nested.value };
    if (running.value) return; // a nesting is one change: from before it to its result
    if (restoring) {
      current = now;
      return;
    }
    // Changes close together (typing a number) are one step.
    clearTimeout(timer);
    const before = current;
    timer = window.setTimeout(() => {
      if (!before || (before.parts === now.parts && before.sheet === now.sheet && before.nested === now.nested)) return;
      past.value = [...past.value.slice(-79), before];
      future.value = [];
    }, 350);
    current = now;
  });
}

function go(from: typeof past, to: typeof future) {
  const list = from.value;
  if (!list.length || running.value) return;
  clearTimeout(timer);
  const target = list[list.length - 1];
  restoring = true;
  batch(() => {
    from.value = list.slice(0, -1);
    to.value = [...to.value, { parts: parts.value, sheet: sheet.value, nested: nested.value }];
    parts.value = target.parts;
    sheet.value = target.sheet;
    nested.value = target.nested;
    conflicts.value = null;
    selectedItem.value = null;
    cutPaths.value = null;
  });
  restoring = false;
  if (nested.value) updateCut();
}

export const undo = () => go(past, future);
export const redo = () => go(future, past);
