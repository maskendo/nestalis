// The engine's own thread: the page never waits for it. It loads the engine with threads when the
// page is cross-origin isolated (every core nests), else the one without.
/// <reference lib="webworker" />

type Engine = {
  version(): string;
  postprocessors(): unknown[];
  importFile(name: string, bytes: Uint8Array): unknown;
  nest(request: unknown, callback: (kind: string, data: unknown) => void): unknown;
  cut(request: unknown): unknown;
  cutPaths(request: unknown): unknown;
  sheetDxf(request: unknown): string;
  sheetPlan(request: unknown): unknown;
  layoutReset(request: unknown): unknown;
  layoutState(): unknown;
  layoutMove(index: number, x: number, y: number, rot: number, sheet: number): unknown;
  layoutAdd(part: number, rot: number): unknown;
  layoutRemove(index: number): unknown;
  layoutFill(part: number, sheet: number, rotations: number[], limit: number): unknown;
};

declare const __NESTALIS_BUILD__: string;
const scope = self as unknown as DedicatedWorkerGlobalScope;
let threads = 1;

async function load(): Promise<Engine> {
  // The page says where the engine is and whether to use one core only (the worker's name).
  const options = JSON.parse(scope.name || '{}') as { base?: string; oneCore?: boolean };
  const base = options.base ?? new URL('../engine/', scope.location.href).href;
  const wantThreads = scope.crossOriginIsolated && typeof SharedArrayBuffer !== 'undefined' && !options.oneCore;
  const v = '?v=' + __NESTALIS_BUILD__;
  const tryLoad = async (file: string) => {
    const mod = await import(/* @vite-ignore */ base + file + v);
    return (await mod.default({ locateFile: (p: string) => base + p + v })) as Engine;
  };
  if (wantThreads) {
    try {
      const e = await tryLoad('nestalis-engine-mt.js');
      threads = Math.max(1, navigator.hardwareConcurrency || 1);
      return e;
    } catch (err) {
      console.warn('Nestalis: the engine with threads did not start, using one core', err);
    }
  }
  threads = 1;
  return tryLoad('nestalis-engine.js');
}

const engine = load();

scope.onmessage = async (e: MessageEvent) => {
  const { id, type, payload } = e.data as { id: number; type: string; payload: any };
  try {
    const E = await engine;
    let result: unknown;
    switch (type) {
      case 'info':
        result = { version: E.version(), threads, posts: E.postprocessors() };
        break;
      case 'import':
        result = E.importFile(payload.name, new Uint8Array(payload.bytes));
        break;
      case 'nest':
        result = E.nest({ ...payload, threads: threads > 1 ? threads : 1 }, (kind, data) => {
          scope.postMessage({ id, event: kind, data });
        });
        break;
      case 'cut':
        result = E.cut(payload);
        break;
      case 'cutPaths':
        result = E.cutPaths(payload);
        break;
      case 'dxf':
        result = E.sheetDxf(payload);
        break;
      case 'call': {
        const f = (E as unknown as Record<string, (arg?: unknown) => unknown>)[payload.name];
        result = payload.arg === null ? f() : f(payload.arg);
        break;
      }
      case 'plan':
        result = E.sheetPlan(payload);
        break;
      case 'layoutReset':
        result = E.layoutReset(payload);
        break;
      case 'layoutMove':
        result = E.layoutMove(payload.index, payload.x, payload.y, payload.rot, payload.sheet);
        break;
      case 'layoutAdd':
        result = E.layoutAdd(payload.part, payload.rot);
        break;
      case 'layoutRemove':
        result = E.layoutRemove(payload.index);
        break;
      case 'layoutFill':
        result = E.layoutFill(payload.part, payload.sheet, payload.rotations, payload.limit);
        break;
      default:
        throw new Error('unknown request ' + type);
    }
    scope.postMessage({ id, ok: true, result });
  } catch (err) {
    scope.postMessage({ id, ok: false, error: String((err as Error)?.message ?? err) });
  }
};
