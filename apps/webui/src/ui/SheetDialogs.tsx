// The windows of the sheet: the zones to keep free, the stock of the workshop, and which sheet
// suits the job best.
import { useEffect, useRef, useState } from 'preact/hooks';
import { money, num, percent, t } from '../i18n';
import { MATERIALS } from '../quote';
import { nested, sheet, startNesting, type Zone } from '../state';
import {
  bestCandidate,
  candidates,
  compareSheets,
  comparing,
  keepRemnant,
  newItem,
  setStock,
  stock,
  stopComparing,
  takeSheets,
  useCandidate,
  useStock,
  type StockItem,
} from '../stock';
import { closeWindow } from './dialogs';
import { Check, Dialog, NumberField, TextField } from './fields';
import { IconPlus, IconTrash } from './icons';
import { materialName } from './names';

// ------------------------------------------------------------------------------------- zones

export function ZonesDialog() {
  const s = sheet.value;
  const [zones, setZones] = useState<Zone[]>(s.zones ?? []);
  const [sel, setSel] = useState<number | null>(zones.length ? 0 : null);
  const box = useRef<SVGSVGElement>(null);
  const drag = useRef<{ x: number; y: number; zone: number | null; from?: Zone } | null>(null);
  const pad = Math.max(s.width, s.height) * 0.03;
  const at = (e: PointerEvent) => {
    const m = box.current!.getScreenCTM()!.inverse();
    const p = new DOMPoint(e.clientX, e.clientY).matrixTransform(m);
    return { x: p.x, y: p.y };
  };
  const grid = Math.max(1, Math.round(Math.max(s.width, s.height) / 600)) * 5;
  const snap = (v: number) => Math.round(v / grid) * grid;
  const within = (z: Zone): Zone => {
    const x = Math.max(0, Math.min(s.width, z.x)),
      y = Math.max(0, Math.min(s.height, z.y));
    return { x, y, w: Math.max(0, Math.min(s.width - x, z.w)), h: Math.max(0, Math.min(s.height - y, z.h)) };
  };
  const set = (i: number, z: Zone) => setZones((l) => l.map((o, k) => (k === i ? z : o)));
  const strip = (edge: 'left' | 'right' | 'top' | 'bottom') => {
    const d = 50;
    const z = {
      left: { x: 0, y: 0, w: d, h: s.height },
      right: { x: s.width - d, y: 0, w: d, h: s.height },
      top: { x: 0, y: 0, w: s.width, h: d },
      bottom: { x: 0, y: s.height - d, w: s.width, h: d },
    }[edge];
    setZones([...zones, z]);
    setSel(zones.length);
  };
  const z = sel !== null ? zones[sel] : null;
  const done = () => {
    sheet.value = { ...sheet.value, zones: zones.filter((q) => q.w > 0 && q.h > 0) };
    closeWindow();
  };
  return (
    <Dialog
      title={t('Zones to keep free')}
      onClose={closeWindow}
      size="large"
      class="zones"
      footer={
        <>
          <span class="grow dialog-note muted small">{zones.length ? (zones.length === 1 ? t('1 zone, on every sheet of the job') : t('%1 zones, on every sheet of the job', zones.length)) : ''}</span>
          <button type="button" class="btn" onClick={closeWindow}>
            {t('Cancel')}
          </button>
          <button type="button" class="btn primary" onClick={done}>
            {t('Done')}
          </button>
        </>
      }
    >
      <p class="muted">{t('No part will go there: clamps, a damaged area, a corner already used. Drag on the sheet to draw one.')}</p>
      <svg
        ref={box}
        class="zone-sheet"
        viewBox={`${-pad} ${-pad} ${s.width + pad * 2} ${s.height + pad * 2}`}
        onPointerDown={(e) => {
          (e.currentTarget as Element).setPointerCapture(e.pointerId);
          const p = at(e);
          let hit = -1;
          zones.forEach((q, i) => p.x >= q.x && p.x <= q.x + q.w && p.y >= q.y && p.y <= q.y + q.h && (hit = i));
          if (hit >= 0) {
            setSel(hit);
            drag.current = { ...p, zone: hit, from: zones[hit] };
          } else drag.current = { x: snap(p.x), y: snap(p.y), zone: null };
        }}
        onPointerMove={(e) => {
          const d = drag.current;
          if (!d) return;
          const p = at(e);
          if (d.from && d.zone !== null) {
            const f = d.from;
            set(d.zone, { ...f, x: Math.max(0, Math.min(s.width - f.w, snap(f.x + p.x - d.x))), y: Math.max(0, Math.min(s.height - f.h, snap(f.y + p.y - d.y))) });
            return;
          }
          const x = snap(p.x),
            y = snap(p.y);
          const made = within({ x: Math.min(d.x, x), y: Math.min(d.y, y), w: Math.abs(x - d.x), h: Math.abs(y - d.y) });
          if (d.zone === null) {
            if (made.w < grid || made.h < grid) return;
            d.zone = zones.length;
            setZones([...zones, made]);
            setSel(d.zone);
          } else set(d.zone, made);
        }}
        onPointerUp={() => (drag.current = null)}
        role="img"
        aria-label={t('The sheet with its zones')}
      >
        <defs>
          <pattern id="hatch" width={pad * 0.9} height={pad * 0.9} patternUnits="userSpaceOnUse" patternTransform="rotate(45)">
            <rect width={pad * 0.45} height={pad * 0.9} class="zone-hatch" />
          </pattern>
        </defs>
        <rect width={s.width} height={s.height} class="zone-back" vector-effect="non-scaling-stroke" />
        {zones.map((q, i) => (
          <rect x={q.x} y={q.y} width={q.w} height={q.h} fill="url(#hatch)" class={'zone' + (i === sel ? ' zone-on' : '')} vector-effect="non-scaling-stroke" />
        ))}
      </svg>
      <div class="row wrap">
        <span class="muted small">{t('Add a strip along an edge:')}</span>
        {(['left', 'right', 'top', 'bottom'] as const).map((e) => (
          <button type="button" class="btn small-btn" onClick={() => strip(e)}>
            {{ left: t('Left'), right: t('Right'), top: t('Top'), bottom: t('Bottom') }[e]}
          </button>
        ))}
      </div>
      {z && sel !== null && (
        <div class="zone-edit">
          <NumberField label={t('From the left')} unit="mm" value={z.x} min={0} onChange={(x) => set(sel, within({ ...z, x }))} />
          <NumberField label={t('From the top')} unit="mm" value={z.y} min={0} onChange={(y) => set(sel, within({ ...z, y }))} />
          <NumberField label={t('Width')} unit="mm" value={z.w} min={1} onChange={(w) => set(sel, within({ ...z, w }))} />
          <NumberField label={t('Height')} unit="mm" value={z.h} min={1} onChange={(h) => set(sel, within({ ...z, h }))} />
          <button
            type="button"
            class="icon-btn danger"
            aria-label={t('Remove the zone')}
            title={t('Remove the zone')}
            onClick={() => {
              setZones(zones.filter((_, i) => i !== sel));
              setSel(null);
            }}
          >
            <IconTrash size={18} />
          </button>
        </div>
      )}
    </Dialog>
  );
}

// ------------------------------------------------------------------------------------- stock

export function StockDialog() {
  const [edit, setEdit] = useState<StockItem | null>(null);
  const [only, setOnly] = useState(false);
  const s = sheet.value;
  const suits = (i: StockItem) => i.material === s.material && Math.abs(i.thickness - s.thickness) < 0.01;
  const list = stock.value.filter((i) => !only || suits(i));
  const area = stock.value.reduce((a, i) => a + i.width * i.height * i.quantity, 0) / 1e6;
  return (
    <Dialog
      title={t('Stock of sheets and remnants')}
      onClose={closeWindow}
      size="large"
      footer={
        <>
          <span class="grow dialog-note muted small">
            {t('%1 sheets and remnants, %2 m²', num(stock.value.reduce((a, i) => a + i.quantity, 0)), num(area, 1))}
          </span>
          {nested.value && (
            <button type="button" class="btn" onClick={keepRemnant}>
              {t('Keep the remnant of this job')}
            </button>
          )}
          <button type="button" class="btn primary" onClick={() => setEdit(newItem())}>
            <IconPlus size={16} /> {t('Add')}
          </button>
        </>
      }
    >
      {edit ? (
        <StockForm
          item={edit}
          onCancel={() => setEdit(null)}
          onSave={(i) => {
            setStock(stock.value.some((x) => x.id === i.id) ? stock.value.map((x) => (x.id === i.id ? i : x)) : [...stock.value, i]);
            setEdit(null);
          }}
        />
      ) : (
        <>
          {stock.value.length > 0 && (
            <Check checked={only} onChange={setOnly} small>
              {t('Only %1, %2 mm', materialName(s.material), num(s.thickness, s.thickness % 1 ? 1 : 0))}
            </Check>
          )}
          {list.length ? (
            <ul class="stock">
              {list.map((i) => {
                const k = 64 / Math.max(i.width, i.height, 1);
                return (
                  <li class={suits(i) ? '' : 'stock-other'}>
                    <span class="stock-pic" aria-hidden="true">
                      <span class={i.remnant ? 'stock-remnant' : ''} style={{ width: Math.max(6, i.width * k) + 'px', height: Math.max(6, i.height * k) + 'px' }} />
                    </span>
                    <button type="button" class="stock-text" onClick={() => setEdit(i)} title={t('Change it')}>
                      <b>
                        {num(i.width)} × {num(i.height)} mm
                      </b>
                      <span class="muted small">
                        {materialName(i.material)} · {num(i.thickness, i.thickness % 1 ? 1 : 0)} mm · {i.quantity === 1 ? t('1 unit') : t('%1 units', num(i.quantity))}
                        {i.place && ` · ${i.place}`}
                      </span>
                      {i.note && <span class="muted small">{i.note}</span>}
                    </button>
                    <span class="stock-do">
                      <button
                        type="button"
                        class="btn small-btn"
                        onClick={() => {
                          useStock(i);
                          closeWindow();
                        }}
                      >
                        {t('Use')}
                      </button>
                      {nested.value && suits(i) && nested.value.sheet.width === i.width && nested.value.sheet.height === i.height && (
                        <button type="button" class="btn small-btn" onClick={() => takeSheets(i.id)}>
                          {t('Take %1 out', nested.value.solution.sheets)}
                        </button>
                      )}
                      <button type="button" class="icon-btn danger" aria-label={t('Remove')} title={t('Remove')} onClick={() => setStock(stock.value.filter((x) => x.id !== i.id))}>
                        <IconTrash size={18} />
                      </button>
                    </span>
                  </li>
                );
              })}
            </ul>
          ) : (
            <div class="blank">
              <b>{only && stock.value.length ? t('Nothing of this material and thickness.') : t('The stock is empty')}</b>
              <p class="muted">{t('Write down the sheets you have and keep the remnants of your jobs: you can nest on them later, and compare them with new sheets.')}</p>
            </div>
          )}
        </>
      )}
    </Dialog>
  );
}

function StockForm({ item, onSave, onCancel }: { item: StockItem; onSave: (i: StockItem) => void; onCancel: () => void }) {
  const [i, setI] = useState(item);
  const set = (x: Partial<StockItem>) => setI({ ...i, ...x });
  return (
    <div class="stock-form">
      <div class="form-grid">
        <TextField label={t('Material')} value={i.material} onInput={(material) => set({ material })} list="stock-materials" />
        <NumberField label={t('Thickness')} unit="mm" value={i.thickness} min={0} onChange={(thickness) => set({ thickness })} />
        <NumberField label={t('Width')} unit="mm" value={i.width} min={1} onChange={(width) => set({ width })} />
        <NumberField label={t('Height')} unit="mm" value={i.height} min={1} onChange={(height) => set({ height })} />
        <NumberField label={t('Quantity')} value={i.quantity} min={1} onChange={(q) => set({ quantity: Math.round(q) })} />
        <TextField label={t('Where it is')} value={i.place} placeholder={t('Shelf 2')} onInput={(place) => set({ place })} />
      </div>
      <datalist id="stock-materials">
        {MATERIALS.map((m) => (
          <option value={m.id}>{materialName(m.id)}</option>
        ))}
      </datalist>
      <TextField label={t('Note')} value={i.note} onInput={(note) => set({ note })} />
      <Check checked={i.remnant} onChange={(remnant) => set({ remnant })}>
        {t('It is a remnant (used up first)')}
      </Check>
      <div class="row end">
        <button type="button" class="btn" onClick={onCancel}>
          {t('Cancel')}
        </button>
        <button type="button" class="btn primary" onClick={() => onSave(i)}>
          {t('Save')}
        </button>
      </div>
    </div>
  );
}

// ------------------------------------------------------------------------------------- comparing

export function CompareDialog() {
  useEffect(() => {
    compareSheets();
    return stopComparing;
  }, []);
  const list = candidates.value;
  const best = bestCandidate(list);
  const done = list.filter((c) => c.result).length;
  return (
    <Dialog
      title={t('Which sheet suits this job?')}
      onClose={closeWindow}
      size="large"
      footer={
        <span class="grow dialog-note muted small" role="status">
          {comparing.value ? t('Nesting on each one… %1 of %2', done, list.length) : t('First layout on each sheet, without looking for a better one.')}
        </span>
      }
    >
      <div class="bar">
        <div style={{ width: (list.length ? (done / list.length) * 100 : 0) + '%' }} />
      </div>
      <ul class="compare">
        {list.map((c) => {
          const r = c.result;
          const short = r && c.item && c.item.quantity < r.sheets;
          return (
            <li class={c === best ? 'compare-best' : ''}>
              <div class="compare-name">
                <b>
                  {num(c.width)} × {num(c.height)}
                </b>
                <span class="muted small">{c.name}</span>
                {c === best && <span class="pill pill-ok">{t('The cheapest')}</span>}
              </div>
              {r ? (
                <>
                  <div class="compare-bar" aria-hidden="true">
                    <div style={{ width: Math.round(r.usage * 100) + '%' }} />
                  </div>
                  <div class="compare-facts small">
                    <span>{r.sheets === 1 ? t('1 sheet') : t('%1 sheets', r.sheets)}</span>
                    <span>{percent(r.usage)}</span>
                    <span>{t('%1 kg', num(r.kg, 1))}</span>
                    <b>{money(r.cost)}</b>
                  </div>
                  {r.missing > 0 && <span class="warn small">{r.missing === 1 ? t('1 part does not fit') : t('%1 parts do not fit', r.missing)}</span>}
                  {short && <span class="warn small">{t('There are only %1 in the stock.', c.item!.quantity)}</span>}
                </>
              ) : (
                <span class="muted small">{comparing.value ? '…' : ''}</span>
              )}
              <button
                type="button"
                class={'btn small-btn' + (c === best ? ' primary' : '')}
                disabled={!r || r.sheets === 0}
                onClick={() => {
                  stopComparing();
                  useCandidate(c);
                  closeWindow();
                  startNesting();
                }}
              >
                {t('Use this sheet')}
              </button>
            </li>
          );
        })}
      </ul>
    </Dialog>
  );
}
