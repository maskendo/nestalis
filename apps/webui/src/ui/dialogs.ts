// Which window is open over the page (one at a time).
import { signal } from '@preact/signals';
import { notice } from '../state';

export type Window =
  | { kind: 'library' }
  | { kind: 'text' }
  | { kind: 'image'; file?: File }
  | { kind: 'editor'; key?: string }
  | { kind: 'jobs' }
  | { kind: 'zones' }
  | { kind: 'stock' }
  | { kind: 'compare' }
  | { kind: 'tables' }
  | { kind: 'post' }
  | { kind: 'check' }
  | { kind: 'help' };

export const dialog = signal<Window | null>(null);
export const openWindow = (w: Window) => {
  if (notice.value?.kind !== 'error') notice.value = null; // it would cover the window's title
  dialog.value = w;
};
export const closeWindow = () => (dialog.value = null);
