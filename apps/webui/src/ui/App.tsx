// The whole interface, in three layouts: computer (three columns), tablet (a rail and a floating
// panel over the sheet) and phone (the sheet, a card and the five steps at the bottom).
import { useSignal } from '@preact/signals';
import { useEffect, useState } from 'preact/hooks';
import { LANGS, lang, num, percent, setLang, t, type Lang } from '../i18n';
import {
  STEPS,
  addFiles,
  currentSheet,
  downloadAllDxf,
  downloadProject,
  startNesting,
  downloadSheetDxf,
  downloadSheetSvg,
  engineInfo,
  itemsOnSheet,
  loadExample,
  nested,
  newProject,
  notice,
  parts,
  projectName,
  running,
  savedAt,
  sheet,
  stale,
  step,
  type Step,
} from '../state';
import { dialog, openWindow } from './dialogs';
import { ImageDialog, LibraryDialog, TextDialog } from './AddDialogs';
import { CheckDialog, HelpDialog, JobsDialog } from './JobDialogs';
import { PostDialog, TablesDialog } from './MachineDialogs';
import { Palette, palette } from './Palette';
import { PartEditor } from './PartEditor';
import { CompareDialog, StockDialog, ZonesDialog } from './SheetDialogs';
import { jobs } from '../jobs';
import { themeChoice, viewOptions, type ThemeChoice } from '../view';
import { IconJobs, IconKeys, IconPlus, IconSearch, IconClose, IconCut, IconDownload, IconMachine, IconMore, IconNest, IconParts, IconSheet, IconTune, IconUpload, Logo } from './icons';
import { CutPanel, MachinePanel, NestButton, NestPanel, NestProgress, PartsPanel, ResultPanel, StepPanels, materialName, openFilePicker, useMetrics } from './Panels';
import { SheetView } from './SheetView';
import { HandHint, ItemBar, SimPlayer } from './Tools';
import { canRedo, canUndo, redo, undo } from '../history';
import { placedBox } from '../geometry';

declare const __NESTALIS_DONATE_URL__: string;
declare const __NESTALIS_CLASSIC__: boolean;
declare const __NESTALIS_REPO_URL__: string;

type Layout = 'desktop' | 'tablet' | 'phone';

function useLayout(): Layout {
  const get = (): Layout => (innerWidth >= 1100 ? 'desktop' : innerWidth >= 700 && innerHeight >= 500 ? 'tablet' : 'phone');
  const [l, setL] = useState(get);
  useEffect(() => {
    const on = () => setL(get());
    addEventListener('resize', on);
    return () => removeEventListener('resize', on);
  }, []);
  return l;
}

const STEP_LABEL: Record<Step, () => string> = {
  parts: () => t('Parts'),
  sheet: () => t('Sheet'),
  nest: () => t('Nest'),
  cut: () => t('Cutting'),
  machine: () => t('Machine'),
};
const STEP_ICON: Record<Step, (p: { size?: number }) => any> = {
  parts: IconParts,
  sheet: IconSheet,
  nest: IconNest,
  cut: IconCut,
  machine: IconMachine,
};

// ------------------------------------------------------------------------------------- header parts

function ProjectTitle({ sub }: { sub?: string }) {
  const [editing, setEditing] = useState(false);
  const saved = savedAt.value;
  const [, tick] = useState(0);
  useEffect(() => {
    const id = setInterval(() => tick((n) => n + 1), 30000);
    return () => clearInterval(id);
  }, []);
  const ago = saved ? Math.round((Date.now() - saved) / 60000) : -1;
  const status = saved ? (ago < 1 ? t('Saved in this browser') : t('Saved %1 min ago', ago)) : t('Not saved yet');
  return (
    <div class="project">
      {editing ? (
        <input
          class="project-edit"
          value={projectName.value}
          placeholder={t('Untitled job')}
          ref={(el) => el?.focus()}
          onBlur={(e) => {
            projectName.value = (e.target as HTMLInputElement).value.trim();
            setEditing(false);
          }}
          onKeyDown={(e) => e.key === 'Enter' && (e.target as HTMLInputElement).blur()}
        />
      ) : (
        <button class="project-name" onClick={() => setEditing(true)} title={t('Rename the job')}>
          {projectName.value || t('Untitled job')}
        </button>
      )}
      <span class="muted small nowrap">{sub ?? status}</span>
    </div>
  );
}

function Stepper() {
  return (
    <nav class="steps" aria-label={t('Steps of the job')}>
      {STEPS.map((s, i) => (
        <button class="step" aria-current={step.value === s ? 'step' : undefined} onClick={() => (step.value = s)}>
          <span class="step-n">{i + 1}</span>
          {STEP_LABEL[s]()}
        </button>
      ))}
    </nav>
  );
}

const IconUndo = () => (
  <svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">
    <path d="M9 14L4 9l5-5" />
    <path d="M4 9h10a6 6 0 010 12h-3" />
  </svg>
);
const IconRedo = () => (
  <svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">
    <path d="M15 14l5-5-5-5" />
    <path d="M20 9H10a6 6 0 000 12h3" />
  </svg>
);

function UndoButtons() {
  return (
    <span class="undo">
      <button class="icon-btn bordered" aria-label={t('Undo')} title={t('Undo (Ctrl+Z)')} onClick={undo} disabled={!canUndo.value}>
        <IconUndo />
      </button>
      <button class="icon-btn bordered" aria-label={t('Redo')} title={t('Redo (Ctrl+Y)')} onClick={redo} disabled={!canRedo.value}>
        <IconRedo />
      </button>
    </span>
  );
}

function Menu({ onClose }: { onClose: () => void }) {
  const info = engineInfo.value;
  const donate = typeof __NESTALIS_DONATE_URL__ === 'string' ? __NESTALIS_DONATE_URL__ : '';
  const repo = typeof __NESTALIS_REPO_URL__ === 'string' && __NESTALIS_REPO_URL__ ? __NESTALIS_REPO_URL__ : 'https://github.com/maskendo/nestalis';
  const act = (f: () => void) => () => {
    onClose();
    f();
  };
  return (
    <div class="menu-back" onClick={onClose}>
      <div class="menu" role="menu" onClick={(e) => e.stopPropagation()}>
        <button role="menuitem" onClick={act(openFilePicker)}>
          <IconUpload size={18} /> {t('Add drawings or open a job…')}
        </button>
        <button role="menuitem" onClick={act(() => openWindow({ kind: 'jobs' }))}>
          <IconJobs size={18} /> {t('My jobs')}
          {jobs.value.length > 0 && <span class="count">{jobs.value.length}</span>}
        </button>
        <button role="menuitem" onClick={act(newProject)}>
          <IconPlus size={18} /> {t('New job')}
        </button>
        <button role="menuitem" onClick={act(downloadProject)} disabled={!parts.value.length}>
          <IconDownload size={18} /> {t('Save the job as a file')}
        </button>
        <button role="menuitem" onClick={act(() => loadExample())}>
          <IconParts size={18} /> {t('Load the example')}
        </button>
        <div class="menu-sep" />
        <button role="menuitem" onClick={act(() => (palette.value = true))}>
          <IconSearch size={18} /> {t('Find anything')} <kbd>Ctrl K</kbd>
        </button>
        <button role="menuitem" class="keys-entry" onClick={act(() => openWindow({ kind: 'help' }))}>
          <IconKeys size={18} /> {t('Keyboard')}
        </button>
        <div class="menu-sep" />
        <label class="menu-lang">
          <span>{t('Look')}</span>
          <select value={themeChoice.value} onChange={(e) => (themeChoice.value = (e.target as HTMLSelectElement).value as ThemeChoice)}>
            <option value="dark">{t('Dark')}</option>
            <option value="light">{t('Light')}</option>
            <option value="auto">{t('As the device')}</option>
          </select>
        </label>
        <label class="menu-lang">
          <span>{t('Language')}</span>
          <select value={lang.value} onChange={(e) => setLang((e.target as HTMLSelectElement).value as Lang)}>
            {LANGS.map((l) => (
              <option value={l.id}>{l.name}</option>
            ))}
          </select>
        </label>
        <div class="menu-sep" />
        {__NESTALIS_CLASSIC__ && (
          <a role="menuitem" href="clasico/" onClick={onClose}>
            {t('Classic version (the desktop program in the browser)')}
          </a>
        )}
        <a role="menuitem" href={repo} target="_blank" rel="noopener">
          {t('Source code and help')}
        </a>
        <a role="menuitem" href={repo + '/issues/new/choose'} target="_blank" rel="noopener">
          {t('Report a problem or ask for something')}
        </a>
        {donate && (
          <a role="menuitem" href={donate} target="_blank" rel="noopener">
            {t('Support Nestalis')}
          </a>
        )}
        <div class="menu-foot muted small">
          Nestalis {info?.version ?? ''} · {t('Free software (MIT licence)')}
          <br />
          {info ? (info.threads > 1 ? t('Engine: %1 cores', info.threads) : t('Engine: one core')) : t('Starting the engine…')}
        </div>
      </div>
    </div>
  );
}

function ExportMenu({ onClose }: { onClose: () => void }) {
  const n = nested.value;
  const act = (f: () => void) => () => {
    onClose();
    f();
  };
  return (
    <div class="menu-back" onClick={onClose}>
      <div class="menu menu-export" role="menu" onClick={(e) => e.stopPropagation()}>
        <button role="menuitem" disabled={!n} onClick={act(() => downloadSheetDxf())}>
          <IconDownload size={18} /> {t('Sheet %1 as DXF', currentSheet.value + 1)}
        </button>
        <button role="menuitem" disabled={!n} onClick={act(() => downloadSheetSvg())}>
          <IconDownload size={18} /> {t('Sheet %1 as SVG', currentSheet.value + 1)}
        </button>
        {n && n.solution.sheets > 1 && (
          <button
            role="menuitem"
            onClick={act(downloadAllDxf)}
          >
            <IconDownload size={18} /> {t('Every sheet as DXF (.zip)')}
          </button>
        )}
        <button role="menuitem" disabled={!parts.value.length} onClick={act(downloadProject)}>
          <IconDownload size={18} /> {t('The job (to open it again)')}
        </button>
      </div>
    </div>
  );
}

// ------------------------------------------------------------------------------------- above the sheet

function SheetTabs({ phone = false }: { phone?: boolean }) {
  const n = nested.value;
  const count = n ? Math.max(1, n.solution.sheets) : 1;
  return (
    <div class={phone ? 'tabs tabs-phone' : 'tabs'} role="tablist" aria-label={t('Sheets')}>
      {Array.from({ length: count }, (_, i) => (
        <button role="tab" aria-selected={currentSheet.value === i} onClick={() => (currentSheet.value = i)}>
          {t('Sheet %1', i + 1)}
          {phone && currentSheet.value === i && n ? ' · ' + percent(sheetUse(i)) : ''}
        </button>
      ))}
    </div>
  );
}

const areas = new WeakMap<object, number>();
function partAreaOf(p: { outer: Float64Array; holes: Float64Array[] }) {
  let a = areas.get(p);
  if (a === undefined) {
    const ring = (r: Float64Array) => {
      let s = 0;
      for (let i = 0; i + 1 < r.length; i += 2) {
        const j = (i + 2) % r.length;
        s += r[i] * r[j + 1] - r[j] * r[i + 1];
      }
      return Math.abs(s) / 2;
    };
    a = ring(p.outer) - p.holes.reduce((s, h) => s + ring(h), 0);
    areas.set(p, a);
  }
  return a;
}

/** How much of a sheet the parts take: of the whole sheet, or of the length used on the last one. */
function sheetUse(i: number) {
  const n = nested.value;
  if (!n) return 0;
  if (n.solution.sheets === 1) return n.solution.density; // the same figure as the result's
  let area = 0,
    used = 0;
  for (const it of itemsOnSheet(i)) {
    const p = n.parts[it.part];
    area += partAreaOf(p);
    used = Math.max(used, placedBox(p, it).maxX);
  }
  const length = i === n.solution.sheets - 1 ? Math.min(n.sheet.width, used + n.sheet.margin) : n.sheet.width;
  return length > 0 ? area / (length * n.sheet.height) : 0;
}

function SheetInfo() {
  const n = nested.value;
  if (!n) return null;
  const items = itemsOnSheet(currentSheet.value);
  return (
    <span class="muted small nowrap">
      {items.length === 1 ? t('1 part') : t('%1 parts', num(items.length))} · {percent(sheetUse(currentSheet.value))}
    </span>
  );
}

function StatusPill() {
  const n = nested.value;
  if (running.value) return <span class="pill pill-busy">{t('Nesting…')}</span>;
  if (!n) return null;
  if (stale.value) return <span class="pill pill-warn">{t('Changes not nested yet')}</span>;
  const missing = n.solution.unplaced.length;
  if (missing) return <span class="pill pill-warn">{missing === 1 ? t('1 part does not fit') : t('%1 parts do not fit', missing)}</span>;
  return (
    <span class="pill pill-ok">
      <span class="dot" />
      {t('Every part fits')}
    </span>
  );
}

function EmptyState({ insetLeft = 0 }: { insetLeft?: number }) {
  if (nested.value) return null;
  const style = insetLeft ? { left: `calc(50% + ${insetLeft / 2}px)`, width: `min(420px, calc(100% - ${insetLeft + 32}px))` } : undefined;
  if (running.value)
    return (
      <div class="empty" style={style}>
        <NestProgress />
      </div>
    );
  return (
    <div class="empty" style={style}>
      {parts.value.length ? (
        <>
          <p class="empty-title">{t('Ready to nest')}</p>
          <p class="muted">{t('%1 parts on sheets of %2 × %3 mm.', num(parts.value.reduce((s, p) => s + p.part.copies, 0)), num(sheet.value.width), num(sheet.value.height))}</p>
          <NestButton big />
        </>
      ) : (
        <>
          <p class="empty-title">{t('Nest your parts on the sheet')}</p>
          <p class="muted">{t('Add DXF or SVG drawings, or drop them here. Everything stays on your device.')}</p>
          <div class="row middle">
            <button class="btn primary" onClick={openFilePicker}>
              <IconUpload size={18} /> {t('Add drawings')}
            </button>
            <button class="btn" onClick={() => openWindow({ kind: 'library' })}>
              {t('Library of shapes')}
            </button>
            <button class="btn ghost" onClick={() => loadExample()}>
              {t('Try the example')}
            </button>
          </div>
        </>
      )}
    </div>
  );
}

function Toast() {
  const n = notice.value;
  if (!n) return null;
  return (
    <div class={'toast toast-' + n.kind} role={n.kind === 'error' ? 'alert' : 'status'} onClick={() => (notice.value = null)}>
      {n.text}
    </div>
  );
}

function DropZone() {
  const over = useSignal(false);
  useEffect(() => {
    let depth = 0;
    const enter = (e: DragEvent) => {
      if (!e.dataTransfer?.types.includes('Files')) return;
      e.preventDefault();
      depth++;
      over.value = true;
    };
    const leave = () => {
      depth = Math.max(0, depth - 1);
      if (!depth) over.value = false;
    };
    const overF = (e: DragEvent) => e.dataTransfer?.types.includes('Files') && e.preventDefault();
    const drop = (e: DragEvent) => {
      e.preventDefault();
      depth = 0;
      over.value = false;
      if (e.dataTransfer?.files.length) addFiles([...e.dataTransfer.files]);
    };
    addEventListener('dragenter', enter);
    addEventListener('dragleave', leave);
    addEventListener('dragover', overF);
    addEventListener('drop', drop);
    return () => {
      removeEventListener('dragenter', enter);
      removeEventListener('dragleave', leave);
      removeEventListener('dragover', overF);
      removeEventListener('drop', drop);
    };
  }, []);
  return over.value ? (
    <div class="drop">
      <div>
        <IconUpload size={40} />
        <p>{t('Drop the DXF or SVG drawings to add them')}</p>
      </div>
    </div>
  ) : null;
}

// ------------------------------------------------------------------------------------- layouts

function Desktop() {
  const menu = useSignal<'' | 'main' | 'export'>('');
  return (
    <div class="app desktop">
      <header class="header">
        <div class="brand">
          <Logo />
          <span class="brand-name">Nestalis</span>
        </div>
        <ProjectTitle />
        <Stepper />
        <div class="actions">
          <UndoButtons />
          <button class="btn" onClick={() => (menu.value = 'export')} disabled={!parts.value.length}>
            {t('Export')}
          </button>
          <button class="btn primary" onClick={() => (step.value = 'machine')}>
            {t('Send to the machine')}
          </button>
          <button class="icon-btn" aria-label={t('More')} title={t('More')} onClick={() => (menu.value = 'main')}>
            <IconMore />
          </button>
        </div>
      </header>
      <div class="body">
        <aside class="left" aria-label={t('Parts')}>
          <PartsPanel />
        </aside>
        <main class="center">
          <div class="center-bar">
            <SheetTabs />
            <SheetInfo />
            <span class="grow" />
            <StatusPill />
          </div>
          <div class="stage">
            <SheetView />
            <EmptyState />
            <ItemBar />
            <SimPlayer />
            <HandHint />
          </div>
        </main>
        <aside class="right" aria-label={t('Settings')}>
          <StepPanels />
        </aside>
      </div>
      {menu.value === 'main' && <Menu onClose={() => (menu.value = '')} />}
      {menu.value === 'export' && <ExportMenu onClose={() => (menu.value = '')} />}
    </div>
  );
}

function Tablet() {
  const open = useSignal(true);
  const menu = useSignal(false);
  const go = (s: Step) => {
    if (step.value === s) open.value = !open.value;
    else {
      step.value = s;
      open.value = true;
    }
  };
  return (
    <div class="app tablet">
      <header class="header">
        <div class="brand">
          <Logo />
        </div>
        <ProjectTitle />
        <span class="grow" />
        <UndoButtons />
        <StatusPill />
        <NestButton />
        <button class="icon-btn" aria-label={t('More')} onClick={() => (menu.value = true)}>
          <IconMore />
        </button>
      </header>
      <div class="body">
        <nav class="rail" aria-label={t('Steps of the job')}>
          {STEPS.map((s) => {
            const Icon = STEP_ICON[s];
            return (
              <button aria-current={step.value === s ? 'step' : undefined} onClick={() => go(s)}>
                <span class="rail-icon">
                  <Icon size={22} />
                </span>
                {STEP_LABEL[s]()}
              </button>
            );
          })}
        </nav>
        <main class="center">
          <div class="center-bar">
            <SheetTabs />
            <SheetInfo />
          </div>
          <div class="stage">
            <SheetView insetLeft={open.value && innerWidth >= 900 ? 384 : 0} />
            <EmptyState insetLeft={open.value && innerWidth >= 900 ? 384 : 0} />
            <ItemBar />
            <SimPlayer />
            {open.value && (
              <div class="float" role="dialog" aria-label={STEP_LABEL[step.value]()}>
                <div class="float-head">
                  <b>{STEP_LABEL[step.value]()}</b>
                  <button class="icon-btn" aria-label={t('Close')} onClick={() => (open.value = false)}>
                    <IconClose size={18} />
                  </button>
                </div>
                <div class="float-body">
                  {step.value === 'parts' ? <PartsPanel /> : step.value === 'machine' ? <MachinePanel /> : <StepPanels phone />}
                  {step.value === 'sheet' && <NestPanel />}
                  {step.value !== 'nest' && step.value !== 'parts' && <ResultPanel />}
                </div>
              </div>
            )}
          </div>
        </main>
      </div>
      {menu.value && <Menu onClose={() => (menu.value = false)} />}
    </div>
  );
}

function Phone() {
  const menu = useSignal(false);
  const tune = useSignal(false);
  const m = useMetrics();
  const s = sheet.value;
  const card = step.value === 'nest';
  const cutting = step.value === 'cut' && !!nested.value;
  return (
    <div class="app phone">
      <header class="header">
        <Logo />
        <ProjectTitle sub={`${materialName(s.material)} · ${num(s.thickness, s.thickness % 1 ? 1 : 0)} mm`} />
        {canUndo.value && (
          <button class="icon-btn" aria-label={t('Undo')} onClick={undo}>
            <IconUndo />
          </button>
        )}
        <button class="icon-btn" aria-label={t('More')} onClick={() => (menu.value = true)}>
          <IconMore />
        </button>
      </header>
      {nested.value && <SheetTabs phone />}
      <div class="stage">
        <SheetView compact />
        {card && <EmptyState />}
        {card && <ItemBar />}
      </div>
      {cutting ? (
        <section class="sheet-card" aria-label={t('Cutting')}>
          <div class="handle" />
          <SimPlayer inline />
          <div class="between">
            <Metric label={t('Cutting time')} value={m.time} />
            <Metric label={t('Cost')} value={m.cost} />
            <button class="icon-btn square" aria-label={t('Cutting settings')} onClick={() => (tune.value = true)}>
              <IconTune />
            </button>
          </div>
        </section>
      ) : card ? (
        <section class="sheet-card" aria-label={t('Nest')}>
          <div class="handle" />
          <div class="between">
            <Metric label={t('Material used')} value={m.usage} />
            <Metric label={t('Sheets')} value={m.sheets} />
            <Metric label={t('Cutting')} value={m.time} />
          </div>
          <NestProgress />
          <div class="row">
            <button class="icon-btn square" aria-label={t('Nesting settings')} onClick={() => (tune.value = true)}>
              <IconTune />
            </button>
            <NestButton big />
          </div>
          <StatusPill />
        </section>
      ) : (
        <section class="sheet-panel" aria-label={STEP_LABEL[step.value]()}>
          <StepPanels phone />
          {(step.value === 'parts' || step.value === 'sheet') && parts.value.length > 0 && (
            <div class="phone-next">
              <NestButton big />
            </div>
          )}
        </section>
      )}
      <nav class="tabbar" aria-label={t('Steps of the job')}>
        {STEPS.map((st) => {
          const Icon = STEP_ICON[st];
          return (
            <button aria-current={step.value === st ? 'page' : undefined} onClick={() => (step.value = st)}>
              <span class="tab-icon">
                <Icon size={22} />
              </span>
              {STEP_LABEL[st]()}
            </button>
          );
        })}
      </nav>
      {tune.value && (
        <div class="menu-back" onClick={() => (tune.value = false)}>
          <div class="bottom-sheet" role="dialog" aria-label={cutting ? t('Cutting settings') : t('Nesting settings')} onClick={(e) => e.stopPropagation()}>
            <div class="float-head">
              <b>{cutting ? t('Cutting settings') : t('Nesting settings')}</b>
              <button class="icon-btn" aria-label={t('Close')} onClick={() => (tune.value = false)}>
                <IconClose size={18} />
              </button>
            </div>
            {cutting ? <CutPanel /> : <NestPanel />}
            <ResultPanel />
          </div>
        </div>
      )}
      {menu.value && <Menu onClose={() => (menu.value = false)} />}
    </div>
  );
}

function Metric({ label, value }: { label: string; value: string }) {
  return (
    <div class="metric metric-plain">
      <div class="muted small">{label}</div>
      <div class="metric-value">{value}</div>
    </div>
  );
}

function Windows() {
  const w = dialog.value;
  switch (w?.kind) {
    case 'library':
      return <LibraryDialog />;
    case 'text':
      return <TextDialog />;
    case 'image':
      return <ImageDialog file={w.file} />;
    case 'editor':
      return <PartEditor key={w.key ?? 'new'} partKey={w.key} />;
    case 'jobs':
      return <JobsDialog />;
    case 'zones':
      return <ZonesDialog />;
    case 'stock':
      return <StockDialog />;
    case 'compare':
      return <CompareDialog />;
    case 'tables':
      return <TablesDialog />;
    case 'post':
      return <PostDialog />;
    case 'check':
      return <CheckDialog />;
    case 'help':
      return <HelpDialog />;
    default:
      return null;
  }
}

export function App() {
  const layout = useLayout();
  useEffect(() => {
    document.body.dataset.layout = layout;
    // On a phone the job starts with its parts; on a bigger screen they are always in view.
    if (layout === 'phone' && !parts.value.length) step.value = 'parts';
  }, [layout]);
  void lang.value; // the words change with the language
  useEffect(() => {
    const k = (e: KeyboardEvent) => {
      if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'k') {
        e.preventDefault();
        palette.value = !palette.value;
        return;
      }
      if (dialog.value || palette.value) return; // the window has its own keys
      if ((e.ctrlKey || e.metaKey) && e.key === 'Enter') {
        e.preventDefault();
        startNesting();
      }
      if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'o') {
        e.preventDefault();
        openFilePicker();
      }
      if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 's') {
        e.preventDefault();
        downloadProject();
      }
      // Undo and redo, except while typing in a field (the field has its own).
      const typing = (e.target as HTMLElement)?.closest?.('input:not([type=checkbox]):not([type=range]), select, textarea');
      if (!typing && (e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'z') {
        e.preventDefault();
        if (e.shiftKey) redo();
        else undo();
      }
      if (!typing && (e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'y') {
        e.preventDefault();
        redo();
      }
      if (typing || e.ctrlKey || e.metaKey || e.altKey) return;
      if (/^[1-5]$/.test(e.key)) step.value = STEPS[Number(e.key) - 1];
      const key = e.key.toLowerCase();
      if (key === 'n') viewOptions.value = { ...viewOptions.value, names: !viewOptions.value.names };
      if (key === 'm') viewOptions.value = { ...viewOptions.value, measure: !viewOptions.value.measure };
      if (e.key === '?') openWindow({ kind: 'help' });
      if (e.key === 'PageDown' || e.key === 'PageUp') {
        e.preventDefault();
        const last = (nested.value?.solution.sheets ?? 1) - 1;
        currentSheet.value = Math.max(0, Math.min(last, currentSheet.value + (e.key === 'PageDown' ? 1 : -1)));
      }
    };
    addEventListener('keydown', k);
    return () => removeEventListener('keydown', k);
  }, []);
  return (
    <>
      {layout === 'desktop' ? <Desktop /> : layout === 'tablet' ? <Tablet /> : <Phone />}
      <Windows />
      {palette.value && <Palette />}
      <Toast />
      <DropZone />
    </>
  );
}
