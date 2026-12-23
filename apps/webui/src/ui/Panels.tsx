// The panels of the five steps: parts, sheet, nesting (and its result), cutting, machine.
import { useSignal } from '@preact/signals';
import { useEffect, useRef, useState } from 'preact/hooks';
import type { JSX } from 'preact';
import { svgPath } from '../geometry';
import { duration, money, num, percent, t } from '../i18n';
import {
  addDisc,
  addFiles,
  addRectangle,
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
  posts,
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
import { printQuote, printShopSheet } from '../print';
import { IconCircle, IconDownload, IconMinus, IconPlay, IconPlus, IconRect, IconSearch, IconStop, IconTrash, IconUpload } from './icons';

const FILL = ['#3a57c8', '#6a4cc6', '#26798d'];
const EDGE = ['#8aa2ff', '#ad94ff', '#67cbe0'];

export function openFilePicker() {
  const input = document.createElement('input');
  input.type = 'file';
  input.multiple = true;
  input.accept = '.dxf,.svg,.json,image/svg+xml';
  input.onchange = () => input.files && addFiles([...input.files]);
  input.click();
}

// ------------------------------------------------------------------------------------- fields

function NumberField(props: { label: string; value: number; unit?: string; min?: number; max?: number; step?: number; onChange: (v: number) => void }) {
  const [text, setText] = useState(String(props.value));
  const focused = useRef(false);
  useEffect(() => {
    if (!focused.current) setText(String(props.value));
  }, [props.value]);
  const commit = (s: string) => {
    const v = Number(s.replace(',', '.'));
    if (Number.isFinite(v)) {
      const c = Math.max(props.min ?? -Infinity, Math.min(props.max ?? Infinity, v));
      props.onChange(c);
    }
  };
  return (
    <label class="field">
      <span class="field-label">{props.label}</span>
      <span class="field-box">
        <input
          inputMode="decimal"
          value={text}
          onFocus={() => (focused.current = true)}
          onBlur={() => {
            focused.current = false;
            setText(String(props.value));
          }}
          onInput={(e) => {
            const s = (e.target as HTMLInputElement).value;
            setText(s);
            commit(s);
          }}
          onKeyDown={(e) => e.key === 'Enter' && (e.target as HTMLInputElement).blur()}
        />
        {props.unit && <span class="field-unit">{props.unit}</span>}
      </span>
    </label>
  );
}

function Section(props: { title: string; children: any; class?: string; aside?: JSX.Element }) {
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

// ------------------------------------------------------------------------------------- parts

function Thumb({ p, size = 44 }: { p: UiPart; size?: number }) {
  const { d, w, h } = svgPath(p.part);
  const pad = Math.max(w, h) * 0.08 || 1;
  return (
    <span class="thumb" style={{ width: size + 'px', height: size + 'px' }}>
      <svg viewBox={`${-pad} ${-pad} ${w + pad * 2} ${h + pad * 2}`} width={size - 10} height={size - 10} aria-hidden="true">
        <path d={d} fill={FILL[p.color]} fill-rule="evenodd" stroke={EDGE[p.color]} stroke-width={Math.max(w, h) / 40} vector-effect="non-scaling-stroke" />
      </svg>
    </span>
  );
}

function Stepper({ value, onChange, label }: { value: number; onChange: (v: number) => void; label: string }) {
  return (
    <span class="stepper">
      <button aria-label={t('One less: %1', label)} onClick={() => onChange(value - 1)} disabled={value <= 0}>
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
      <button aria-label={t('One more: %1', label)} onClick={() => onChange(value + 1)}>
        <IconPlus size={16} />
      </button>
    </span>
  );
}

function PartRow({ p }: { p: UiPart }) {
  const sel = selectedPart.value === p.key;
  const holes = p.part.holes.length;
  const [editing, setEditing] = useState(false);
  return (
    <li class={'part' + (sel ? ' part-selected' : '') + (p.part.copies === 0 ? ' part-off' : '')}>
      <div class="part-row" onClick={() => (selectedPart.value = sel ? null : p.key)}>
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
          <div class="part-name" onDblClick={() => setEditing(true)} title={p.part.id}>
            {p.part.id}
          </div>
        )}
        <div class="muted small">
          {num(p.w, p.w < 100 ? 1 : 0)} × {num(p.h, p.h < 100 ? 1 : 0)}
          {holes ? ' · ' + (holes === 1 ? t('1 hole') : t('%1 holes', holes)) : ''}
        </div>
      </div>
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
      <div class="row wrap">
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

function SimplePartForm({ onDone }: { onDone: () => void }) {
  const kind = useSignal<'rect' | 'disc'>('rect');
  const a = useSignal(200);
  const b = useSignal(100);
  const copies = useSignal(10);
  return (
    <div class="simple">
      <div class="chips" role="radiogroup" aria-label={t('Shape')}>
        <button role="radio" aria-checked={kind.value === 'rect'} class="chip" onClick={() => (kind.value = 'rect')}>
          <IconRect size={16} /> {t('Rectangle')}
        </button>
        <button role="radio" aria-checked={kind.value === 'disc'} class="chip" onClick={() => {
            kind.value = 'disc';
            b.value = 0;
          }}>
          <IconCircle size={16} /> {t('Disc')}
        </button>
      </div>
      <div class="row">
        <NumberField label={kind.value === 'rect' ? t('Width') : t('Diameter')} unit="mm" value={a.value} min={1} onChange={(v) => (a.value = v)} />
        <NumberField label={kind.value === 'rect' ? t('Height') : t('Hole Ø')} unit="mm" value={b.value} min={0} onChange={(v) => (b.value = v)} />
        <NumberField label={t('Copies')} value={copies.value} min={1} onChange={(v) => (copies.value = Math.round(v))} />
      </div>
      <div class="row end">
        <button class="btn" onClick={onDone}>
          {t('Cancel')}
        </button>
        <button
          class="btn primary"
          onClick={() => {
            if (kind.value === 'rect') addRectangle(a.value, Math.max(1, b.value), copies.value);
            else addDisc(a.value, b.value < a.value ? b.value : 0, copies.value);
            onDone();
          }}
        >
          {t('Add')}
        </button>
      </div>
    </div>
  );
}

export function PartsPanel() {
  const query = useSignal('');
  const adding = useSignal(false);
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
        <button class="btn primary small-btn" onClick={openFilePicker}>
          <IconUpload size={16} /> {t('Add')}
        </button>
      </div>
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
          <button class="btn" onClick={() => loadExample()}>
            {t('Try the example')}
          </button>
        </div>
      )}
      <div class="parts-foot">
        {adding.value ? (
          <SimplePartForm onDone={() => (adding.value = false)} />
        ) : (
          <button class="btn ghost wide" onClick={() => (adding.value = true)}>
            <IconPlus size={16} /> {t('Rectangle or disc')}
          </button>
        )}
      </div>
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
    </Section>
  );
}

export function materialName(m: string) {
  const names: Record<string, string> = {
    S235: t('Steel S235'),
    S355: t('Steel S355'),
    DC01: t('Cold-rolled steel DC01'),
    'AISI 304': t('Stainless AISI 304'),
    'AISI 316': t('Stainless AISI 316'),
    AlMg3: t('Aluminium AlMg3'),
    'Al 1050': t('Aluminium 1050'),
    Cu: t('Copper'),
    CuZn: t('Brass'),
  };
  return names[m] ?? m;
}

// ------------------------------------------------------------------------------------- nesting

const ROT: { id: RotationMode; label: () => string }[] = [
  { id: 'none', label: () => t('No') },
  { id: '180', label: () => '180°' },
  { id: '90', label: () => '90°' },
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
  return (
    <>
      <Section title={t('Cutting')}>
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
  const list = posts.value;
  const preview = useSignal('');
  const n = nested.value;
  useEffect(() => {
    let live = true;
    if (!n || running.value) {
      preview.value = '';
      return;
    }
    programPreview()
      .then((p) => live && (preview.value = p.split('\n').slice(0, 60).join('\n')))
      .catch(() => {});
    return () => {
      live = false;
    };
  }, [n, postId.value, cutParams.value, running.value]);
  const current = list.find((p) => p.id === postId.value);
  return (
    <>
      <Section title={t('Machine')}>
        <label class="field">
          <span class="field-label">{t('Control (postprocessor)')}</span>
          <span class="field-box">
            <select value={postId.value} onChange={(e) => (postId.value = (e.target as HTMLSelectElement).value)}>
              {list.map((p) => (
                <option value={p.id}>{t(p.name)}</option>
              ))}
            </select>
          </span>
        </label>
        {current?.description && <div class="muted small">{t(current.description)}</div>}
        <button class="btn primary big" onClick={downloadProgram} disabled={!n || !!running.value}>
          <IconDownload /> {t('Download the program')} {current ? `(.${current.extension})` : ''}
        </button>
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
