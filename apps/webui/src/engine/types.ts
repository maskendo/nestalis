// What goes to and comes from the engine (apps/webengine): millimetres, Y down, shapes as flat
// arrays [x0, y0, x1, y1, ...].

export interface EnginePart {
  id: string;
  copies: number;
  outer: Float64Array;
  holes: Float64Array[];
  marks?: Float64Array[];
  filler?: boolean;
  urgent?: boolean;
}

export interface ImportResult {
  parts: EnginePart[];
  error: string;
  openContours?: number;
  blocks?: number;
  unitToMm?: number;
}

export interface Placement {
  part: number;
  sheet: number;
  x: number;
  y: number;
  rot: number;
}

export interface Solution {
  items: Placement[];
  unplaced: number[];
  fillersLeft: number[];
  sheets: number;
  density: number;
  utilization: number;
  usedWidth: number;
  evaluations: number;
  cancelled: boolean;
  step?: number;
}

export interface CutParams {
  feed: number;
  rapid: number;
  pierceSeconds: number;
  leadIn: number;
  kerf: number;
  costPerHour: number;
}

export interface SheetSize {
  width: number;
  height: number;
}

export interface NestRequest {
  parts: EnginePart[];
  sheet: SheetSize;
  spacing: number;
  margin: number;
  rotations: number[];
  seconds: number;
  seed?: number;
}

export interface CutRequest {
  parts: EnginePart[];
  sheet: SheetSize;
  sheets: number;
  items: Placement[];
  spacing: number;
  params: CutParams;
  post?: string;
  title?: string;
  material?: string;
  thickness?: number;
  date?: string;
  index?: number;
}

export interface CutSheet {
  seconds: number;
  cutLength: number;
  rapidLength: number;
  pierces: number;
  contours: number;
}

export interface CutResult {
  sheets: CutSheet[];
  seconds: number;
  cost: number;
  program?: string;
  extension?: string;
}

export interface PostInfo {
  id: string;
  name: string;
  description: string;
  extension: string;
}

export interface EngineInfo {
  version: string;
  threads: number;
  posts: PostInfo[];
}

export type NestEvent =
  | { kind: 'progress'; done: number; total: number }
  | { kind: 'generation'; generation: number; total: number }
  | { kind: 'improved'; solution: Solution };
