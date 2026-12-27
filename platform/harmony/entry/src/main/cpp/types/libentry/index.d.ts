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
  storedBits: number;
  linearizationValues: number;
  linearizedMaximum: number;
  proxy: boolean;
}
export const configure: (assetDir: string) => boolean;
export const cancel: () => void;
export const releasePreview: () => boolean;
export const renderRgba: (rgba: ArrayBuffer, width: number, height: number, recipe: Recipe) => Promise<RenderResult>;
export const renderRaw: (sourcePath: string, scratchDir: string, preview: boolean, pixelCap: number,
  admittedBytes: number, recipe: Recipe, includeReference?: boolean) => Promise<RenderResult>;
