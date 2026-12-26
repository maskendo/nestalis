// How the page looks: the theme, and what is written on the parts.
import { effect, signal } from '@preact/signals';
import { readSetting, writeSetting } from './store';

export type Theme = 'dark' | 'light';
export type ThemeChoice = Theme | 'auto';
const system = matchMedia('(prefers-color-scheme: light)');

export const themeChoice = signal<ThemeChoice>(readSetting<ThemeChoice>('theme', 'dark'));
export const theme = signal<Theme>('dark');

export interface ViewOptions {
  names: boolean;
  sizes: boolean;
  measure: boolean;
}
export const viewOptions = signal<ViewOptions>({ ...{ names: false, sizes: true }, ...readSetting('view', {}), measure: false });

export function startView() {
  const apply = () => {
    theme.value = themeChoice.value === 'auto' ? (system.matches ? 'light' : 'dark') : themeChoice.value;
    document.documentElement.dataset.theme = theme.value;
    document.querySelector('meta[name=theme-color]')?.setAttribute('content', theme.value === 'light' ? '#ffffff' : '#0d1118');
  };
  system.addEventListener('change', apply);
  effect(() => {
    writeSetting('theme', themeChoice.value);
    apply();
  });
  effect(() => {
    const { names, sizes } = viewOptions.value;
    writeSetting('view', { names, sizes });
  });
}
