// The page's side of the engine: requests as promises. Nesting can be stopped at any moment: the
// worker is stopped and the best layout it had found so far is kept.
import type { CutRequest, CutResult, EngineInfo, ImportResult, NestEvent, NestRequest, Solution } from './types';

type Pending = { resolve: (v: any) => void; reject: (e: Error) => void; onEvent?: (e: NestEvent) => void };

export class EngineClient {
  private worker!: Worker;
  private next = 1;
  private pending = new Map<number, Pending>();
  private nesting: { id: number; best: Solution | null } | null = null;
  private oneCore = false;
  info: Promise<EngineInfo>;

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
}

export const engine = new EngineClient();
