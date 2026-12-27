export interface Recipe {
  film: string;
  filmEV: number;
  paperID: string;
  highlights: number;
  shadows: number;
  whites: number;
  blacks: number;
  paperEV: number;
  halo: number;
  headroom: number;
  fast: boolean;
  grain: boolean;
  autoExposure: boolean;
  rawWhiteBalance?: number;
  rawTemperature?: number;
  rawTint?: number;
  frameFormat?: string;
  frameFog?: number;
  frameLeaks?: number;
}
export interface RenderResult {
  rgba: ArrayBuffer;
  width: number;
  height: number;
  reference: ArrayBuffer;
  refWidth: number;
  refHeight: number;
  sourceWidth: number;
  sourceHeight: number;
  effectiveBits: number;
  processedBits: number;
  proxy: boolean;
}
export const configure: (assetDir: string) => boolean;
export const cancel: () => void;
export const releasePreview: () => boolean;
export const renderRgba: (rgba: ArrayBuffer, width: number, height: number, recipe: Recipe, encoding?: number) => Promise<RenderResult>;
export const renderRaw: (sourcePath: string, scratchDir: string, preview: boolean, pixelCap: number,
  admittedBytes: number, recipe: Recipe, includeReference?: boolean) => Promise<RenderResult>;

export interface CameraProjectProjection {
  sourceName: string;
  sourceSha256: string;
  sourceBytes: number;
  raw: boolean;
  recipeState: number;
  rotation: number;
  geometryPending: boolean;
  masksPending: boolean;
  stampPending: boolean;
  recipe: Recipe;
}
export const inspectProject: (manifest: ArrayBuffer) => CameraProjectProjection;
