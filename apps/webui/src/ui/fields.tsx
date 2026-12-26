// The small pieces every panel and dialog is made of.
import type { ComponentChildren, JSX } from 'preact';
import { useEffect, useRef, useState } from 'preact/hooks';
import type { EnginePart } from '../engine/types';
import { marksPath, svgPath } from '../geometry';
import { t } from '../i18n';
import { IconClose, IconMinus, IconPlus } from './icons';

export function NumberField(props: { label: string; value: number; unit?: string; min?: number; max?: number; onChange: (v: number) => void; disabled?: boolean; autoFocus?: boolean }) {
  const [text, setText] = useState(String(props.value));
  const focused = useRef(false);
  useEffect(() => {
    if (!focused.current) setText(String(props.value));
  }, [props.value]);
  const clamp = (v: number) => Math.max(props.min ?? -Infinity, Math.min(props.max ?? Infinity, v));
  return (
    <label class="field">
      <span class="field-label" title={props.label}>
        {props.label}
      </span>
      <span class="field-box">
        <input
          inputMode="decimal"
          value={text}
          disabled={props.disabled}
          autoFocus={props.autoFocus}
          onFocus={(e) => {
            focused.current = true;
            (e.target as HTMLInputElement).select();
          }}
          onBlur={() => {
            focused.current = false;
            setText(String(props.value));
          }}
          onInput={(e) => {
            const s = (e.target as HTMLInputElement).value;
            setText(s);
            const v = Number(s.replace(',', '.'));
            if (s.trim() && Number.isFinite(v)) props.onChange(clamp(v));
          }}
          onKeyDown={(e) => {
            if (e.key === 'Enter') (e.target as HTMLInputElement).blur();
            if (e.key === 'ArrowUp' || e.key === 'ArrowDown') {
              e.preventDefault();
              const step = (e.shiftKey ? 10 : 1) * (e.key === 'ArrowUp' ? 1 : -1);
              const v = clamp(+(props.value + step).toFixed(4));
              props.onChange(v);
              setText(String(v));
            }
          }}
        />
        {props.unit && <span class="field-unit">{props.unit}</span>}
      </span>
    </label>
  );
}

export function TextField(props: { label: string; value: string; placeholder?: string; onInput: (v: string) => void; mono?: boolean; list?: string }) {
  return (
    <label class="field">
      <span class="field-label" title={props.label}>
        {props.label}
      </span>
      <span class="field-box">
        <input class={props.mono ? 'mono' : ''} value={props.value} placeholder={props.placeholder} list={props.list} spellcheck={false} onInput={(e) => props.onInput((e.target as HTMLInputElement).value)} />
      </span>
    </label>
  );
}

export function SelectField<T extends string | number>(props: { label: string; value: T; options: { value: T; label: string; group?: string }[]; onChange: (v: T) => void }) {
  const groups = [...new Set(props.options.map((o) => o.group ?? ''))];
  const option = (o: { value: T; label: string }) => (
    <option value={o.value} selected={o.value === props.value}>
      {o.label}
    </option>
  );
  return (
    <label class="field">
      <span class="field-label" title={props.label}>
        {props.label}
      </span>
      <span class="field-box">
        <select
          value={props.value}
          onChange={(e) => {
            const v = (e.target as HTMLSelectElement).value;
            props.onChange((typeof props.value === 'number' ? Number(v) : v) as T);
          }}
        >
          {groups.length > 1
            ? groups.map((g) => (g ? <optgroup label={g}>{props.options.filter((o) => (o.group ?? '') === g).map(option)}</optgroup> : props.options.filter((o) => !o.group).map(option)))
            : props.options.map(option)}
        </select>
      </span>
    </label>
  );
}

export function Check(props: { checked: boolean; onChange: (v: boolean) => void; children: ComponentChildren; small?: boolean; title?: string }) {
  return (
    <label class={'check' + (props.small ? ' small' : '')} title={props.title}>
      <input type="checkbox" checked={props.checked} onChange={(e) => props.onChange((e.target as HTMLInputElement).checked)} />
      <span>{props.children}</span>
    </label>
  );
}

export function Chips<T extends string>(props: { label: string; value: T; options: { id: T; label: ComponentChildren }[]; onChange: (v: T) => void }) {
  return (
    <div class="chips" role="radiogroup" aria-label={props.label}>
      {props.options.map((o) => (
        <button type="button" role="radio" aria-checked={props.value === o.id} class="chip" onClick={() => props.onChange(o.id)}>
          {o.label}
        </button>
      ))}
    </div>
  );
}

export function Section(props: { title: string; children: ComponentChildren; class?: string; aside?: JSX.Element | null }) {
  return (
    <section class={'card ' + (props.class ?? '')}>
      <div class="card-head">
        <h2 class="card-title">{props.title}</h2>
        {props.aside}
      </div>
      {props.children}
    </section>
  );
}

export function Stepper({ value, onChange, label, min = 0 }: { value: number; onChange: (v: number) => void; label: string; min?: number }) {
  return (
    <span class="stepper">
      <button type="button" aria-label={t('One less: %1', label)} onClick={() => onChange(value - 1)} disabled={value <= min}>
        <IconMinus size={16} />
      </button>
      <input
        aria-label={t('Copies of %1', label)}
        inputMode="numeric"
        value={value}
        onInput={(e) => {
          const v = parseInt((e.target as HTMLInputElement).value, 10);
          if (Number.isFinite(v)) onChange(v);
        }}
        onFocus={(e) => (e.target as HTMLInputElement).select()}
      />
      <button type="button" aria-label={t('One more: %1', label)} onClick={() => onChange(value + 1)}>
        <IconPlus size={16} />
      </button>
    </span>
  );
}

const paths = new WeakMap<Float64Array, ReturnType<typeof svgPath>>();
/** A small picture of a part. */
export function PartPicture({ part, size, color = 0 }: { part: Pick<EnginePart, 'outer' | 'holes' | 'marks'>; size: number; color?: number }) {
  let s = paths.get(part.outer);
  if (!s) paths.set(part.outer, (s = svgPath(part as EnginePart)));
  const pad = Math.max(s.w, s.h) * 0.06 || 1;
  return (
    <svg viewBox={`${-pad} ${-pad} ${s.w + pad * 2} ${s.h + pad * 2}`} width={size} height={size} class={'pic pic-' + (color % 3)} aria-hidden="true">
      <path d={s.d} fill-rule="evenodd" stroke-width="1.4" vector-effect="non-scaling-stroke" />
      {!!part.marks?.length && <path class="pic-marks" d={marksPath(part as EnginePart)} stroke-width="1.2" vector-effect="non-scaling-stroke" />}
    </svg>
  );
}

/** A window over the page: in the middle on a big screen, all of it on a phone. */
export function Dialog(props: { title: string; onClose: () => void; children: ComponentChildren; footer?: ComponentChildren; size?: 'small' | 'medium' | 'large' | 'full'; class?: string; head?: ComponentChildren }) {
  const box = useRef<HTMLDivElement>(null);
  const close = useRef(props.onClose);
  close.current = props.onClose;
  useEffect(() => {
    const before = document.activeElement as HTMLElement | null;
    if (!box.current?.contains(document.activeElement)) box.current?.focus();
    const key = (e: KeyboardEvent) => {
      if (e.key === 'Escape' && !e.defaultPrevented) {
        e.preventDefault();
        close.current();
      }
      if (e.key === 'Tab' && box.current) {
        // The focus stays in the window.
        const all = [...box.current.querySelectorAll<HTMLElement>('button:not(:disabled), input:not(:disabled), select, textarea, a[href], canvas[tabindex]')].filter((x) => x.offsetParent);
        if (!all.length) return;
        const at = all.indexOf(document.activeElement as HTMLElement);
        if (e.shiftKey && at <= 0) {
          e.preventDefault();
          all[all.length - 1].focus();
        } else if (!e.shiftKey && at === all.length - 1) {
          e.preventDefault();
          all[0].focus();
        }
      }
    };
    addEventListener('keydown', key);
    return () => {
      removeEventListener('keydown', key);
      before?.focus?.();
    };
  }, []);
  return (
    <div class="dialog-back" onPointerDown={(e) => e.target === e.currentTarget && props.size !== 'full' && props.onClose()}>
      <div class={`dialog dialog-${props.size ?? 'medium'} ${props.class ?? ''}`} role="dialog" aria-modal="true" aria-label={props.title} ref={box} tabIndex={-1}>
        <header class="dialog-head">
          <h2>{props.title}</h2>
          {props.head}
          <button type="button" class="icon-btn" aria-label={t('Close')} title={t('Close (Esc)')} onClick={props.onClose}>
            <IconClose size={20} />
          </button>
        </header>
        <div class="dialog-body">{props.children}</div>
        {props.footer && <footer class="dialog-foot">{props.footer}</footer>}
      </div>
    </div>
  );
}

export function pickFile(accept: string, multiple = false): Promise<File[]> {
  return new Promise((resolve) => {
    const input = document.createElement('input');
    input.type = 'file';
    input.accept = accept;
    input.multiple = multiple;
    input.onchange = () => resolve([...(input.files ?? [])]);
    input.oncancel = () => resolve([]);
    input.click();
  });
}
