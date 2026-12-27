// SPDX-License-Identifier: GPL-3.0-or-later
// Shared semantics with normal film selection, without mutating the active
// photo, source correction, camera data, crop or final frame recipe.
import { Recipe } from 'libentry.so';
export interface ProofStock{id:string;name:string;group:string;monochrome:boolean}
export const PROOF_CAP:number=300000;
export const PROOF_OUTPUT_CAP:number=650000;
export function proofDefaults(current:string,stocks:ProofStock[]):string[]{
  const result:string[]=[];
  for(const id of [current,'fujifilm_velvia_100','kodak_portra_400','fujifilm_provia_100f','kodak_vision3_500t','kodak_tri_x_400']){
    if(result.length<6&&!result.includes(id)&&stocks.some((stock:ProofStock)=>stock.id===id)){result.push(id);}
  }
  return result;
}
export function selectedPaper(base:string,stock:ProofStock,papers:ProofStock[]):string{
  if(stock.group==='color_reversal'||(stock.monochrome&&!papers.some((paper:ProofStock)=>paper.id===base&&paper.monochrome))){return '';}
  return base;
}
export function proofVariant(base:Recipe,stock:ProofStock,papers:ProofStock[]):Recipe{
  // Every actual artistic and source-specific value is copied; only the
  // chosen film, compatible paper, and explicitly excluded physical rebate
  // differ. This small variant never becomes the saved recipe itself.
  return {film:stock.id,filmEV:base.filmEV,paperID:selectedPaper(base.paperID,stock,papers),paperEV:base.paperEV,
    highlights:base.highlights,shadows:base.shadows,whites:base.whites,blacks:base.blacks,halo:base.halo,
    headroom:base.headroom,fast:base.fast,grain:base.grain,autoExposure:base.autoExposure,
    rawWhiteBalance:base.rawWhiteBalance,rawTemperature:base.rawTemperature,rawTint:base.rawTint,
    cropActive:base.cropActive,cropCenterX:base.cropCenterX,cropCenterY:base.cropCenterY,cropSizeX:base.cropSizeX,cropSizeY:base.cropSizeY,
    frameFormat:'',frameFog:0,frameLeaks:0};
}
