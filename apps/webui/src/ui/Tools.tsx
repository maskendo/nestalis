// What floats over the sheet: the tools for the chosen part, and the simulation's controls.
import { num, t } from '../i18n';
import { addCopy, busy, fillSheet, removeItem, toSheet, turnItem } from '../manual';
import { SPEEDS, pause, play, seek, simPlan, simPlaying, simSpeed, simTime } from '../sim';
import { currentSheet, nested, running, selectedItem, selectedPart, showCutOrder, step } from '../state';
import { IconClose, IconPlay, IconPlus, IconTrash } from './icons';

const IconTurn = () => (
  <svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">
    <path d="M20 11a8 8 0 1 0-2.3 5.7" />
    <path d="M20 4v7h-7" />
  </svg>
);
const IconFill = () => (
  <svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">
    <rect x="3" y="3" width="7" height="7" rx="1" />
    <rect x="14" y="3" width="7" height="7" rx="1" />
    <rect x="3" y="14" width="7" height="7" rx="1" />
    <rect x="14" y="14" width="7" height="7" rx="1" stroke-dasharray="2 2" />
  </svg>
);
const IconPause = () => (
  <svg width="18" height="18" viewBox="0 0 24 24" fill="currentColor" aria-hidden="true">
    <rect x="6" y="5" width="4" height="14" rx="1" />
    <rect x="14" y="5" width="4" height="14" rx="1" />
  </svg>
);

/** The chosen part on the sheet: turn it, remove it, add a copy, fill the sheet, take it elsewhere. */
export function ItemBar() {
  const n = nested.value;
  const i = selectedItem.value;
  if (!n || i === null || running.value || step.value === 'cut') return null;
  const it = n.solution.items[i];
  if (!it) return null;
  const name = n.parts[it.part].id;
  const close = () => {
    selectedItem.value = null;
    selectedPart.value = null;
  };
  return (
    <div class={'itembar' + (busy.value ? ' itembar-busy' : '')} role="toolbar" aria-label={t('The chosen part: %1', name)} aria-busy={busy.value}>
      <span class="itembar-name" title={name}>
        {busy.value ? t('Working…') : name}
      </span>
      <button onClick={() => turnItem(i)} title={t('Turn (R)')} aria-label={t('Turn')}>
        <IconTurn />
        <span>{t('Turn')}</span>
      </button>
      <button onClick={() => addCopy(it.part, it.rot)} title={t('One more copy')} aria-label={t('One more copy')}>
        <IconPlus size={18} />
        <span>{t('Copy')}</span>
      </button>
      <button onClick={() => fillSheet(it.part)} title={t('Fill the room left with this part')} aria-label={t('Fill the room left with this part')}>
        <IconFill />
        <span>{t('Fill')}</span>
      </button>
      <label class="itembar-sheet" title={t('Take it to another sheet')}>
        <select
          aria-label={t('Take it to another sheet')}
          value={it.sheet}
          onChange={(e) => toSheet(i, Number((e.target as HTMLSelectElement).value))}
        >
          {Array.from({ length: n.solution.sheets }, (_, s) => (
            <option value={s}>{t('Sheet %1', s + 1)}</option>
          ))}
          <option value={n.solution.sheets}>{t('A new sheet')}</option>
        </select>
      </label>
      <button class="danger" onClick={() => removeItem(i)} title={t('Remove from the sheet (Del)')} aria-label={t('Remove from the sheet')}>
        <IconTrash size={18} />
      </button>
      <button onClick={close} aria-label={t('Close')} title={t('Close (Esc)')}>
        <IconClose size={18} />
      </button>
    </div>
  );
}

function clock(s: number) {
  const m = Math.floor(s / 60);
  const r = Math.floor(s % 60);
  return m >= 60 ? `${Math.floor(m / 60)}:${String(m % 60).padStart(2, '0')}:${String(r).padStart(2, '0')}` : `${m}:${String(r).padStart(2, '0')}`;
}

/** Play the cutting of the sheet: the head goes round the parts in the machine's order. */
export function SimPlayer({ inline = false }: { inline?: boolean }) {
  const plan = simPlan.value;
  if (step.value !== 'cut' || !plan || plan.index !== currentSheet.value || !showCutOrder.value || running.value) return null;
  const total = plan.seconds;
  const now = simTime.value;
  // The contour the head is on: how many are done.
  let done = 0;
  const st = plan.steps;
  for (let i = 0; i + 7 < st.length; i += 8) {
    if (st[i + 5] > now) break;
    if (st[i] === 1) done++; // a pierce starts each contour
  }
  return (
    <div class={inline ? 'sim sim-inline' : 'sim'} role="group" aria-label={t('Simulation of the cutting')}>
      <button class="sim-play" onClick={() => (simPlaying.value ? pause() : play())} aria-label={simPlaying.value ? t('Pause') : t('Play')}>
        {simPlaying.value ? <IconPause /> : <IconPlay />}
      </button>
      <div class="sim-main">
        <input
          type="range"
          min={0}
          max={total}
          step={total / 1000 || 1}
          value={now}
          aria-label={t('Time')}
          onInput={(e) => {
            pause();
            seek(Number((e.target as HTMLInputElement).value));
          }}
        />
        <div class="between small muted">
          <span>
            {clock(now)} / {clock(total)}
          </span>
          <span>{t('Contour %1 of %2', num(done), num(plan.contours.length))}</span>
        </div>
      </div>
      <div class="sim-speed" role="radiogroup" aria-label={t('Speed')}>
        {SPEEDS.map((v) => (
          <button role="radio" aria-checked={simSpeed.value === v} onClick={() => (simSpeed.value = v)}>
            ×{v}
          </button>
        ))}
      </div>
    </div>
  );
}

/** A line under the sheet saying how to work on it by hand. */
export function HandHint() {
  if (!nested.value || running.value || step.value === 'cut' || selectedItem.value !== null) return null;
  return <div class="hint muted small">{matchMedia('(pointer: coarse)').matches ? t('Tap a part to move, turn or copy it.') : t('Drag a part to move it; click it to turn, copy or remove it.')}</div>;
}

