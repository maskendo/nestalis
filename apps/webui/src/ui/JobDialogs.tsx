// The jobs kept in the browser, what to look at in the parts, and the keys.
import { useEffect, useState } from 'preact/hooks';
import { describe, flagged, issues, worst } from '../check';
import { ringBox, svgPath } from '../geometry';
import { lang, num, percent, size, t } from '../i18n';
import { duplicateJob, jobs, openJob, removeJob, type JobEntry } from '../jobs';
import { cutParams, jobId, newProject, parts, sheet } from '../state';
import { closeWindow, openWindow } from './dialogs';
import { Dialog } from './fields';
import { IconPlus, IconSearch, IconTrash } from './icons';
import { materialName } from './names';

export function JobsDialog() {
  const [q, setQ] = useState('');
  const [gone, setGone] = useState<string | null>(null);
  const list = jobs.value.filter((j) => (j.name || t('Untitled job')).toLowerCase().includes(q.trim().toLowerCase()));
  const when = (at: number) => new Date(at).toLocaleString(lang.value === 'zh' ? 'zh-CN' : lang.value, { day: 'numeric', month: 'short', hour: '2-digit', minute: '2-digit' });
  return (
    <Dialog
      title={t('My jobs')}
      onClose={closeWindow}
      size="large"
      footer={
        <>
          <span class="grow dialog-note muted small">{t('They are kept in this browser. Save the important ones as a file too.')}</span>
          <button
            type="button"
            class="btn primary"
            onClick={() => {
              newProject();
              closeWindow();
            }}
          >
            <IconPlus size={16} /> {t('New job')}
          </button>
        </>
      }
    >
      {jobs.value.length > 6 && (
        <label class="search">
          <IconSearch size={16} />
          <input placeholder={t('Find a job')} aria-label={t('Find a job')} value={q} onInput={(e) => setQ((e.target as HTMLInputElement).value)} />
        </label>
      )}
      {list.length ? (
        <ul class="jobs">
          {list.map((j: JobEntry) => (
            <li class={j.id === jobId.value ? 'job-now' : ''}>
              <button
                type="button"
                class="job"
                onClick={async () => {
                  if (j.id !== jobId.value) await openJob(j.id);
                  closeWindow();
                }}
              >
                <img src={j.picture} alt="" width="240" height="132" loading="lazy" />
                <b>{j.name || t('Untitled job')}</b>
                <span class="muted small">
                  {t('%1 parts', num(j.copies))} · {materialName(j.material)} {num(j.thickness, j.thickness % 1 ? 1 : 0)} mm
                </span>
                <span class="muted small">
                  {j.sheets ? `${j.sheets === 1 ? t('1 sheet') : t('%1 sheets', j.sheets)} · ${percent(j.density)} · ` : ''}
                  {j.id === jobId.value ? t('Open now') : when(j.updated)}
                </span>
              </button>
              <span class="job-do">
                {gone === j.id ? (
                  <button type="button" class="btn small-btn danger-btn" onClick={() => removeJob(j.id)} onBlur={() => setGone(null)} ref={(el) => el?.focus()}>
                    {t('Delete it?')}
                  </button>
                ) : (
                  <>
                    <button type="button" class="btn small-btn" onClick={() => duplicateJob(j.id)}>
                      {t('Duplicate')}
                    </button>
                    <button type="button" class="icon-btn danger" aria-label={t('Delete %1', j.name || t('Untitled job'))} title={t('Delete')} onClick={() => setGone(j.id)}>
                      <IconTrash size={18} />
                    </button>
                  </>
                )}
              </span>
            </li>
          ))}
        </ul>
      ) : (
        <div class="blank">
          <b>{t('No jobs yet')}</b>
          <p class="muted">{t('Every job you make is kept here by itself, to open it again where you left it.')}</p>
        </div>
      )}
    </Dialog>
  );
}

// ------------------------------------------------------------------------------------- check

export function CheckDialog() {
  const list = parts.value.filter((p) => (issues.value.get(p.key) ?? []).length);
  const small = list.some((p) => issues.value.get(p.key)!.some((i) => i.kind === 'smallHoles'));
  const under = cutParams.value.markHolesBelow;
  const thick = sheet.value.thickness;
  return (
    <Dialog
      title={t('Check the parts')}
      onClose={closeWindow}
      size="medium"
      footer={
        small ? (
          <button type="button" class="btn" disabled={under >= thick} onClick={() => (cutParams.value = { ...cutParams.value, markHolesBelow: thick })}>
            {under >= thick ? t('Holes under %1 mm will be marked for the drill', num(under, under % 1 ? 1 : 0)) : t('Mark holes under %1 mm for the drill', num(thick, thick % 1 ? 1 : 0))}
          </button>
        ) : undefined
      }
    >
      <p class="muted">
        {flagged.value.length
          ? flagged.value.length === 1
            ? t('One part has something to look at.')
            : t('%1 parts have something to look at.', flagged.value.length)
          : t('Every part looks fine to cut.')}{' '}
        {t('Checked for %1 mm of material and a %2 mm kerf.', num(thick, thick % 1 ? 1 : 0), size(cutParams.value.kerf))}
      </p>
      <ul class="checks">
        {list.map((p) => {
          const found = issues.value.get(p.key)!;
          const s = svgPath(p.part);
          const pad = Math.max(s.w, s.h) * 0.1;
          return (
            <li>
              <svg viewBox={`${-pad} ${-pad} ${s.w + pad * 2} ${s.h + pad * 2}`} class={'pic pic-' + p.color} width="120" height="96" aria-hidden="true">
                <path d={s.d} fill-rule="evenodd" stroke-width="1.2" vector-effect="non-scaling-stroke" />
                {found.flatMap((i) =>
                  i.areas.slice(0, 40).map((a) => {
                    const b = ringBox(a);
                    const r = Math.max(Math.hypot(b.maxX - b.minX, b.maxY - b.minY) / 2 + pad * 0.15, Math.max(s.w, s.h) * 0.045);
                    return <circle cx={(b.minX + b.maxX) / 2} cy={(b.minY + b.maxY) / 2} r={r} class={i.severity > 1 ? 'spot spot-bad' : 'spot'} vector-effect="non-scaling-stroke" />;
                  }),
                )}
              </svg>
              <div class="check-text">
                <b>{p.part.id}</b>
                {found.map((i) => (
                  <span class={'small ' + (i.severity > 1 ? 'bad' : i.severity ? 'warn' : 'muted')}>{describe(i)}</span>
                ))}
                <button type="button" class="btn small-btn" onClick={() => openWindow({ kind: 'editor', key: p.key })}>
                  {t('Edit the part…')}
                </button>
              </div>
              <span class={'badge badge-' + worst(found)} aria-hidden="true">
                {worst(found) > 1 ? '✕' : '!'}
              </span>
            </li>
          );
        })}
      </ul>
    </Dialog>
  );
}

// ------------------------------------------------------------------------------------- keys

export function HelpDialog() {
  const rows: [string, () => string][] = [
    ['Ctrl K', () => t('Find anything')],
    ['Ctrl O', () => t('Add drawings or open a job')],
    ['Ctrl S', () => t('Save the job as a file')],
    ['Ctrl Enter', () => t('Nest')],
    ['Ctrl Z · Ctrl Y', () => t('Undo and redo')],
    ['1 – 5', () => t('Go to a step')],
    ['PageUp · PageDown', () => t('The sheet before, the next one')],
    ['+ · − · 0', () => t('Zoom in, out, fit')],
    ['N · M', () => t('Names on the parts, measure')],
    ['R', () => t('Turn the chosen part')],
    ['← ↑ → ↓', () => t('Move it 1 mm (10 with Shift)')],
    ['Del', () => t('Remove it from the sheet')],
  ];
  useEffect(() => {}, []);
  return (
    <Dialog title={t('Keyboard')} onClose={closeWindow} size="small">
      <dl class="keys">
        {rows.map(([k, f]) => (
          <>
            <dt>
              {k.split(' · ').map((x) => (
                <kbd>{x}</kbd>
              ))}
            </dt>
            <dd>{f()}</dd>
          </>
        ))}
      </dl>
    </Dialog>
  );
}
