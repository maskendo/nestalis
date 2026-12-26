// The windows that make parts: the library of shapes, a text and a picture.
import { useSignal } from '@preact/signals';
import type { Font } from 'opentype.js';
import { useEffect, useMemo, useRef, useState } from 'preact/hooks';
import { engine } from '../engine/client';
import type { EnginePart, Traced } from '../engine/types';
import { partArea, ringBox, svgPath } from '../geometry';
import { num, size, t } from '../i18n';
import { forgetPart, myParts } from '../jobs';
import { GROUPS, SHAPES, type Shape } from '../shapes';
import { addParts, say } from '../state';
import { readSetting, writeSetting } from '../store';
import { FONTS, loadFont, textParts, type TextResult } from '../text';
import { closeWindow } from './dialogs';
import { Check, Chips, Dialog, NumberField, PartPicture, SelectField, Stepper, TextField, pickFile } from './fields';
import { IconChevron, IconSearch, IconTrash, IconUpload } from './icons';

const plain = (s: string) => s.normalize('NFD').replace(/[\u0300-\u036f]/g, '').toLowerCase();

/** The parts as they will be cut, as big as they fit, with the size of the whole. */
function Preview({ parts, dims, image, imageBox }: { parts: EnginePart[]; dims?: string; image?: string; imageBox?: { w: number; h: number } }) {
  let box = imageBox ? { minX: 0, minY: 0, maxX: imageBox.w, maxY: imageBox.h } : undefined;
  if (!box) for (const p of parts) box = ringBox(p.outer, box);
  if (!box) return <div class="preview preview-empty" />;
  const w = box.maxX - box.minX,
    h = box.maxY - box.minY,
    pad = Math.max(w, h) * 0.05;
  const d = parts.map((p) => {
    const s = svgPath(p);
    const b = ringBox(p.outer);
    return <path d={s.d} transform={`translate(${b.minX} ${b.minY})`} fill-rule="evenodd" vector-effect="non-scaling-stroke" />;
  });
  return (
    <div class="preview">
      <svg viewBox={`${box.minX - pad} ${box.minY - pad} ${w + pad * 2} ${h + pad * 2}`} class="pic pic-0" role="img" aria-label={t('Preview')}>
        {image && imageBox && <image href={image} x="0" y="0" width={imageBox.w} height={imageBox.h} opacity="0.35" preserveAspectRatio="none" />}
        {d}
      </svg>
      {dims && <span class="preview-size">{dims}</span>}
    </div>
  );
}

// ------------------------------------------------------------------------------------- library

interface Last {
  shape: string;
  values: Record<string, number[]>;
}

export function LibraryDialog() {
  const last = useMemo(() => readSetting<Last>('library', { shape: 'flange', values: {} }), []);
  const query = useSignal('');
  const group = useSignal('');
  const [shapeId, setShape] = useState(SHAPES.some((s) => s.id === last.shape) ? last.shape : 'flange');
  const [mine, setMine] = useState<string | null>(null);
  const [values, setValues] = useState(last.values);
  const [copies, setCopies] = useState(1);
  const [name, setName] = useState('');
  // On a phone: first the shapes, then the measures of the one chosen.
  const [open, setOpen] = useState(false);
  const shape = SHAPES.find((s) => s.id === shapeId)!;
  const v = values[shape.id] ?? shape.params.map((p) => p.value);
  const own = mine !== null ? myParts.value.find((p) => p.id === mine) : undefined;
  const words = plain(query.value).split(/\s+/).filter(Boolean);
  const found = SHAPES.filter((s) => (!group.value || s.group === group.value) && words.every((w) => plain(`${t(s.name)} ${t(s.description)} ${t(s.group)} ${s.name}`).includes(w)));
  const error = own ? '' : shape.check(v);
  const built = useMemo(() => {
    if (own || error) return null;
    const o = shape.build(v);
    return { id: '', copies: 1, ...o } as EnginePart;
  }, [shape, v, error, own]);
  const shown = own ?? built;
  const auto = own ? own.id : shape.part(v);
  const pick = (s: Shape) => {
    setMine(null);
    setShape(s.id);
    setName('');
    setOpen(true);
  };
  const add = (keepOpen: boolean) => {
    if (!shown) return;
    writeSetting('library', { shape: shape.id, values });
    addParts([{ ...shown, id: name.trim() || auto, copies }]);
    if (!keepOpen) closeWindow();
  };
  const b = shown ? ringBox(shown.outer) : null;
  return (
    <Dialog
      title={t('Parts library')}
      onClose={closeWindow}
      size="large"
      class={'library' + (open ? ' library-open' : '')}
      footer={
        <>
          <span class="grow dialog-note">
            <Stepper value={copies} min={1} onChange={(n) => setCopies(Math.max(1, n))} label={t('Copies')} />
          </span>
          <button type="button" class="btn" disabled={!shown} onClick={() => add(true)}>
            {t('Add and go on')}
          </button>
          <button type="button" class="btn primary" disabled={!shown} onClick={() => add(false)}>
            {t('Add')}
          </button>
        </>
      }
    >
      <div class="library-list">
        <label class="search">
          <IconSearch size={16} />
          <input placeholder={t('Search (flange, holes, wheel…)')} aria-label={t('Search')} value={query.value} onInput={(e) => (query.value = (e.target as HTMLInputElement).value)} />
        </label>
        <div class="filters" role="radiogroup" aria-label={t('Groups')}>
          {['', ...GROUPS].map((g) => (
            <button type="button" role="radio" aria-checked={group.value === g} onClick={() => (group.value = g)}>
              {g ? t(g) : t('All')}
            </button>
          ))}
        </div>
        <div class="shape-scroll">
          {!group.value && myParts.value.length > 0 && !words.length && (
            <>
              <h3 class="shape-group">{t('My parts')}</h3>
              <div class="shape-grid">
                {myParts.value.map((p) => (
                  <button
                    type="button"
                    class="shape"
                    aria-pressed={mine === p.id}
                    onClick={() => {
                      setMine(p.id);
                      setName('');
                      setOpen(true);
                    }}
                    title={p.id}
                  >
                    <PartPicture part={p} size={52} color={2} />
                    <span>{p.id}</span>
                  </button>
                ))}
              </div>
            </>
          )}
          {GROUPS.filter((g) => found.some((s) => s.group === g)).map((g) => (
            <>
              <h3 class="shape-group">{t(g)}</h3>
              <div class="shape-grid">
                {found
                  .filter((s) => s.group === g)
                  .map((s) => (
                    <button type="button" class="shape" aria-pressed={mine === null && s.id === shape.id} onClick={() => pick(s)} title={t(s.description)}>
                      <PartPicture part={sample(s)} size={52} />
                      <span>{t(s.name)}</span>
                    </button>
                  ))}
              </div>
            </>
          ))}
          {!found.length && <p class="muted tcenter">{t('No shape has all of those words.')}</p>}
        </div>
      </div>
      <div class="library-shape">
        <button type="button" class="btn small-btn library-back" onClick={() => setOpen(false)}>
          <IconChevron size={16} style={{ transform: 'rotate(180deg)' }} /> {t('All the shapes')}
        </button>
        <div>
          <h3 class="shape-title">{own ? own.id : t(shape.name)}</h3>
          <p class="muted small shape-about">{own ? t('Your part: as you saved it') : t(shape.description)}</p>
        </div>
        {shown ? <Preview parts={[shown]} dims={b ? `${size(b.maxX - b.minX, 1)} × ${size(b.maxY - b.minY, 1)} mm · ${t('%1 cm²', num(partArea(shown) / 100, 1))}` : ''} /> : <div class="preview preview-bad">{error}</div>}
        {own ? (
          <button type="button" class="btn small-btn danger-btn" onClick={() => (forgetPart(own.id), setMine(null))}>
            <IconTrash size={16} /> {t('Remove from my library')}
          </button>
        ) : (
          <div class="form-grid">
            {shape.params.map((p, i) => (
              <NumberField
                key={shape.id + i}
                label={t(p.name)}
                unit={p.unit}
                value={v[i]}
                min={p.min}
                max={p.max}
                onChange={(x) => setValues({ ...values, [shape.id]: v.map((y, k) => (k === i ? (p.unit ? x : Math.round(x)) : y)) })}
              />
            ))}
          </div>
        )}
        <TextField label={t('Name')} value={name} placeholder={auto} onInput={setName} />
      </div>
    </Dialog>
  );
}

const samples = new Map<string, { outer: Float64Array; holes: Float64Array[] }>();
function sample(s: Shape) {
  let o = samples.get(s.id);
  if (!o) samples.set(s.id, (o = s.build(s.params.map((p) => p.value))));
  return o;
}

// ------------------------------------------------------------------------------------- text

let ownFont: { name: string; data: ArrayBuffer } | null = null;

export function TextDialog() {
  const [text, setText] = useState(readSetting('text', 'NESTALIS'));
  const [plate, setPlate] = useState(false);
  // A font for each: a stencil one keeps the middles of the letters in a plate; loose letters
  // come out whole with any other.
  const [fonts, setFonts] = useState(readSetting('text-fonts', { letters: 'Inter-Bold', plate: 'SairaStencilOne' }));
  const mode = plate ? 'plate' : 'letters';
  const fontId = fonts[mode];
  const setFontId = (id: string) => setFonts((f) => ({ ...f, [mode]: id }));
  const [height, setHeight] = useState(60);
  const [border, setBorder] = useState(20);
  const [radius, setRadius] = useState(5);
  const [spacing, setSpacing] = useState(0);
  const [sets, setSets] = useState(1);
  const [font, setFont] = useState<Font | null>(null);
  const [result, setResult] = useState<TextResult | null>(null);
  useEffect(() => {
    let live = true;
    if (fontId === 'own' && !ownFont) {
      setFontId('Inter-Bold');
      return;
    }
    loadFont(fontId, fontId === 'own' ? ownFont!.data.slice(0) : undefined)
      .then((f) => live && setFont(f))
      .catch(() => {
        say(t('That font could not be read.'), 'error');
        setFontId('Inter');
      });
    return () => {
      live = false;
    };
  }, [fontId, ownFont?.name]);
  useEffect(() => {
    if (!font) return;
    let live = true;
    const id = setTimeout(() => {
      textParts({ text, font, height, plate, border, radius, spacing })
        .then((r) => live && setResult(r))
        .catch(() => {});
    }, 80);
    return () => {
      live = false;
      clearTimeout(id);
    };
  }, [font, text, height, plate, border, radius, spacing]);
  const letters = result?.parts.reduce((s, p) => s + p.copies, 0) ?? 0;
  const add = () => {
    if (!result?.parts.length) return;
    writeSetting('text', text);
    if (fontId !== 'own') writeSetting('text-fonts', fonts);
    addParts(result.parts.map((p) => ({ ...p, copies: p.copies * sets })));
    closeWindow();
  };
  return (
    <Dialog
      title={t('Text to parts')}
      onClose={closeWindow}
      size="large"
      class="maker"
      footer={
        <>
          <span class="grow dialog-note muted small">{result?.parts.length ? (plate ? t('One plate with the text cut through it') : t('%1 parts, %2 different', letters * sets, result.parts.length)) : ''}</span>
          <button type="button" class="btn primary" onClick={add} disabled={!result?.parts.length}>
            {t('Add')}
          </button>
        </>
      }
    >
      <div class="maker-view">
        {result ? <Preview parts={result.shown} dims={result.width ? `${num(result.width)} × ${num(result.height)} mm` : ''} /> : <div class="preview preview-empty" />}
        {plate && !!result?.dropped && (
          <p class="note note-warn small">{t('The middles of %1 letters (o, a, 8…) will fall out. A stencil font keeps them.', result.dropped)}</p>
        )}
      </div>
      <div class="maker-form">
        <TextField label={t('Text')} value={text} onInput={setText} />
        <Chips
          label={t('What to make')}
          value={plate ? 'plate' : 'letters'}
          onChange={(x) => setPlate(x === 'plate')}
          options={[
            { id: 'letters', label: t('Loose letters') },
            { id: 'plate', label: t('Plate cut through') },
          ]}
        />
        <SelectField
          label={t('Font')}
          value={fontId}
          onChange={(id) => {
            if (id !== 'pick') return setFontId(id);
            pickFile('.ttf,.otf,.woff').then(async ([f]) => {
              if (!f) return;
              ownFont = { name: f.name, data: await f.arrayBuffer() };
              setFont(null);
              setFontId('own');
            });
          }}
          options={[
            ...FONTS.map((f) => ({ value: f.id, label: f.name + (f.stencil ? ' · ' + t('stencil') : '') })),
            ...(ownFont ? [{ value: 'own', label: ownFont.name }] : []),
            { value: 'pick', label: t('A font of yours (TTF, OTF)…') },
          ]}
        />
        <div class="form-grid">
          <NumberField label={t('Height of the capitals')} unit="mm" value={height} min={2} max={3000} onChange={setHeight} />
          <NumberField label={t('Space between letters')} unit="mm" value={spacing} min={-50} max={500} onChange={setSpacing} />
          {plate && <NumberField label={t('Border')} unit="mm" value={border} min={0} max={1000} onChange={setBorder} />}
          {plate && <NumberField label={t('Corner radius')} unit="mm" value={radius} min={0} max={1000} onChange={setRadius} />}
          <NumberField label={t('Sets')} value={sets} min={1} max={9999} onChange={(x) => setSets(Math.round(x))} />
        </div>
      </div>
    </Dialog>
  );
}

// ------------------------------------------------------------------------------------- picture

interface Picture {
  name: string;
  url: string;
  data: ImageData;
  alpha: boolean;
}

async function readPicture(file: File): Promise<Picture> {
  const bitmap = await createImageBitmap(file);
  // At most 900 pixels a side: plenty for cutting, quick to trace.
  const k = Math.min(1, 900 / Math.max(bitmap.width, bitmap.height));
  const c = document.createElement('canvas');
  c.width = Math.max(1, Math.round(bitmap.width * k));
  c.height = Math.max(1, Math.round(bitmap.height * k));
  const ctx = c.getContext('2d', { willReadFrequently: true })!;
  ctx.drawImage(bitmap, 0, 0, c.width, c.height);
  bitmap.close();
  const data = ctx.getImageData(0, 0, c.width, c.height);
  let alpha = false;
  for (let i = 3; i < data.data.length && !alpha; i += 4) alpha = data.data[i] < 128;
  return { name: file.name.replace(/\.[^.]+$/, ''), url: c.toDataURL(), data, alpha };
}

export function ImageDialog({ file }: { file?: File }) {
  const [pic, setPic] = useState<Picture | null>(null);
  const [width, setWidth] = useState(200);
  const [threshold, setThreshold] = useState(128);
  const [smooth, setSmooth] = useState(10);
  const [invert, setInvert] = useState(false);
  const [copies, setCopies] = useState(1);
  const [traced, setTraced] = useState<Traced | null>(null);
  const load = (f?: File) => {
    if (f)
      readPicture(f)
        .then(setPic)
        .catch(() => say(t('Could not read the image'), 'error'));
  };
  const first = useRef(false);
  useEffect(() => {
    if (!first.current) load(file);
    first.current = true;
  }, []);
  useEffect(() => {
    if (!pic) return;
    let live = true;
    const id = setTimeout(() => {
      const { width: w, height: h, data } = pic.data;
      const mask = new Uint8Array(w * h);
      for (let i = 0; i < mask.length; i++) {
        const a = data[i * 4 + 3];
        const grey = (data[i * 4] * 11 + data[i * 4 + 1] * 16 + data[i * 4 + 2] * 5) / 32;
        const on = pic.alpha && a < 128 ? invert : grey < threshold !== invert;
        mask[i] = on ? 1 : 0;
      }
      engine
        .traceImage({ mask, width: w, height: h, mmPerPixel: width / w, smooth, name: pic.name })
        .then((r) => live && setTraced(r))
        .catch(() => {});
    }, 120);
    return () => {
      live = false;
      clearTimeout(id);
    };
  }, [pic, width, threshold, smooth, invert]);
  const h = pic ? (width * pic.data.height) / pic.data.width : 0;
  const holes = traced?.placed.reduce((s, p) => s + p.holes.length, 0) ?? 0;
  return (
    <Dialog
      title={t('Image to part')}
      onClose={closeWindow}
      size="large"
      class="maker"
      footer={
        <>
          <span class="grow dialog-note muted small">
            {pic && traced ? (traced.parts.length ? [traced.placed.length === 1 ? t('1 part') : t('%1 parts', traced.placed.length), holes === 1 ? t('1 hole') : t('%1 holes', holes)].join(' · ') : t('No outline was found: try another threshold or “Invert”.')) : ''}
          </span>
          <button
            type="button"
            class="btn primary"
            disabled={!traced?.parts.length}
            onClick={() => {
              addParts(traced!.parts.map((p) => ({ ...p, copies: p.copies * copies })));
              closeWindow();
            }}
          >
            {t('Add')}
          </button>
        </>
      }
    >
      <div class="maker-view">
        {pic && traced ? (
          <Preview parts={traced.placed} image={pic.url} imageBox={{ w: width, h }} dims={`${num(width)} × ${num(h)} mm`} />
        ) : (
          <button
            type="button"
            class="picker"
            onClick={() => pickFile('image/*').then(([f]) => load(f))}
            onDragOver={(e) => e.preventDefault()}
            onDrop={(e) => {
              e.preventDefault();
              e.stopPropagation();
              load(e.dataTransfer?.files[0]);
            }}
          >
            <IconUpload size={32} />
            <b>{t('Choose a picture')}</b>
            <span class="muted small">{t('A logo, a drawing or a photo with a plain background. What is dark becomes material.')}</span>
          </button>
        )}
      </div>
      <div class="maker-form">
        {pic && (
          <button type="button" class="btn small-btn" onClick={() => pickFile('image/*').then(([f]) => load(f))}>
            <IconUpload size={16} /> {t('Another picture')}
          </button>
        )}
        <NumberField label={t('Width')} unit="mm" value={width} min={1} max={6000} onChange={setWidth} />
        <Slider label={t('Threshold')} value={threshold} min={1} max={254} onChange={setThreshold} />
        <Slider label={t('Smoothing')} value={smooth} min={0} max={40} onChange={setSmooth} />
        <Check checked={invert} onChange={setInvert}>
          {t('Invert: what is light is material')}
        </Check>
        <NumberField label={t('Copies')} value={copies} min={1} onChange={(x) => setCopies(Math.round(x))} />
      </div>
    </Dialog>
  );
}

function Slider(props: { label: string; value: number; min: number; max: number; onChange: (v: number) => void }) {
  return (
    <label class="group">
      <span class="between">
        <span class="field-label">{props.label}</span>
        <b class="small">{props.value}</b>
      </span>
      <input type="range" min={props.min} max={props.max} value={props.value} onInput={(e) => props.onChange(Number((e.target as HTMLInputElement).value))} />
    </label>
  );
}
