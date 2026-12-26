// What the browser keeps. The jobs and the parts of one's library (they can be big) in IndexedDB;
// the settings (machines, tables, stock…) in localStorage, shared by every job.
const DB = 'nestalis-web';
const STORE = 'projects';

function open(): Promise<IDBDatabase> {
  return new Promise((resolve, reject) => {
    const r = indexedDB.open(DB, 1);
    r.onupgradeneeded = () => r.result.createObjectStore(STORE);
    r.onsuccess = () => resolve(r.result);
    r.onerror = () => reject(r.error);
  });
}

async function run<T>(mode: IDBTransactionMode, f: (s: IDBObjectStore) => IDBRequest | void): Promise<T> {
  const db = await open();
  try {
    return await new Promise<T>((resolve, reject) => {
      const tx = db.transaction(STORE, mode);
      const r = f(tx.objectStore(STORE));
      tx.oncomplete = () => resolve(r ? (r.result as T) : (undefined as T));
      tx.onerror = () => reject(tx.error);
      tx.onabort = () => reject(tx.error);
    });
  } finally {
    db.close();
  }
}

export const put = (key: string, value: unknown) => run<void>('readwrite', (s) => void s.put(value, key));
export const get = <T>(key: string) => run<T | undefined>('readonly', (s) => s.get(key));
export const remove = (key: string) => run<void>('readwrite', (s) => void s.delete(key));

export const saveProject = (data: unknown) => put('current', data);
export const loadProject = () => get<any>('current');

export function readSetting<T>(key: string, fallback: T): T {
  try {
    const s = localStorage.getItem('nestalis-' + key);
    return s ? (JSON.parse(s) as T) : fallback;
  } catch {
    return fallback;
  }
}

export function writeSetting(key: string, value: unknown) {
  try {
    localStorage.setItem('nestalis-' + key, JSON.stringify(value));
  } catch {
    /* storage may be off or full */
  }
}
