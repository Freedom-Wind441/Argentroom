// Fail closed before invoking Image Kit: since API 22 it can decode the
// embedded previews of several camera RAW formats. A URI/name may be opaque.
// Only recognizable raster file bytes may enter our SDR path. Ambiguous
// TIFF/ISO containers go to the real LibRaw decoder, never a preview fallback.
function starts(bytes:Uint8Array, magic:number[]):boolean {
  if (bytes.length < magic.length) { return false; }
  for (let i=0; i<magic.length; i++) { if (bytes[i] !== magic[i]) { return false; } }
  return true;
}
function fourCC(bytes:Uint8Array, index:number):string {
  if (index+4 > bytes.length) { return ''; }
  return String.fromCharCode(bytes[index],bytes[index+1],bytes[index+2],bytes[index+3]);
}
export function mustUseRAW(name:string, bytes:Uint8Array):boolean {
  const lower = name.toLowerCase();
  if (['.cr2','.cr3','.crw','.nef','.nrw','.arw','.srf','.sr2','.raf','.rw2','.rw1','.orf','.ori',
      '.dng','.3fr','.iiq','.pef','.erf','.mrw','.mos','.rwl','.x3f','.raw','.srw']
      .some((extension:string)=>lower.endsWith(extension))) { return true; }
  if (starts(bytes,[0xff,0xd8,0xff]) ||
    starts(bytes,[0x89,0x50,0x4e,0x47,0x0d,0x0a,0x1a,0x0a]) ||
    starts(bytes,[0x42,0x4d]) ||
    (fourCC(bytes,0) === 'RIFF' && fourCC(bytes,8) === 'WEBP') ||
    fourCC(bytes,0) === 'GIF8') { return false; }
  if (fourCC(bytes,4) === 'ftyp') {
    const major = fourCC(bytes,8);
    // Canon CR3's major brand is crx ; checking only a compatible mif1 brand
    // is not safe. Limit accepted major brands to genuine HEIF/AVIF images.
    return !['heic','heix','hevc','hevx','mif1','msf1','avif','avis'].includes(major);
  }
  return true;
}
