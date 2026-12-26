// The windows of the machine: the cutting tables and the postprocessors of one's own.
import { useEffect, useMemo, useState } from 'preact/hooks';
import { engine } from '../engine/client';
import type { CutSetting, CutTable } from '../engine/types';
import { num, size, t } from '../i18n';
import {
  FAMILIES,
  allPosts,
  copyPost,
  copyTable,
  describeMatch,
  editableTable,
  engineMaterial,
  familyName,
  forgetPost,
  importPosts,
  ownTables,
  setOwnTables,
  setPost,
  tableId,
  tables,
} from '../machine';
import { nested, newKey, ownPosts, postId, programPreview, save, say, sheet, type OwnPost } from '../state';
import { closeWindow } from './dialogs';
import { Check, Chips, Dialog, NumberField, SelectField, TextField, pickFile } from './fields';
import { IconDownload, IconPlus, IconTrash, IconUpload } from './icons';
import { materialName } from './names';

// ------------------------------------------------------------------------------------- tables

export function TablesDialog() {
  const [id, setId] = useState(tableId.value || tables.value[0]?.id || '');
  const table = tables.value.find((x) => x.id === id) ?? tables.value[0];
  const families = table ? FAMILIES.filter((f) => table.rows.some((r) => r.material === f)) : [];
  const [family, setFamily] = useState('steel');
  const shown = families.includes(family) ? family : (families[0] ?? 'steel');
  const own = !!table && editableTable(table.id);
  const [match, setMatch] = useState('');
  useEffect(() => {
    if (!table) return;
    let live = true;
    engine
      .cutSetting(table, engineMaterial(sheet.value.material), sheet.value.thickness)
      .then((m) => live && setMatch(describeMatch(m)))
      .catch(() => {});
    return () => {
      live = false;
    };
  }, [table]);
  const change = (x: Partial<CutTable>) => table && setOwnTables(ownTables.value.map((q) => (q.id === table.id ? { ...q, ...x } : q)));
  const setRow = (index: number, x: Partial<CutSetting>) => table && change({ rows: table.rows.map((r, i) => (i === index ? { ...r, ...x } : r)) });
  const load = async () => {
    const [f] = await pickFile('.csv,text/csv');
    if (!f) return;
    const r = await engine.tableFromCsv(await f.text());
    if (!r.ok) {
      say(t('That is not a cutting table: %1', r.error), 'error', 8000);
      return;
    }
    const made = { ...r.table, id: 'own-' + newKey(), name: r.table.name || f.name.replace(/\.csv$/i, '') };
    setOwnTables([...ownTables.value, made]);
    setId(made.id);
  };
  const cell = (r: CutSetting, i: number, key: 'thickness' | 'feed' | 'pierceSeconds' | 'kerf' | 'leadIn' | 'power' | 'pressure', digits: number) => (
    <td class="n">
      {own ? (
        <input
          inputMode="decimal"
          defaultValue={String(r[key])}
          onChange={(e) => {
            const v = Number((e.target as HTMLInputElement).value.replace(',', '.'));
            if (Number.isFinite(v) && v >= 0) setRow(i, { [key]: v });
            else (e.target as HTMLInputElement).value = String(r[key]);
          }}
        />
      ) : (
        size(r[key], digits)
      )}
    </td>
  );
  return (
    <Dialog
      title={t('Cutting tables')}
      onClose={closeWindow}
      size="large"
      footer={
        <>
          <button type="button" class="btn" onClick={load}>
            <IconUpload size={16} /> CSV
          </button>
          {table && (
            <button type="button" class="btn" onClick={async () => save(`${t(table.name)}.csv`, await engine.tableToCsv({ ...table, name: t(table.name) }), 'text/csv')}>
              <IconDownload size={16} /> CSV
            </button>
          )}
          <span class="grow" />
          {table && (
            <button
              type="button"
              class="btn primary"
              onClick={() => {
                tableId.value = table.id;
                closeWindow();
              }}
            >
              {t('Use it for my machine')}
            </button>
          )}
        </>
      }
    >
      <p class="muted">{t('With a table, the speed, the piercing, the gas and the kerf follow the material and the thickness of the sheet. The built-in ones are rough figures: copy one and write your machine’s.')}</p>
      {table && (
        <>
          <div class="row wrap table-pick">
            <SelectField label={t('Table')} value={table.id} options={tables.value.map((x) => ({ value: x.id, label: t(x.name), group: editableTable(x.id) ? t('My tables') : t('Built in') }))} onChange={setId} />
            <button type="button" class="btn" onClick={() => setId(copyTable(table).id)}>
              {t('Copy to change it')}
            </button>
            {own && (
              <button
                type="button"
                class="btn danger-btn"
                onClick={() => {
                  setOwnTables(ownTables.value.filter((x) => x.id !== table.id));
                  if (tableId.value === table.id) tableId.value = '';
                  setId(tables.value[0]?.id ?? '');
                }}
              >
                <IconTrash size={16} /> {t('Remove')}
              </button>
            )}
          </div>
          {own && <TextField label={t('Name')} value={table.name} onInput={(name) => change({ name })} />}
          <Chips label={t('Material')} value={shown} onChange={setFamily} options={(own ? FAMILIES : families).map((f) => ({ id: f, label: familyName(f) }))} />
          <div class="table-scroll">
            <table class="grid">
              <thead>
                <tr>
                  <th>{t('Thickness')}</th>
                  <th>{t('Speed')}</th>
                  <th>{t('Pierce')}</th>
                  <th>{t('Kerf')}</th>
                  <th>{t('Lead-in')}</th>
                  <th>{t('Power')}</th>
                  <th>{t('Gas')}</th>
                  <th>{t('Pressure')}</th>
                  {own && <th />}
                </tr>
                <tr class="units">
                  <th>mm</th>
                  <th>mm/min</th>
                  <th>s</th>
                  <th>mm</th>
                  <th>mm</th>
                  <th>%</th>
                  <th />
                  <th>bar</th>
                  {own && <th />}
                </tr>
              </thead>
              <tbody>
                {table.rows.map((r, i) =>
                  r.material !== (own ? family : shown) ? null : (
                    <tr key={table.id + i} class={Math.abs(r.thickness - sheet.value.thickness) < 0.01 ? 'grid-on' : ''}>
                      {cell(r, i, 'thickness', 2)}
                      {cell(r, i, 'feed', 0)}
                      {cell(r, i, 'pierceSeconds', 2)}
                      {cell(r, i, 'kerf', 2)}
                      {cell(r, i, 'leadIn', 1)}
                      {cell(r, i, 'power', 0)}
                      <td>{own ? <input defaultValue={r.gas} onChange={(e) => setRow(i, { gas: (e.target as HTMLInputElement).value.trim() })} /> : r.gas}</td>
                      {cell(r, i, 'pressure', 1)}
                      {own && (
                        <td>
                          <button type="button" class="icon-btn danger" aria-label={t('Remove the row')} onClick={() => change({ rows: table.rows.filter((_, k) => k !== i) })}>
                            <IconTrash size={16} />
                          </button>
                        </td>
                      )}
                    </tr>
                  ),
                )}
              </tbody>
            </table>
          </div>
          {own && (
            <button
              type="button"
              class="btn ghost"
              onClick={() => {
                const like = [...table.rows].reverse().find((r) => r.material === family) ?? table.rows[0];
                change({ rows: [...table.rows, { ...like, material: family, thickness: (like?.thickness ?? 0) + 1 }] });
              }}
            >
              <IconPlus size={16} /> {t('Add a thickness')}
            </button>
          )}
          <div class="note small">
            <b>
              {materialName(sheet.value.material)}, {num(sheet.value.thickness, sheet.value.thickness % 1 ? 1 : 0)} mm:
            </b>{' '}
            {match}
          </div>
        </>
      )}
    </Dialog>
  );
}

// ------------------------------------------------------------------------------------- posts

type FieldKind = 'text' | 'lines' | 'flag' | 'number';
interface PostField {
  key: string;
  label: string;
  kind: FieldKind;
}
const GROUPS: { title: string; fields: PostField[] }[] = [
  {
    title: 'Program',
    fields: [
      { key: 'inicio', label: 'Before everything', kind: 'lines' },
      { key: 'preparacion', label: 'Set-up (units, absolute, plane)', kind: 'lines' },
      { key: 'fin', label: 'End of the program', kind: 'lines' },
      { key: 'cambioChapa', label: 'Between sheets', kind: 'text' },
      { key: 'ficheroPorChapa', label: 'One file per sheet', kind: 'flag' },
      { key: 'numeroPrograma', label: 'Program number', kind: 'number' },
    ],
  },
  {
    title: 'Beam',
    fields: [
      { key: 'encender', label: 'Switch on', kind: 'text' },
      { key: 'apagar', label: 'Switch off', kind: 'text' },
      { key: 'pausaPerforar', label: 'Wait while piercing', kind: 'flag' },
      { key: 'pausa', label: 'Wait ({s} seconds, {ms} milliseconds)', kind: 'text' },
      { key: 'potenciaMaxima', label: 'Full power (S)', kind: 'number' },
      { key: 'grabar', label: 'Engrave', kind: 'text' },
      { key: 'trasGrabar', label: 'After engraving', kind: 'text' },
    ],
  },
  {
    title: 'Each contour',
    fields: [
      { key: 'inicioContorno', label: 'At the pierce point', kind: 'lines' },
      { key: 'finContorno', label: 'After switching off', kind: 'lines' },
      { key: 'inicioChapa', label: 'Start of each sheet', kind: 'lines' },
      { key: 'finChapa', label: 'End of each sheet', kind: 'lines' },
    ],
  },
  {
    title: 'Format',
    fields: [
      { key: 'extension', label: 'File extension', kind: 'text' },
      { key: 'decimales', label: 'Decimals', kind: 'number' },
      { key: 'comentarioAbre', label: 'Comments open with', kind: 'text' },
      { key: 'comentarioCierra', label: 'and close with', kind: 'text' },
      { key: 'numerosDeLinea', label: 'Line numbers (N10, N20…)', kind: 'flag' },
      { key: 'arcos', label: 'Arcs as G2 and G3', kind: 'flag' },
      { key: 'dosCifras', label: 'Two-digit codes (G01, M03)', kind: 'flag' },
      { key: 'espacios', label: 'Spaces between words', kind: 'flag' },
      { key: 'modalG', label: 'G0 and G1 only when they change', kind: 'flag' },
      { key: 'modalXY', label: 'X and Y only when they change', kind: 'flag' },
      { key: 'soloAscii', label: 'No accents in the comments', kind: 'flag' },
      { key: 'incremental', label: 'Each move from the last one (G91)', kind: 'flag' },
      { key: 'pulgadas', label: 'In inches', kind: 'flag' },
      { key: 'invertirY', label: 'Y grows upwards', kind: 'flag' },
    ],
  },
  {
    title: 'Kerf and Z axis',
    fields: [
      { key: 'compensacionMaquina', label: 'The control offsets the kerf (G41)', kind: 'flag' },
      { key: 'compensacionOn', label: 'Offset on', kind: 'text' },
      { key: 'compensacionOff', label: 'Offset off', kind: 'text' },
      { key: 'ejeZ', label: 'It has a Z axis (router)', kind: 'flag' },
      { key: 'zSeguridad', label: 'Safe height, mm', kind: 'number' },
      { key: 'zProfundidad', label: 'Cutting depth, mm', kind: 'number' },
      { key: 'rpm', label: 'Spindle speed, rpm', kind: 'number' },
    ],
  },
];

export function PostDialog() {
  const own = ownPosts.value.find((p) => p.id === postId.value);
  const [program, setProgram] = useState('');
  const [bad, setBad] = useState<string[]>([]);
  const [group, setGroup] = useState(GROUPS[0].title);
  useEffect(() => {
    let live = true;
    const id = setTimeout(() => {
      programPreview()
        .then((r) => {
          if (!live || !r) return;
          setProgram((r.program ?? '').split('\n').slice(0, 400).join('\n'));
          setBad(r.check && !r.check.ok ? r.check.problems : []);
        })
        .catch(() => {});
    }, 200);
    return () => {
      live = false;
      clearTimeout(id);
    };
  }, [own, postId.value, nested.value]);
  const list = useMemo(() => allPosts.value.map((p) => ({ value: p.id, label: p.own ? p.name : t(p.name), group: p.own ? t('My postprocessors') : t('Built in') })), [allPosts.value]);
  const set = (key: string, v: unknown) => own && setPost({ ...own, [key]: v } as OwnPost);
  const load = async () => {
    const [f] = await pickFile('.json,application/json');
    if (!f) return;
    try {
      const n = importPosts(await f.text());
      if (n) say(n === 1 ? t('1 postprocessor added.') : t('%1 postprocessors added.', n), 'ok');
      else throw new Error();
    } catch {
      say(t('%1 has no postprocessor.', f.name), 'error');
    }
  };
  return (
    <Dialog
      title={t('Postprocessors')}
      onClose={closeWindow}
      size="large"
      class="post"
      footer={
        <>
          <button type="button" class="btn" onClick={load}>
            <IconUpload size={16} /> {t('Import')}
          </button>
          {own && (
            <button type="button" class="btn" onClick={() => save(`${own.nombre}.json`, JSON.stringify(own, null, 2), 'application/json')}>
              <IconDownload size={16} /> {t('Export')}
            </button>
          )}
          <span class="grow" />
          <button type="button" class="btn primary" onClick={closeWindow}>
            {t('Done')}
          </button>
        </>
      }
    >
      <div class="post-form">
        <div class="row wrap table-pick">
          <SelectField label={t('Postprocessor')} value={postId.value} options={list} onChange={(v) => (postId.value = v)} />
          <button type="button" class="btn" onClick={() => copyPost(postId.value).then((p) => (postId.value = p.id))}>
            {t('Copy to change it')}
          </button>
          {own && (
            <button type="button" class="btn danger-btn" onClick={() => forgetPost(own.id)}>
              <IconTrash size={16} /> {t('Remove')}
            </button>
          )}
        </div>
        {own ? (
          <>
            <TextField label={t('Name')} value={own.nombre} onInput={(v) => set('nombre', v)} />
            <div class="filters" role="radiogroup" aria-label={t('Groups')}>
              {GROUPS.map((g) => (
                <button type="button" role="radio" aria-checked={group === g.title} onClick={() => setGroup(g.title)}>
                  {t(g.title)}
                </button>
              ))}
            </div>
            <div class="post-fields">
              {GROUPS.find((g) => g.title === group)!.fields.map((f) =>
                f.kind === 'flag' ? (
                  <Check checked={!!own[f.key]} onChange={(v) => set(f.key, v)}>
                    {t(f.label)}
                  </Check>
                ) : f.kind === 'number' ? (
                  <NumberField label={t(f.label)} value={Number(own[f.key] ?? 0)} onChange={(v) => set(f.key, v)} />
                ) : f.kind === 'text' ? (
                  <TextField mono label={t(f.label)} value={String(own[f.key] ?? '')} onInput={(v) => set(f.key, v)} />
                ) : (
                  <label class="field">
                    <span class="field-label">{t(f.label)}</span>
                    <textarea
                      class="mono"
                      rows={Math.max(2, ((own[f.key] as string[]) ?? []).length + 1)}
                      spellcheck={false}
                      value={((own[f.key] as string[]) ?? []).join('\n')}
                      onInput={(e) => set(f.key, (e.target as HTMLTextAreaElement).value.split('\n').filter((l, i, a) => l.trim() || i < a.length - 1))}
                    />
                  </label>
                ),
              )}
            </div>
            <p class="muted small">{t('Between braces: {program}, {material}, {thickness}, {width}, {height}, {sheet}, {sheets}, {date}, {power}.')}</p>
          </>
        ) : (
          <p class="muted">{t('The built-in ones are not changed: copy the one most like your control and write what yours needs. You can also bring the ones you made in the desktop program.')}</p>
        )}
      </div>
      <div class="post-program">
        <span class="field-label">{t('The program of this job')}</span>
        {bad.length > 0 && <div class="note note-warn small">{bad.join(' ')}</div>}
        {program ? <pre class="code">{program}</pre> : <div class="blank muted">{t('Nest the parts first.')}</div>}
      </div>
    </Dialog>
  );
}
