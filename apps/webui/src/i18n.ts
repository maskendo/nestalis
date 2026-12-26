// The interface's words. The key is the English text; each language gives its own. %1, %2… are
// replaced by the arguments. Missing words stay in English.
import { signal } from '@preact/signals';

export type Lang = 'en' | 'es' | 'de' | 'fr' | 'zh';
export const LANGS: { id: Lang; name: string }[] = [
  { id: 'en', name: 'English' },
  { id: 'es', name: 'Español' },
  { id: 'de', name: 'Deutsch' },
  { id: 'fr', name: 'Français' },
  { id: 'zh', name: '中文' },
];

type Dict = Record<string, string>;
const DICTS: Partial<Record<Lang, Dict>> = {};

export function addWords(lang: Lang, words: Dict) {
  DICTS[lang] = { ...(DICTS[lang] ?? {}), ...words };
}

function initial(): Lang {
  try {
    const saved = localStorage.getItem('nestalis-lang') as Lang | null;
    if (saved && LANGS.some((l) => l.id === saved)) return saved;
  } catch {
    /* storage may be off */
  }
  const asked = (navigator.languages?.[0] ?? navigator.language ?? 'en').slice(0, 2).toLowerCase();
  return (LANGS.find((l) => l.id === asked)?.id ?? 'en') as Lang;
}

export const lang = signal<Lang>(initial());

export function setLang(l: Lang) {
  lang.value = l;
  document.documentElement.lang = l;
  try {
    localStorage.setItem('nestalis-lang', l);
  } catch {
    /* storage may be off */
  }
}

export function t(key: string, ...args: (string | number)[]): string {
  const text = DICTS[lang.value]?.[key] ?? key;
  return args.length ? text.replace(/%(\d)/g, (_, n) => String(args[Number(n) - 1] ?? '')) : text;
}

const formats = new Map<string, Intl.NumberFormat>();
/** A number in the interface's language, with `digits` decimals. */
export function num(value: number, digits = 0): string {
  const key = lang.value + digits;
  let f = formats.get(key);
  if (!f) {
    f = new Intl.NumberFormat(lang.value === 'zh' ? 'zh-CN' : lang.value, { minimumFractionDigits: digits, maximumFractionDigits: digits });
    formats.set(key, f);
  }
  return f.format(value);
}

/** A measure with as many decimals as it needs, `most` at most: 12, 12.5, 12.35. */
export function size(value: number, most = 2): string {
  const v = +value.toFixed(most);
  return num(v, Math.min(most, (String(v).split('.')[1] ?? '').length));
}

export function percent(value: number): string {
  return t('%1 %', num(value * 100, 1));
}

/** A duration: "45 s", "12 min", "1 h 12 min". */
export function duration(seconds: number): string {
  const s = Math.round(seconds);
  if (s < 60) return t('%1 s', s);
  const m = Math.round(s / 60);
  if (m < 60) return t('%1 min', m);
  return t('%1 h %2 min', Math.floor(m / 60), m % 60);
}

export function money(value: number): string {
  return t('%1 €', num(value, 2));
}
