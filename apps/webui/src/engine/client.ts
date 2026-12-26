// The page's side of the engine: requests as promises. Nesting can be stopped at any moment: the
// worker is stopped and the best layout it had found so far is kept.
import type { CutTable, EnginePart, PartIssue, TableMatch, Traced } from './types';
import type { CutRequest, CutResult, EngineInfo, ImportResult, LayoutState, NestEvent, NestRequest, SheetPlan, Solution } from './types';

type Pending = { resolve: (v: any) => void; reject: (e: Error) => void; onEvent?: (e: NestEvent) => void };

export class EngineClient {
  private worker!: Worker;
  private next = 1;
  private pending = new Map<number, Pending>();
  private nesting: { id: number; best: Solution | null } | null = null;
  private oneCore = false;
  info: Promise<EngineInfo>;
  /** Goes up each time the worker starts again (its layout by hand is then gone). */
  generation = 0;

  constructor() {
    try {
      this.oneCore = sessionStorage.getItem('nestalis-one-core') === '1' || new URLSearchParams(location.search).get('threads') === '0';
    } catch {
      /* storage may be off */
    }
    this.start();
    this.info = this.request<EngineInfo>('info', {});
  }

  private start() {
    this.generation++;
    const base = new URL('engine/', document.baseURI).href;
    this.worker = new Worker(new URL('./worker.ts', import.meta.url), {
      type: 'module',
      name: JSON.stringify({ base, oneCore: this.oneCore }),
    });
    this.worker.onmessage = (e) => this.receive(e.data);
    this.worker.onerror = (e) => {
      const error = new Error(e.message || 'engine error');
      for (const p of this.pending.values()) p.reject(error);
      this.pending.clear();
    };
  }

  private receive(msg: any) {
    const p = this.pending.get(msg.id);
    if (!p) return;
    if (msg.event) {
      const ev: NestEvent =
        msg.event === 'improved'
          ? { kind: 'improved', solution: msg.data }
          : msg.event === 'progress'
            ? { kind: 'progress', done: msg.data.done, total: msg.data.total }
            : { kind: 'generation', generation: msg.data.generation, total: msg.data.total };
      if (ev.kind === 'improved' && this.nesting && this.nesting.id === msg.id) this.nesting.best = ev.solution;
      p.onEvent?.(ev);
      return;
    }
    this.pending.delete(msg.id);
    if (this.nesting?.id === msg.id) this.nesting = null;
    if (msg.ok) p.resolve(msg.result);
    else p.reject(new Error(msg.error));
  }

  private request<T>(type: string, payload: unknown, onEvent?: (e: NestEvent) => void, transfer: Transferable[] = []): Promise<T> {
    const id = this.next++;
    return new Promise<T>((resolve, reject) => {
      this.pending.set(id, { resolve, reject, onEvent });
      this.worker.postMessage({ id, type, payload }, transfer);
      if (type === 'nest') this.nesting = { id, best: null };
    });
  }

  importFile(name: string, bytes: ArrayBuffer): Promise<ImportResult> {
    return this.request('import', { name, bytes }, undefined, [bytes]);
  }

  nest(req: NestRequest, onEvent: (e: NestEvent) => void): Promise<Solution> {
    return this.request('nest', req, onEvent);
  }

  /** Stops the nesting now; its promise gets the best layout found so far (or null). */
  stop() {
    if (!this.nesting) return;
    const { id, best } = this.nesting;
    const p = this.pending.get(id);
    this.worker.terminate();
    const error = new Error('stopped');
    for (const [key, other] of this.pending) if (key !== id) other.reject(error);
    this.pending.clear();
    this.nesting = null;
    this.start();
    if (p) p.resolve(best ? { ...best, cancelled: true } : null);
  }

  cut(req: CutRequest): Promise<CutResult> {
    return this.request('cut', req);
  }

  cutPaths(req: CutRequest): Promise<Float64Array[]> {
    return this.request('cutPaths', req);
  }

  sheetDxf(req: CutRequest): Promise<string> {
    return this.request('dxf', req);
  }

  sheetPlan(req: CutRequest): Promise<SheetPlan> {
    return this.request('plan', req);
  }

  /** Any of the engine's functions by its name, with one argument. */
  private call<T>(name: string, arg: unknown = null): Promise<T> {
    return this.request('call', { name, arg });
  }
  postDefinition = (id: string) => this.call<Record<string, unknown>>('postDefinition', id);
  cutTables = () => this.call<CutTable[]>('cutTables');
  cutSetting = (table: CutTable, material: string, thickness: number) => this.call<TableMatch>('cutSetting', { table, material, thickness });
  tableFromCsv = (csv: string) => this.call<{ ok: boolean; error: string; table: CutTable }>('tableFromCsv', csv);
  tableToCsv = (table: CutTable) => this.call<string>('tableToCsv', table);
  checkParts = (req: { parts: EnginePart[]; sheet: { width: number; height: number }; margin: number; thickness: number; kerf: number; rotations: number[] }) =>
    this.call<PartIssue[][]>('checkParts', req);
  regions = (req: { rings: Float64Array[]; nonZero?: boolean; simplify?: number; minArea?: number }) => this.call<EnginePart[]>('regions', req);
  traceImage = (req: { mask: Uint8Array; width: number; height: number; mmPerPixel: number; smooth: number; name: string }) => this.call<Traced>('traceImage', req);

  layoutReset(req: { parts: unknown[]; sheet: unknown; spacing: number; margin: number; items: unknown[]; sheets: number }): Promise<LayoutState> {
    return this.request('layoutReset', req);
  }

  layoutMove(index: number, x: number, y: number, rot: number, sheet: number): Promise<LayoutState> {
    return this.request('layoutMove', { index, x, y, rot, sheet });
  }

  layoutAdd(part: number, rot: number): Promise<LayoutState> {
    return this.request('layoutAdd', { part, rot });
  }

  layoutRemove(index: number): Promise<LayoutState> {
    return this.request('layoutRemove', { index });
  }

  layoutFill(part: number, sheet: number, rotations: number[], limit: number): Promise<LayoutState> {
    return this.request('layoutFill', { part, sheet, rotations, limit });
  }
}

export const engine = new EngineClient();
