// Everything the page can do, found by typing a few letters (Ctrl+K).
import { signal } from '@preact/signals';
import { useEffect, useRef, useState } from 'preact/hooks';
import { LANGS, setLang, t } from '../i18n';
import { jobs, openJob } from '../jobs';
import { saveCosts } from '../partlist';
import { printLabels, printParts, printQuote, printShopSheet } from '../print';
import { currentSheet, downloadAllDxf, downloadProgram, downloadProject, downloadSheetDxf, downloadSheetSvg, loadExample, nested, newProject, parts, selectedPart, startNesting, step } from '../state';
import { redo, undo } from '../history';
import { themeChoice, viewOptions } from '../view';
import { openWindow } from './dialogs';
import { IconSearch } from './icons';
import { openFilePicker } from './Panels';

export const palette = signal(false);

interface Command {
  name: string;
  where: string;
  run: () => void;
  off?: boolean;
}

function commands(): Command[] {
  const has = parts.value.length > 0;
  const n = nested.value;
  const P = t('Parts'),
    S = t('Sheet'),
    N = t('Nest'),
    C = t('Cutting'),
    M = t('Machine'),
    J = t('Job'),
    V = t('View');
  return [
    { name: t('Add drawings'), where: P, run: openFilePicker },
    { name: t('Library of shapes'), where: P, run: () => openWindow({ kind: 'library' }) },
    { name: t('Draw a part'), where: P, run: () => openWindow({ kind: 'editor' }) },
    { name: t('Edit the chosen part'), where: P, run: () => openWindow({ kind: 'editor', key: selectedPart.value! }), off: !selectedPart.value },
    { name: t('Text to parts'), where: P, run: () => openWindow({ kind: 'text' }) },
    { name: t('Image to part'), where: P, run: () => openWindow({ kind: 'image' }) },
    { name: t('Check the parts'), where: P, run: () => openWindow({ kind: 'check' }), off: !has },
    { name: t('Part drawings'), where: P, run: printParts, off: !has },
    { name: t('Zones to keep free'), where: S, run: () => openWindow({ kind: 'zones' }) },
    { name: t('Stock of sheets and remnants'), where: S, run: () => openWindow({ kind: 'stock' }) },
    { name: t('Which sheet suits this job?'), where: S, run: () => openWindow({ kind: 'compare' }), off: !has },
    { name: t('Nest'), where: N, run: () => startNesting(), off: !has },
    { name: t('Simulation of the cutting'), where: C, run: () => (step.value = 'cut'), off: !n },
    { name: t('Cutting tables'), where: C, run: () => openWindow({ kind: 'tables' }) },
    { name: t('Download the program'), where: M, run: downloadProgram, off: !n },
    { name: t('Postprocessors'), where: M, run: () => openWindow({ kind: 'post' }) },
    { name: t('Quote'), where: M, run: printQuote, off: !n },
    { name: t('Shop sheet'), where: M, run: printShopSheet, off: !n },
    { name: t('Labels'), where: M, run: printLabels, off: !n },
    { name: t('Costs (CSV, Excel)'), where: M, run: saveCosts, off: !n },
    { name: t('Sheet %1 as DXF', currentSheet.value + 1), where: M, run: () => downloadSheetDxf(), off: !n },
    { name: t('Sheet %1 as SVG', currentSheet.value + 1), where: M, run: () => downloadSheetSvg(), off: !n },
    { name: t('Every sheet as DXF (.zip)'), where: M, run: downloadAllDxf, off: !n },
    { name: t('My jobs'), where: J, run: () => openWindow({ kind: 'jobs' }) },
    { name: t('New job'), where: J, run: newProject },
    { name: t('Save the job as a file'), where: J, run: downloadProject, off: !has },
    { name: t('Load the example'), where: J, run: () => loadExample() },
    { name: t('Undo'), where: J, run: undo },
    { name: t('Redo'), where: J, run: redo },
    { name: t('Names on the parts'), where: V, run: () => (viewOptions.value = { ...viewOptions.value, names: !viewOptions.value.names }) },
    { name: t('Measure'), where: V, run: () => (viewOptions.value = { ...viewOptions.value, measure: !viewOptions.value.measure }) },
    { name: t('Light look'), where: V, run: () => (themeChoice.value = 'light') },
    { name: t('Dark look'), where: V, run: () => (themeChoice.value = 'dark') },
    { name: t('Keyboard'), where: V, run: () => openWindow({ kind: 'help' }) },
    ...LANGS.map((l) => ({ name: l.name, where: t('Language'), run: () => setLang(l.id) })),
    ...jobs.value.slice(0, 20).map((j) => ({ name: j.name || t('Untitled job'), where: t('My jobs'), run: () => openJob(j.id) })),
  ];
}

const plain = (s: string) => s.normalize('NFD').replace(/[\u0300-\u036f]/g, '').toLowerCase();

export function Palette() {
  const [q, setQ] = useState('');
  const [at, setAt] = useState(0);
  const list = useRef<HTMLUListElement>(null);
  const words = plain(q).split(/\s+/).filter(Boolean);
  const found = commands().filter((c) => !c.off && words.every((w) => plain(`${c.name} ${c.where}`).includes(w)));
  const pick = Math.min(at, Math.max(0, found.length - 1));
  const run = (c?: Command) => {
    palette.value = false;
    c?.run();
  };
  useEffect(() => {
    list.current?.querySelector('[aria-selected=true]')?.scrollIntoView({ block: 'nearest' });
  }, [pick]);
  return (
    <div class="dialog-back palette-back" onPointerDown={(e) => e.target === e.currentTarget && run()}>
      <div class="palette" role="dialog" aria-modal="true" aria-label={t('Find anything')}>
        <label class="palette-field">
          <IconSearch size={20} />
          <input
            autoFocus
            ref={(el) => {
              if (el && !q && document.activeElement !== el) el.focus();
            }}
            placeholder={t('What do you want to do?')}
            aria-label={t('Find anything')}
            value={q}
            onInput={(e) => {
              setQ((e.target as HTMLInputElement).value);
              setAt(0);
            }}
            onKeyDown={(e) => {
              if (e.key === 'ArrowDown' || e.key === 'ArrowUp') {
                e.preventDefault();
                setAt((pick + (e.key === 'ArrowDown' ? 1 : found.length - 1)) % Math.max(1, found.length));
              } else if (e.key === 'Enter') {
                e.preventDefault();
                run(found[pick]);
              } else if (e.key === 'Escape') {
                e.preventDefault();
                run();
              }
            }}
          />
        </label>
        <ul ref={list} role="listbox">
          {found.map((c, i) => (
            <li role="option" aria-selected={i === pick} onPointerMove={() => i !== pick && setAt(i)} onClick={() => run(c)}>
              <span>{c.name}</span>
              <span class="muted small">{c.where}</span>
            </li>
          ))}
          {!found.length && <li class="muted">{t('Nothing by that name.')}</li>}
        </ul>
      </div>
    </div>
  );
}
