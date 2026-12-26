// The panels of the five steps: parts, sheet, nesting (and its result), cutting, machine.
import { useSignal } from '@preact/signals';
import { useEffect, useState } from 'preact/hooks';
import type { ComponentChildren } from 'preact';
import { duration, money, num, percent, size, t } from '../i18n';
import {
  addFiles,
  clearParts,
  cutExtras,
  multiplyCopies,
  rotations,
  say,
  currentSheet,
  cutParams,
  cutResult,
  downloadProgram,
  downloadSheetDxf,
  downloadSheetSvg,
  engineInfo,
  loadExample,
  nestSettings,
  nested,
  parts,
  postId,
  programPreview,
  duplicatePart,
  mirrorPart,
  quoteSettings,
  removePart,
  renamePart,
  setPartOptions,
  running,
  selectedPart,
  setCopies,
  sheet,
  showCutOrder,
  stale,
  startNesting,
  step,
  stopNesting,
  totalCopies,
  type RotationMode,
  type UiPart,
} from '../state';
import { MATERIALS, quote } from '../quote';
import { stock } from '../stock';
import { printQuote, printShopSheet } from '../print';
import { describe, flagged, issues, worst } from '../check';
import { engine } from '../engine/client';
import { keepPart } from '../jobs';
import { allPosts, chooseMachine, describeMatch, forgetMachine, keepMachine, machineChanged, machineId, machines, tableId, tableMatch, tables } from '../machine';
import { saveCosts } from '../partlist';
import { printLabels, printParts } from '../print';
import { openWindow } from './dialogs';
import { Check, NumberField, PartPicture, Section, SelectField, Stepper } from './fields';
import { IconDownload, IconDraw, IconImage, IconLibrary, IconMore, IconPlay, IconPlus, IconSearch, IconStop, IconText, IconTrash, IconUpload } from './icons';
import { materialName } from './names';

export { materialName };

export function openFilePicker() {
  const input = document.createElement('input');
  input.type = 'file';
  input.multiple = true;
  input.accept = '.dxf,.svg,.json,.csv,image/svg+xml';
  input.onchange = () => input.files && addFiles([...input.files]);
  input.click();
}

// ------------------------------------------------------------------------------------- parts

function Thumb({ p }: { p: UiPart }) {
  return (
    <span class="thumb">
      <PartPicture part={p.part} size={36} color={p.color} />
    </span>
  );
}

function PartRow({ p }: { p: UiPart }) {
  const sel = selectedPart.value === p.key;
  const holes = p.part.holes.length;
  const [editing, setEditing] = useState(false);
  const bad = worst(issues.value.get(p.key));
  return (
    <li class={'part' + (sel ? ' part-selected' : '') + (p.part.copies === 0 ? ' part-off' : '')}>
      <div class="part-row" onClick={() => (selectedPart.value = sel ? null : p.key)} onDblClick={() => openWindow({ kind: 'editor', key: p.key })}>
      <Thumb p={p} />
      <div class="part-text">
        {editing ? (
          <input
            class="part-name-edit"
            value={p.part.id}
            ref={(el) => el?.focus()}
            onClick={(e) => e.stopPropagation()}
            onBlur={(e) => {
              renamePart(p.key, (e.target as HTMLInputElement).value.trim() || p.part.id);
              setEditing(false);
            }}
            onKeyDown={(e) => e.key === 'Enter' && (e.target as HTMLInputElement).blur()}
          />
        ) : (
          <div class="part-name" title={p.part.id}>
            {p.part.id}
          </div>
        )}
        <div class="muted small">
          {size(p.w, 1)} × {size(p.h, 1)}
          {holes ? ' · ' + (holes === 1 ? t('1 hole') : t('%1 holes', holes)) : ''}
          {p.part.urgent ? ' · ' + t('urgent') : p.part.filler ? ' · ' + t('filler') : ''}
        </div>
      </div>
      {bad > 0 && (
        <button
          type="button"
          class={'badge badge-' + bad}
          title={issues.value.get(p.key)!.map(describe).join('\n')}
          aria-label={t('Something to look at in %1', p.part.id)}
          onClick={(e) => {
            e.stopPropagation();
            openWindow({ kind: 'check' });
          }}
        >
          {bad > 1 ? '✕' : '!'}
        </button>
      )}
      <div class="part-actions" onClick={(e) => e.stopPropagation()}>
        <Stepper value={p.part.copies} onChange={(v) => setCopies(p.key, v)} label={p.part.id} />
      </div>
      </div>
      {sel && <PartDetails p={p} onRename={() => setEditing(true)} />}
    </li>
  );
}

const TURNS: { id: string; label: () => string; angles?: number[] }[] = [
  { id: 'auto', label: () => t('As the nesting') },
  { id: 'none', label: () => t('No'), angles: [0] },
  { id: '180', label: () => '180°', angles: [0, 180] },
  { id: '90', label: () => '90°', angles: [0, 90, 180, 270] },
];

function turnOf(r?: number[]) {
  if (!r) return 'auto';
  const key = [...r].sort((a, b) => a - b).join(',');
  return TURNS.find((x) => x.angles && x.angles.join(',') === key)?.id ?? 'auto';
}

function perimeter(r: Float64Array) {
  let s = 0;
  for (let i = 0; i + 1 < r.length; i += 2) {
    const j = (i + 2) % r.length;
    s += Math.hypot(r[j] - r[i], r[j + 1] - r[i + 1]);
  }
  return s;
}

/** The chosen part's details and options, under its row. */
function PartDetails({ p, onRename }: { p: UiPart; onRename: () => void }) {
  const kg = p.area * sheet.value.thickness * quoteSettings.value.density * 1e-6;
  const cut = perimeter(p.part.outer) + p.part.holes.reduce((s, h) => s + perimeter(h), 0);
  const turn = turnOf(p.part.rotations);
  return (
    <div class="part-details" onClick={(e) => e.stopPropagation()}>
      <div class="part-facts small">
        <span>
          <b>{t('Area')}</b> {t('%1 cm²', num(p.area / 100, 1))}
        </span>
        <span>
          <b>{t('Weight')}</b> {t('%1 kg', num(kg, kg < 1 ? 3 : 2))}
        </span>
        <span>
          <b>{t('Cut')}</b> {t('%1 mm', num(cut))}
        </span>
      </div>
      <div class="group">
        <span class="field-label">{t('Turn this part')}</span>
        <div class="chips" role="radiogroup" aria-label={t('Turn this part')}>
          {TURNS.map((x) => (
            <button role="radio" aria-checked={turn === x.id} class="chip" onClick={() => setPartOptions(p.key, { rotations: x.angles })}>
              {x.label()}
            </button>
          ))}
        </div>
      </div>
      <label class="check small">
        <input type="checkbox" checked={!!p.part.urgent} onChange={(e) => setPartOptions(p.key, { urgent: (e.target as HTMLInputElement).checked })} />
        {t('Urgent: on the first sheets')}
      </label>
      <label class="check small">
        <input type="checkbox" checked={!!p.part.filler} onChange={(e) => setPartOptions(p.key, { filler: (e.target as HTMLInputElement).checked })} />
        {t('Filler: only in the room left over')}
      </label>
      <HowMany p={p} />
      <div class="row wrap">
        <button class="btn small-btn primary" onClick={() => openWindow({ kind: 'editor', key: p.key })}>
          <IconDraw size={16} /> {t('Edit')}
        </button>
        <button class="btn small-btn" onClick={() => keepPart(p.part)}>
          <IconLibrary size={16} /> {t('Keep in my library')}
        </button>
        <button class="btn small-btn" onClick={onRename}>
          {t('Rename')}
        </button>
        <button class="btn small-btn" onClick={() => mirrorPart(p.key)}>
          {t('Mirror')}
        </button>
        <button class="btn small-btn" onClick={() => duplicatePart(p.key)}>
          {t('Duplicate')}
        </button>
        <button class="btn small-btn danger-btn" onClick={() => removePart(p.key)}>
          <IconTrash size={16} /> {t('Remove')}
        </button>
      </div>
    </div>
  );
}

/** How many copies fill one sheet of the job: worked out on asking. */
function HowMany({ p }: { p: UiPart }) {
  const [state, setState] = useState<number | 'busy' | null>(null);
  useEffect(() => setState(null), [p.part.outer, sheet.value, nestSettings.value.rotation]);
  const count = async () => {
    if (running.value) return;
    setState('busy');
    const s = sheet.value;
    const most = Math.min(3000, Math.ceil((s.width * s.height) / Math.max(1, p.area)));
    try {
      const r = await engine.nest(
        {
          parts: [{ ...p.part, copies: most, filler: false, urgent: false }],
          sheet: { width: s.width, height: s.height, zones: s.zones },
          spacing: s.spacing,
          margin: s.margin,
          rotations: rotations(nestSettings.value.rotation),
          seconds: 0,
          maxSheets: 1,
        },
        () => {},
      );
      setState(r ? r.items.filter((i) => i.sheet === 0).length : null);
    } catch {
      setState(null);
    }
  };
  if (typeof state === 'number')
    return (
      <div class="note small between">
        <span>{state ? t('%1 fit on a sheet of %2 × %3.', num(state), num(sheet.value.width), num(sheet.value.height)) : t('It does not fit on the sheet.')}</span>
        {state > 0 && state !== p.part.copies && (
          <button class="btn small-btn" onClick={() => setCopies(p.key, state)}>
            {t('Set %1', num(state))}
          </button>
        )}
      </div>
    );
  return (
    <button class="btn small-btn" onClick={count} disabled={state === 'busy' || !!running.value}>
      {state === 'busy' ? t('Counting…') : t('How many fit on a sheet?')}
    </button>
  );
}

/** A small menu under a button. */
export function DropMenu({ button, label, children, class: cls = '' }: { button: ComponentChildren; label: string; children: ComponentChildren; class?: string }) {
  const open = useSignal(false);
  useEffect(() => {
    if (!open.value) return;
    const close = (e: Event) => {
      if (e instanceof KeyboardEvent && e.key !== 'Escape') return;
      open.value = false;
    };
    addEventListener('click', close);
    addEventListener('keydown', close);
    return () => {
      removeEventListener('click', close);
      removeEventListener('keydown', close);
    };
  }, [open.value]);
  return (
    <span class="drop-menu">
      <button
        type="button"
        class={cls}
        aria-haspopup="menu"
        aria-expanded={open.value}
        aria-label={label}
        title={label}
        onClick={(e) => {
          e.stopPropagation();
          open.value = !open.value;
        }}
      >
        {button}
      </button>
      {open.value && (
        <div class="menu menu-drop" role="menu">
          {children}
        </div>
      )}
    </span>
  );
}

const WAYS = [
  { icon: IconUpload, name: () => t('Drawings from my device'), about: () => t('DXF, SVG or a parts list (CSV)'), run: openFilePicker },
  { icon: IconLibrary, name: () => t('Library of shapes'), about: () => t('Forty shapes to measure, and yours'), run: () => openWindow({ kind: 'library' }) },
  { icon: IconDraw, name: () => t('Draw a part'), about: () => t('With exact measures'), run: () => openWindow({ kind: 'editor' }) },
  { icon: IconText, name: () => t('A text'), about: () => t('Loose letters or a sign'), run: () => openWindow({ kind: 'text' }) },
  { icon: IconImage, name: () => t('A picture'), about: () => t('A logo or a silhouette'), run: () => openWindow({ kind: 'image' }) },
];
export function AddMenu({ small = true }: { small?: boolean }) {
  return (
    <DropMenu
      class={'btn primary' + (small ? ' small-btn' : '')}
      label={t('Add parts')}
      button={
        <>
          <IconPlus size={16} /> {t('Add')}
        </>
      }
    >
      {WAYS.map((w) => (
        <button type="button" role="menuitem" onClick={w.run}>
          <w.icon size={20} />
          <span class="menu-two">
            {w.name()}
            <span class="muted small">{w.about()}</span>
          </span>
        </button>
      ))}
    </DropMenu>
  );
}

export function PartsPanel() {
  const query = useSignal('');
  const times = useSignal(0);
  const list = parts.value;
  const q = query.value.trim().toLowerCase();
  const shown = q ? list.filter((p) => p.part.id.toLowerCase().includes(q)) : list;
  return (
    <div class="parts-panel">
      <div class="panel-head">
        <div>
          <h2 class="panel-title">{t('Parts')}</h2>
          <div class="muted small">
            {list.length === 1 ? t('1 kind') : t('%1 kinds', list.length)} · {totalCopies.value === 1 ? t('1 part') : t('%1 parts', num(totalCopies.value))}
          </div>
        </div>
        <span class="row">
          {list.length > 0 && (
            <DropMenu class="icon-btn" label={t('More about the list')} button={<IconMore size={18} />}>
              <button type="button" role="menuitem" onClick={() => (times.value = 2)}>
                {t('Multiply the quantities…')}
              </button>
              <button type="button" role="menuitem" onClick={() => openWindow({ kind: 'check' })}>
                {t('Check the parts')}
              </button>
              <button type="button" role="menuitem" onClick={printParts}>
                {t('Drawings of the parts (PDF)')}
              </button>
              <div class="menu-sep" />
              <button
                type="button"
                role="menuitem"
                class="bad"
                onClick={() => {
                  clearParts();
                  say(t('List emptied. Undo brings it back.'));
                }}
              >
                {t('Empty the list')}
              </button>
            </DropMenu>
          )}
          <AddMenu />
        </span>
      </div>
      {times.value > 0 && (
        <div class="inline-form">
          <NumberField label={t('Multiply every quantity by')} value={times.value} min={1} max={1000} autoFocus onChange={(v) => (times.value = Math.round(v))} />
          <button class="btn" onClick={() => (times.value = 0)}>
            {t('Cancel')}
          </button>
          <button
            class="btn primary"
            onClick={() => {
              multiplyCopies(times.value);
              times.value = 0;
            }}
          >
            {t('Apply')}
          </button>
        </div>
      )}
      {flagged.value.length > 0 && (
        <button class="flagged small" onClick={() => openWindow({ kind: 'check' })}>
          <span class={'badge badge-' + Math.max(...flagged.value.map((p) => worst(issues.value.get(p.key))))}>!</span>
          {flagged.value.length === 1 ? t('One part has something to look at.') : t('%1 parts have something to look at.', flagged.value.length)}
        </button>
      )}
      {list.length > 6 && (
        <label class="search">
          <IconSearch size={16} />
          <input placeholder={t('Find a part')} aria-label={t('Find a part')} value={query.value} onInput={(e) => (query.value = (e.target as HTMLInputElement).value)} />
        </label>
      )}
      {list.length ? (
        <ul class="part-list">{shown.map((p) => <PartRow key={p.key} p={p} />)}</ul>
      ) : (
        <div class="empty-parts">
          <p>{t('Drop DXF or SVG drawings here, or add them from your device.')}</p>
          <button class="btn primary" onClick={openFilePicker}>
            <IconUpload size={18} /> {t('Add drawings')}
          </button>
          <div class="ways">
            {WAYS.slice(1).map((w) => (
              <button type="button" onClick={w.run}>
                <w.icon size={22} />
                {w.name()}
              </button>
            ))}
          </div>
          <button class="btn ghost" onClick={() => loadExample()}>
            {t('Try the example')}
          </button>
        </div>
      )}
    </div>
  );
}

// ------------------------------------------------------------------------------------- sheet

const SIZES: [number, number][] = [
  [3000, 1500],
  [2500, 1250],
  [2000, 1000],
  [4000, 2000],
  [6000, 2000],
  [1500, 1000],
  [1220, 2440],
];

export function SheetPanel() {
  const s = sheet.value;
  const set = (patch: Partial<typeof s>) => (sheet.value = { ...s, ...patch });
  const preset = SIZES.findIndex(([w, h]) => w === s.width && h === s.height);
  return (
    <Section title={t('Sheet')}>
      <div class="big">
        {materialName(s.material)} · {num(s.thickness, s.thickness % 1 ? 1 : 0)} mm
      </div>
      <div class="row">
        <label class="field grow">
          <span class="field-label">{t('Material')}</span>
          <span class="field-box">
            <input
              list="materials"
              value={s.material}
              onInput={(e) => {
                const material = (e.target as HTMLInputElement).value;
                set({ material });
                // A known material brings its density and a usual price for the quote.
                const known = MATERIALS.find((m) => m.id === material);
                if (known) quoteSettings.value = { ...quoteSettings.value, density: known.density, pricePerKg: known.price };
              }}
            />
          </span>
          <datalist id="materials">
            {MATERIALS.map((m) => (
              <option value={m.id}>{materialName(m.id)}</option>
            ))}
          </datalist>
        </label>
        <NumberField label={t('Thickness')} unit="mm" value={s.thickness} min={0} onChange={(v) => set({ thickness: v })} />
      </div>
      <label class="field">
        <span class="field-label">{t('Size')}</span>
        <span class="field-box">
          <select
            value={preset}
            onChange={(e) => {
              const i = Number((e.target as HTMLSelectElement).value);
              if (i >= 0) set({ width: SIZES[i][0], height: SIZES[i][1] });
            }}
          >
            {SIZES.map(([w, h], i) => (
              <option value={i}>
                {num(w)} × {num(h)} mm
              </option>
            ))}
            <option value={-1}>{t('Custom')}</option>
          </select>
        </span>
      </label>
      <div class="row">
        <NumberField label={t('Width')} unit="mm" value={s.width} min={10} onChange={(v) => set({ width: v })} />
        <NumberField label={t('Height')} unit="mm" value={s.height} min={10} onChange={(v) => set({ height: v })} />
      </div>
      <div class="row">
        <NumberField label={t('Gap between parts')} unit="mm" value={s.spacing} min={0} onChange={(v) => set({ spacing: v })} />
        <NumberField label={t('Edge margin')} unit="mm" value={s.margin} min={0} onChange={(v) => set({ margin: v })} />
      </div>
      <div class="trio">
        <button class="btn small-btn" onClick={() => openWindow({ kind: 'zones' })} title={t('Zones to keep free')}>
          {t('Zones')}
          {!!s.zones?.length && <span class="count">{s.zones.length}</span>}
        </button>
        <button class="btn small-btn" onClick={() => openWindow({ kind: 'stock' })} title={t('Stock of sheets and remnants')}>
          {t('Stock')}
          {stock.value.length > 0 && <span class="count">{stock.value.length}</span>}
        </button>
        <button class="btn small-btn" onClick={() => openWindow({ kind: 'compare' })} disabled={!parts.value.length || !!running.value} title={t('Which sheet suits this job?')}>
          {t('Compare')}
        </button>
      </div>
    </Section>
  );
}

// ------------------------------------------------------------------------------------- nesting

const ROT: { id: RotationMode; label: () => string }[] = [
  { id: 'none', label: () => t('No') },
  { id: '180', label: () => '180°' },
  { id: '90', label: () => '90°' },
  { id: '45', label: () => '45°' },
  { id: '15', label: () => '15°' },
];

export function NestButton({ big = false, label }: { big?: boolean; label?: string }) {
  const r = running.value;
  if (r)
    return (
      <button class={'btn stop' + (big ? ' big' : '')} onClick={stopNesting}>
        <IconStop /> {t('Stop')}
      </button>
    );
  return (
    <button class={'btn primary' + (big ? ' big' : '')} onClick={() => startNesting()} disabled={!parts.value.length}>
      <IconPlay /> {label ?? (nested.value ? t('Nest again') : t('Nest'))}
    </button>
  );
}

export function NestProgress() {
  const r = running.value;
  const [, tick] = useState(0);
  useEffect(() => {
    if (!r) return;
    const id = setInterval(() => tick((n) => n + 1), 250);
    return () => clearInterval(id);
  }, [!!r]);
  if (!r) return null;
  const elapsed = (performance.now() - r.started) / 1000;
  const limit = nestSettings.value.seconds;
  const first = r.total ? r.done / r.total : 0;
  const share = r.best ? (limit > 0 ? Math.min(1, elapsed / limit) : 1) : first;
  return (
    <div class="progress" role="status" aria-live="polite">
      <div class="bar">
        <div style={{ width: Math.round(share * 100) + '%' }} />
      </div>
      <div class="muted small">
        {r.best
          ? t('Looking for a better one · %1 · %2', percent(r.best.density), duration(Math.max(0, limit - elapsed)))
          : t('Placing the parts · %1 of %2', num(r.done), num(r.total))}
      </div>
    </div>
  );
}

export function NestPanel() {
  const n = nestSettings.value;
  const threads = engineInfo.value?.threads ?? 1;
  return (
    <Section title={t('Nesting')}>
      <div class="group">
        <span class="field-label">{t('Turn the parts')}</span>
        <div class="chips" role="radiogroup" aria-label={t('Turn the parts')}>
          {ROT.map((r) => (
            <button role="radio" aria-checked={n.rotation === r.id} class="chip" onClick={() => (nestSettings.value = { ...n, rotation: r.id })}>
              {r.label()}
            </button>
          ))}
        </div>
      </div>
      <div class="group">
        <div class="between">
          <span class="field-label">{t('Look for a better one')}</span>
          <b>{n.seconds ? duration(n.seconds) : t('No')}</b>
        </div>
        <input
          type="range"
          min={0}
          max={120}
          step={5}
          value={n.seconds}
          aria-label={t('Look for a better one')}
          onInput={(e) => (nestSettings.value = { ...n, seconds: Number((e.target as HTMLInputElement).value) })}
        />
      </div>
      <NestButton big />
      <NestProgress />
      <div class="muted small tcenter">{threads > 1 ? t('Uses the %1 cores of this device', threads) : t('Uses one core of this device')}</div>
    </Section>
  );
}

export function useMetrics() {
  const n = nested.value;
  const c = cutResult.value;
  return {
    usage: n ? percent(n.solution.density) : '—',
    sheets: n ? num(n.solution.sheets) : '—',
    time: c ? duration(c.seconds) : '—',
    cost: c ? money(c.cost) : '—',
  };
}

export function ResultPanel() {
  const m = useMetrics();
  const n = nested.value;
  return (
    <Section title={t('Result')}>
      <div class="metrics">
        <Metric label={t('Material used')} value={m.usage} />
        <Metric label={t('Sheets')} value={m.sheets} />
        <Metric label={t('Cutting time')} value={m.time} />
        <Metric label={t('Cost')} value={m.cost} />
      </div>
      {n && n.solution.unplaced.length > 0 && <div class="warn small">{t('%1 parts do not fit on the sheet.', n.solution.unplaced.length)}</div>}
      {stale.value && <div class="muted small">{t('The parts or the sheet changed: nest again to update.')}</div>}
    </Section>
  );
}

export function Metric({ label, value }: { label: string; value: string }) {
  return (
    <div class="metric">
      <div class="muted small">{label}</div>
      <div class="metric-value">{value}</div>
    </div>
  );
}

// ------------------------------------------------------------------------------------- cutting

export function CutPanel() {
  const p = cutParams.value;
  const set = (patch: Partial<typeof p>) => (cutParams.value = { ...p, ...patch });
  const c = cutResult.value;
  const s = c?.sheets[currentSheet.value];
  const x = cutExtras.value;
  const setX = (patch: Partial<typeof x>) => (cutExtras.value = { ...x, ...patch });
  return (
    <>
      <Section title={t('Cutting')}>
        <SelectField
          label={t('Cutting table')}
          value={tableId.value}
          onChange={(v) => (v === 'see' ? openWindow({ kind: 'tables' }) : (tableId.value = v))}
          options={[
            { value: '', label: t('None: the speeds I write') },
            ...tables.value.map((x) => ({ value: x.id, label: t(x.name) })),
            { value: 'see', label: t('See and change the tables…') },
          ]}
        />
        {tableMatch.value && <div class={'note small' + (tableMatch.value.kind === 'none' ? ' note-warn' : '')}>{describeMatch(tableMatch.value)}</div>}
        <div class="row">
          <NumberField label={t('Cutting speed')} unit="mm/min" value={p.feed} min={1} onChange={(v) => set({ feed: v })} />
          <NumberField label={t('Travel speed')} unit="mm/min" value={p.rapid} min={1} onChange={(v) => set({ rapid: v })} />
        </div>
        <div class="row">
          <NumberField label={t('Pierce time')} unit="s" value={p.pierceSeconds} min={0} onChange={(v) => set({ pierceSeconds: v })} />
          <NumberField label={t('Lead-in')} unit="mm" value={p.leadIn} min={0} onChange={(v) => set({ leadIn: v })} />
        </div>
        <div class="row">
          <NumberField label={t('Kerf')} unit="mm" value={p.kerf} min={0} onChange={(v) => set({ kerf: v })} />
          <NumberField label={t('Machine cost')} unit="€/h" value={p.costPerHour} min={0} onChange={(v) => set({ costPerHour: v })} />
        </div>
        <label class="check">
          <input type="checkbox" checked={showCutOrder.value} onChange={(e) => (showCutOrder.value = (e.target as HTMLInputElement).checked)} />
          {t('Show the cutting order on the sheet')}
        </label>
        <details class="more">
          <summary>{t('Also cut and engrave')}</summary>
          <Check checked={x.remnant} onChange={(v) => setX({ remnant: v })}>
            {t('Cut the remnant free')}
          </Check>
          <Check checked={x.skeleton > 0} onChange={(v) => setX({ skeleton: v ? 500 : 0 })}>
            {t('Cut up the skeleton')}
          </Check>
          {x.skeleton > 0 && <NumberField label={t('Pieces of')} unit="mm" value={x.skeleton} min={50} max={3000} onChange={(v) => setX({ skeleton: v })} />}
          <Check checked={x.numbers} onChange={(v) => setX({ numbers: v })}>
            {t('Engrave each part’s number')}
          </Check>
          <Check checked={x.bends} onChange={(v) => setX({ bends: v })}>
            {t('Engrave the bend lines')}
          </Check>
          {(x.numbers || x.bends) && (
            <div class="row">
              <NumberField label={t('Engraving speed')} unit="mm/min" value={p.markFeed} min={1} onChange={(v) => set({ markFeed: v })} />
              <NumberField label={t('Power')} unit="%" value={p.markPower} min={1} max={100} onChange={(v) => set({ markPower: Math.round(v) })} />
            </div>
          )}
        </details>
        <details class="more">
          <summary>{t('Head protection')}</summary>
          <Check checked={p.headShield} onChange={(v) => set({ headShield: v })}>
            {t('Keep the head away from pieces that may tip')}
          </Check>
          {p.headShield && (
            <>
              <NumberField label={t('Distance between slats')} unit="mm" value={p.slatPitch} min={5} max={500} onChange={(v) => set({ slatPitch: v })} />
              <Check checked={p.slatsAlongX} onChange={(v) => set({ slatsAlongX: v })}>
                {t('The slats run along the sheet')}
              </Check>
            </>
          )}
        </details>
        <details class="more">
          <summary>{t('More cutting settings')}</summary>
          <label class="field">
            <span class="field-label">{t('Cutting order')}</span>
            <span class="field-box">
              <select value={p.order} onChange={(e) => set({ order: Number((e.target as HTMLSelectElement).value) })}>
                <option value={0}>{t('Nearest next (least travel)')}</option>
                <option value={1}>{t('In columns, left to right')}</option>
                <option value={2}>{t('Spread the heat')}</option>
              </select>
            </span>
          </label>
          <div class="row">
            <NumberField label={t('Micro-joints per part')} value={p.tabs} min={0} max={12} onChange={(v) => set({ tabs: Math.round(v) })} />
            <NumberField label={t('Micro-joint length')} unit="mm" value={p.tabWidth} min={0} onChange={(v) => set({ tabWidth: v })} />
          </div>
          <div class="row">
            <NumberField label={t('Lead-out')} unit="mm" value={p.leadOut} min={0} onChange={(v) => set({ leadOut: v })} />
            <NumberField label={t('Overcut')} unit="mm" value={p.overcut} min={0} onChange={(v) => set({ overcut: v })} />
          </div>
          <div class="row">
            <NumberField label={t('Mark holes under')} unit="mm" value={p.markHolesBelow} min={0} onChange={(v) => set({ markHolesBelow: v })} />
            <NumberField label={t('Sheet change')} unit="s" value={p.sheetChange} min={0} onChange={(v) => set({ sheetChange: v })} />
          </div>
          <div class="row">
            <NumberField label={t('Loops on corners')} unit="mm" value={p.cornerLoop} min={0} onChange={(v) => set({ cornerLoop: v })} />
            <NumberField label={t('Power')} unit="%" value={p.power} min={1} max={100} onChange={(v) => set({ power: Math.round(v) })} />
          </div>
          <label class="check">
            <input type="checkbox" checked={p.leadArc} onChange={(e) => set({ leadArc: (e.target as HTMLInputElement).checked })} />
            {t('Lead-in as an arc')}
          </label>
          <label class="check">
            <input type="checkbox" checked={p.entryOnEdges} onChange={(e) => set({ entryOnEdges: (e.target as HTMLInputElement).checked })} />
            {t('Enter on straight edges, never on corners')}
          </label>
          <label class="check">
            <input type="checkbox" checked={p.commonLine} onChange={(e) => set({ commonLine: (e.target as HTMLInputElement).checked })} />
            {t('Common-line cutting (parts one kerf apart)')}
          </label>
        </details>
      </Section>
      {s && (
        <Section title={t('Sheet %1', currentSheet.value + 1)}>
          <div class="metrics">
            <Metric label={t('Cutting time')} value={duration(s.seconds)} />
            <Metric label={t('Pierces')} value={num(s.pierces)} />
            <Metric label={t('Cut length')} value={t('%1 m', num(s.cutLength / 1000, 1))} />
            <Metric label={t('Travel')} value={t('%1 m', num(s.rapidLength / 1000, 1))} />
          </div>
        </Section>
      )}
    </>
  );
}

// ------------------------------------------------------------------------------------- machine

export function MachinePanel() {
  const list = allPosts.value;
  const preview = useSignal('');
  const checked = useSignal<{ ok: boolean; problems: string[]; contours: number } | null>(null);
  const naming = useSignal<string | null>(null);
  const n = nested.value;
  useEffect(() => {
    let live = true;
    if (!n || running.value) {
      preview.value = '';
      checked.value = null;
      return;
    }
    programPreview()
      .then((r) => {
        if (!live || !r) return;
        preview.value = (r.program ?? '').split('\n').slice(0, 60).join('\n');
        checked.value = r.check ?? null;
      })
      .catch(() => {});
    return () => {
      live = false;
    };
  }, [n, postId.value, cutParams.value, cutExtras.value, running.value, allPosts.value]);
  const current = list.find((p) => p.id === postId.value);
  const mine = machines.value.find((m) => m.id === machineId.value);
  return (
    <>
      <Section title={t('Machine')}>
        {machines.value.length > 0 && (
          <SelectField
            label={t('My machine')}
            value={mine?.id ?? ''}
            onChange={chooseMachine}
            options={[{ value: '', label: t('None of mine') }, ...machines.value.map((m) => ({ value: m.id, label: m.name }))]}
          />
        )}
        <SelectField
          label={t('Control (postprocessor)')}
          value={postId.value}
          onChange={(v) => (postId.value = v)}
          options={list.map((p) => ({ value: p.id, label: p.own ? p.name : t(p.name), group: p.own ? t('Mine') : t('Built in') }))}
        />
        {current?.description && <div class="muted small">{current.own ? current.description : t(current.description)}</div>}
        {naming.value !== null ? (
          <form
            class="inline-form"
            onSubmit={(e) => {
              e.preventDefault();
              if (naming.value!.trim()) keepMachine(naming.value!.trim());
              naming.value = null;
            }}
          >
            <label class="field">
              <span class="field-label">{t('Name of the machine')}</span>
              <span class="field-box">
                <input value={naming.value} placeholder={t('Laser 3 kW')} autoFocus onInput={(e) => (naming.value = (e.target as HTMLInputElement).value)} />
              </span>
            </label>
            <button class="btn primary">{t('Save')}</button>
          </form>
        ) : (
          <div class="row wrap">
            {mine && machineChanged.value && (
              <button class="btn small-btn" onClick={() => keepMachine(mine.name, mine.id)}>
                {t('Save the changes')}
              </button>
            )}
            <button class="btn small-btn" onClick={() => (naming.value = '')}>
              {t('Save as my machine…')}
            </button>
            <button class="btn small-btn" onClick={() => openWindow({ kind: 'post' })}>
              {t('Adapt the program…')}
            </button>
            {mine && (
              <button class="icon-btn danger" aria-label={t('Forget %1', mine.name)} title={t('Forget %1', mine.name)} onClick={() => forgetMachine(mine.id)}>
                <IconTrash size={16} />
              </button>
            )}
          </div>
        )}
        <button class="btn primary big" onClick={downloadProgram} disabled={!n || !!running.value}>
          <IconDownload /> {t('Download the program')} {current ? `(.${current.extension})` : ''}
        </button>
        {checked.value &&
          (checked.value.ok ? (
            <div class="note note-ok small">{t('Checked: the program cuts the %1 contours of the job, where they are.', num(checked.value.contours))}</div>
          ) : (
            <div class="note note-warn small">
              {t('Look at the program before using it.')} {checked.value.problems.join(' ')}
            </div>
          ))}
        {!n && <div class="muted small tcenter">{t('Nest the parts first.')}</div>}
      </Section>
      {n && (
        <Section title={t('Drawings')}>
          <div class="row">
            <button class="btn grow" onClick={() => downloadSheetDxf()}>
              <IconDownload size={16} /> {t('Sheet %1 · DXF', currentSheet.value + 1)}
            </button>
            <button class="btn grow" onClick={() => downloadSheetSvg()}>
              <IconDownload size={16} /> SVG
            </button>
          </div>
        </Section>
      )}
      {n && <QuotePanel />}
      {n && (
        <Section title={t('Documents')}>
          <div class="row wrap">
            <button class="btn grow" onClick={printShopSheet}>
              {t('Shop sheet')}
            </button>
            <button class="btn grow" onClick={printQuote}>
              {t('Quote')}
            </button>
            <button class="btn grow" onClick={printLabels}>
              {t('Labels')}
            </button>
            <button class="btn grow" onClick={printParts}>
              {t('Part drawings')}
            </button>
            <button class="btn grow" onClick={saveCosts}>
              {t('Costs (CSV, Excel)')}
            </button>
          </div>
          <div class="muted small">{t('They open in the print window: print them or save them as PDF.')}</div>
        </Section>
      )}
      {preview.value && (
        <Section title={t('Program')}>
          <pre class="code" aria-label={t('The first lines of the program')}>
            {preview.value}
          </pre>
        </Section>
      )}
    </>
  );
}

/** What the right-hand panel (or the phone's sheet) shows for each step. */
export function StepPanels({ phone = false }: { phone?: boolean }) {
  switch (step.value) {
    case 'parts':
      return phone ? <PartsPanel /> : <><SheetPanel /><NestPanel /><ResultPanel /></>;
    case 'sheet':
      return phone ? <SheetPanel /> : <><SheetPanel /><NestPanel /><ResultPanel /></>;
    case 'nest':
      return phone ? <><NestPanel /><ResultPanel /></> : <><SheetPanel /><NestPanel /><ResultPanel /></>;
    case 'cut':
      return phone ? <CutPanel /> : <><CutPanel /><ResultPanel /></>;
    case 'machine':
      return phone ? <MachinePanel /> : <><MachinePanel /><ResultPanel /></>;
  }
}

// ------------------------------------------------------------------------------------- quote

export function QuotePanel() {
  const q = quote.value;
  const qs = quoteSettings.value;
  const set = (patch: Partial<typeof qs>) => (quoteSettings.value = { ...qs, ...patch });
  if (!q) return null;
  return (
    <Section title={t('Quote')} aside={<b class="quote-total">{money(q.total)}</b>}>
      <div class="row">
        <NumberField label={t('Material price')} unit="€/kg" value={qs.pricePerKg} min={0} onChange={(v) => set({ pricePerKg: v })} />
        <NumberField label={t('Density')} unit="g/cm³" value={qs.density} min={0.1} onChange={(v) => set({ density: v })} />
      </div>
      <div class="row">
        <NumberField label={t('Margin')} unit="%" value={qs.marginPct} min={0} onChange={(v) => set({ marginPct: v })} />
        <label class="field grow">
          <span class="field-label">{t('Customer')}</span>
          <span class="field-box">
            <input value={qs.customer} onInput={(e) => set({ customer: (e.target as HTMLInputElement).value })} />
          </span>
        </label>
      </div>
      <label class="check small">
        <input type="checkbox" checked={!qs.wholeSheets} onChange={(e) => set({ wholeSheets: !(e.target as HTMLInputElement).checked })} />
        {t('Charge only the length used of the last sheet')}
      </label>
      <table class="qtable">
        <thead>
          <tr>
            <th>{t('Part')}</th>
            <th>{t('Copies')}</th>
            <th>{t('Price each')}</th>
          </tr>
        </thead>
        <tbody>
          {q.lines.map((l) => (
            <tr>
              <td title={l.name}>{l.name}</td>
              <td class="n">{num(l.quantity)}</td>
              <td class="n">{money(l.unitPrice)}</td>
            </tr>
          ))}
        </tbody>
      </table>
      <div class="qsum small">
        <div class="between">
          <span>{t('Material: %1 kg', num(q.materialKg, 1))}</span>
          <span>{money(q.materialCost)}</span>
        </div>
        <div class="between">
          <span>{t('Machine: %1', duration(q.machineSeconds))}</span>
          <span>{money(q.machineCost)}</span>
        </div>
        <div class="between">
          <span>{t('Margin')}</span>
          <span>{money(q.margin)}</span>
        </div>
      </div>
    </Section>
  );
}
