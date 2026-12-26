// A .zip with the files as they are (no compression): enough to hand several programs at once.
const table = Uint32Array.from({ length: 256 }, (_, n) => {
  let c = n;
  for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
  return c >>> 0;
});
function crc32(data: Uint8Array) {
  let c = 0xffffffff;
  for (const b of data) c = table[(c ^ b) & 255] ^ (c >>> 8);
  return (c ^ 0xffffffff) >>> 0;
}

export function zip(files: { name: string; text: string }[]): Blob {
  const enc = new TextEncoder();
  const now = new Date();
  const time = (now.getHours() << 11) | (now.getMinutes() << 5) | (now.getSeconds() >> 1);
  const date = ((now.getFullYear() - 1980) << 9) | ((now.getMonth() + 1) << 5) | now.getDate();
  const body: Uint8Array<ArrayBuffer>[] = [];
  const dir: Uint8Array<ArrayBuffer>[] = [];
  let offset = 0;
  const words = (list: [number, 2 | 4][]) => {
    const v = new DataView(new ArrayBuffer(list.reduce((s, [, n]) => s + n, 0)));
    let at = 0;
    for (const [value, n] of list) {
      if (n === 2) v.setUint16(at, value, true);
      else v.setUint32(at, value, true);
      at += n;
    }
    return new Uint8Array(v.buffer);
  };
  for (const f of files) {
    const name = enc.encode(f.name),
      data = enc.encode(f.text),
      crc = crc32(data);
    const common: [number, 2 | 4][] = [[20, 2], [0x0800, 2], [0, 2], [time, 2], [date, 2], [crc, 4], [data.length, 4], [data.length, 4], [name.length, 2], [0, 2]];
    const head = words([[0x04034b50, 4], ...common]);
    body.push(head, name, data);
    dir.push(words([[0x02014b50, 4], [20, 2], ...common, [0, 2], [0, 2], [0, 2], [0, 4], [offset, 4]]), name);
    offset += head.length + name.length + data.length;
  }
  const size = dir.reduce((s, d) => s + d.length, 0);
  return new Blob([...body, ...dir, words([[0x06054b50, 4], [0, 2], [0, 2], [files.length, 2], [files.length, 2], [size, 4], [offset, 4], [0, 2]])], { type: 'application/zip' });
}
