// The simulation of the cutting of one sheet: the head goes over the sheet as the machine would,
// at the chosen speed.
import { effect, signal } from '@preact/signals';
import { engine } from './engine/client';
import type { SheetPlan } from './engine/types';
import { currentSheet, cutParams, cutRequest, nested, running, step } from './state';

export const simPlan = signal<SheetPlan | null>(null);
export const simTime = signal(0);
export const simPlaying = signal(false);
export const simSpeed = signal(10);
export const SPEEDS = [1, 5, 10, 30, 100];

let frame = 0;
let last = 0;
function tick(now: number) {
  const plan = simPlan.value;
  if (!simPlaying.value || !plan) return;
  const dt = last ? (now - last) / 1000 : 0;
  last = now;
  const t = Math.min(plan.seconds, simTime.value + dt * simSpeed.value);
  simTime.value = t;
  if (t >= plan.seconds) {
    simPlaying.value = false;
    return;
  }
  frame = requestAnimationFrame(tick);
}

export function play() {
  const plan = simPlan.value;
  if (!plan) return;
  if (simTime.value >= plan.seconds) simTime.value = 0;
  simPlaying.value = true;
  last = 0;
  cancelAnimationFrame(frame);
  frame = requestAnimationFrame(tick);
}

export function pause() {
  simPlaying.value = false;
  cancelAnimationFrame(frame);
}

export function seek(t: number) {
  simTime.value = Math.max(0, Math.min(simPlan.value?.seconds ?? 0, t));
}

/** The plan of the sheet shown, while on the Cutting step; made again when the layout changes. */
export function startSim() {
  let ask = 0;
  effect(() => {
    const n = nested.value;
    const index = currentSheet.value;
    void cutParams.value;
    const on = step.value === 'cut' && !!n && !running.value;
    if (!on) {
      pause();
      return;
    }
    const mine = ++ask;
    engine
      .sheetPlan(cutRequest({ index }))
      .then((plan) => {
        if (mine !== ask) return;
        const was = simPlan.value;
        simPlan.value = plan;
        if (!was || was.index !== plan.index) {
          pause();
          simTime.value = 0;
        } else simTime.value = Math.min(simTime.value, plan.seconds);
      })
      .catch(() => {});
  });
}
