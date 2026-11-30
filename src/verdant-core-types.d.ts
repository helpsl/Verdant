// The prototype generator's own output (src/verdant-core.js), as the worker reads it
// before turning it into api/verdant.d.ts's PlantOutput. Internal: hosts use the API.
import type { FlatParams, FlatPreset } from './verdant-core-params';
import type { PlantParams, ParamsPatch, Preset } from '../api/verdant';

/** MeshBuf: plain arrays, aligned per vertex. */
export interface CoreMesh {
  pos: number[]; norm: number[]; uv: number[]; col: number[];
  wind: number[]; order: number[]; ao: number[];
  idx: number[]; count: number;
}

export interface CoreLeafSet {
  tmpl: CoreMesh;
  lods: CoreMesh[];
  lodRows?: number[];
  needleW?: number;
  perInst?: number;
  /** n × 22 floats (InstanceSet's layout). */
  inst: number[];
  n: number;
}

export interface CorePlant {
  wood: CoreMesh; leaves: CoreMesh; repro: CoreMesh; support: CoreMesh;
  leafSets: CoreLeafSet[];
  lightDir: number[];
  collider: { type: 'capsule' | 'cylinder'; radius: number; height: number };
  stats: { tris: number; branches: number; leaves: number; ms: number };
}

export interface Core {
  generatePlant(params: FlatParams, hooks?: { onPass?: (pass: string, fraction: number) => void }): CorePlant;
  expandLeafInstances(plant: CorePlant): CoreMesh;
  /** The generator's flat defaults and the presets' flat form (src/verdant-presets.js). */
  DEFAULTS: FlatParams;
  PRESETS: { [name: string]: FlatPreset };
  /** src/verdant-params.js and src/verdant-presets.js */
  DEFAULT_PARAMS: PlantParams;
  PRESET_PARAMS: { [name: string]: Preset };
  paramsToFlat(params: ParamsPatch): Partial<FlatParams>;
  flatToParams(flat: Partial<FlatParams>): Preset;
  mergeParams(base: PlantParams, over: ParamsPatch): PlantParams;
}

/** src/verdant-output.js (globalThis.VerdantOutput) */
export interface VerdantOutputModule {
  packPlant(core: Core, res: CorePlant, opts: import('../api/verdant').GenerateOptions, sent: Set<import('../api/verdant').TemplateId>):
    { plant: import('../api/verdant').PlantOutput; templates: import('../api/verdant').Template[]; transfer: ArrayBuffer[] };
  templateId(t: Omit<import('../api/verdant').Template, 'id'>): import('../api/verdant').TemplateId;
}
