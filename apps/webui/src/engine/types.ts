// What goes to and comes from the engine (apps/webengine): millimetres, Y down, shapes as flat
// arrays [x0, y0, x1, y1, ...].

export interface EnginePart {
  id: string;
  copies: number;
  outer: Float64Array;
  holes: Float64Array[];
  marks?: Float64Array[];
  /** Its own turns (degrees); none: those of the nesting. */
  rotations?: number[];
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
  /** Micro-joints per part outline (0: none), their length, and the smallest part that gets them. */
  tabs: number;
  tabWidth: number;
  tabMinSize: number;
  commonLine: boolean;
  /** 0 nearest next, 1 in columns from left to right, 2 spreading the heat. */
  order: number;
  leadArc: boolean;
  leadOut: number;
  overcut: number;
  entryOnEdges: boolean;
  markHolesBelow: number;
  /** Seconds to change sheets (unload, load, square). */
  sheetChange: number;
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
  comments?: Record<string, string>;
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
  /** Machine seconds spent on each item of the layout (its contours). */
  itemSeconds: Float64Array;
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

export interface PlanContour {
  path: Float64Array;
  cutting: Uint8Array;
  item: number;
  hole: number;
  length: number;
}

/** One sheet's cutting, step by step: steps are 8 numbers each (kind, from x, y, to x, y, t0, t1, contour). */
export interface SheetPlan {
  contours: PlanContour[];
  steps: Float64Array;
  seconds: number;
  index: number;
}

/** Step kinds in SheetPlan.steps. */
export const STEP_RAPID = 0,
  STEP_PIERCE = 1,
  STEP_CUT = 2,
  STEP_BRIDGE = 3,
  STEP_MARK = 4;

export interface LayoutState {
  items: Placement[];
  sheets: number;
  conflicts: Uint8Array;
  density: number;
  utilization: number;
  usedWidth: number;
  ok?: boolean;
  added?: number;
}
