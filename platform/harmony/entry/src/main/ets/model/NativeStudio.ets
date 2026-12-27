// HarmonyOS Stage native workflow. No WebView, network, or fake RAW fallback.
import { common, appManager } from '@kit.AbilityKit';
import { fileIo, picker, fileUri } from '@kit.CoreFileKit';
import { photoAccessHelper } from '@kit.MediaLibraryKit';
import { image, colorSpaceManager } from '@kit.ImageKit';
import { camera, cameraPicker } from '@kit.CameraKit';
import { cryptoFramework } from '@kit.CryptoArchitectureKit';
import { buffer, util } from '@kit.ArkTS';
import native from 'libentry.so';
import { Recipe, RenderResult } from 'libentry.so';

export interface Film {
  id: string;
  name: string;
  group: string;
  iso: number;
  experimental: boolean;
  order: number;
  cover: boolean;
  monochrome: boolean;
}
export interface Materials { films: Film[]; papers: Film[]; }
interface Asset {
  path: string;
  size: number;
  sha256: string;
}
interface AssetManifest {
  identity: string;
  assets: Asset[];
}
export interface Document {
  path: string;
  name: string;
  sha256: string;
  raw: boolean;
}
export interface Raster {
  rgba: ArrayBuffer;
  width: number;
  height: number;
}
function bytesToHex(bytes: Uint8Array): string {
  let result = '';
  for (let i = 0; i < bytes.length; i++) {
    result += bytes[i].toString(16).padStart(2, '0');
  }
  return result;
}
async function sha(bytes: Uint8Array): Promise<string> {
  let md = cryptoFramework.createMd('SHA256');
  await md.update({ data: bytes });
  return bytesToHex((await md.digest()).data);
}
function mkdir(path: string): void {
  if (!fileIo.accessSync(path)) {
    fileIo.mkdirSync(path, true);
  }
}
function writeAll(fd: number, bytes: Uint8Array): void {
  let written = 0;
  while (written < bytes.length) {
    let n = fileIo.writeSync(fd, bytes.slice(written).buffer);
    if (n <= 0) { throw new Error('写入不完整'); }
    written += n;
  }
}
async function readDigest(path: string): Promise<string> {
  let src = fileIo.openSync(path, fileIo.OpenMode.READ_ONLY);
  let digest = cryptoFramework.createMd('SHA256');
  try {
    let chunk = new ArrayBuffer(1024 * 1024);
    for (;;) {
      let n = await fileIo.read(src.fd, chunk);
      if (n === 0) { break; }
      await digest.update({ data: new Uint8Array(chunk, 0, n) });
    }
    return bytesToHex((await digest.digest()).data);
  } finally { fileIo.closeSync(src); }
}
function knownRaw(name: string): boolean {
  let lower = name.toLowerCase();
  return ['.cr2','.cr3','.crw','.nef','.nrw','.arw','.srf','.sr2','.raf','.rw2','.rw1','.orf','.ori',
    '.dng','.3fr','.iiq','.pef','.erf','.mrw','.mos','.rwl','.x3f','.raw'].some((extension: string) => lower.endsWith(extension));
}
export class NativeStudio {
  private context: common.UIAbilityContext;
  private root = '';
  private prepared = false;
  constructor(context: common.UIAbilityContext) { this.context = context; }
  async prepare(): Promise<Materials> {
    const rm = this.context.resourceManager;
    let manifest = JSON.parse(buffer.from(await rm.getRawFileContent('asset-manifest.json')).toString('utf8')) as AssetManifest;
    if (!/^[0-9a-f]{64}$/.test(manifest.identity)) { throw new Error('资产清单不合法'); }
    this.root = this.context.filesDir + '/optics-' + manifest.identity;
    mkdir(this.root);
    for (let asset of manifest.assets) {
      if (asset.path.startsWith('/') || asset.path.includes('..') || !/^[0-9a-f]{64}$/.test(asset.sha256)) {
        throw new Error('资产路径不合法');
      }
      let target = this.root + '/' + asset.path;
      if (fileIo.accessSync(target) && fileIo.statSync(target).size === asset.size) {
        // A size match alone is not sufficient to trust cached optics.
        if (await readDigest(target) === asset.sha256) { continue; }
      }
      let bytes = await rm.getRawFileContent('spektra/' + asset.path);
      if (bytes.length !== asset.size || await sha(bytes) !== asset.sha256) { throw new Error('光谱资产校验失败'); }
      mkdir(target.substring(0, target.lastIndexOf('/')));
      let tmp = target + '.part';
      let f = fileIo.openSync(tmp, fileIo.OpenMode.CREATE | fileIo.OpenMode.WRITE_ONLY | fileIo.OpenMode.TRUNC);
      try { writeAll(f.fd, bytes); } finally { fileIo.closeSync(f); }
      if (await readDigest(tmp) !== asset.sha256) { throw new Error('光谱缓存写入校验失败'); }
      fileIo.renameSync(tmp, target);
    }
    native.configure(this.root);
    this.prepared = true;
    return JSON.parse(buffer.from(await rm.getRawFileContent('films.json')).toString('utf8')) as Materials;
  }
  async pickFile(): Promise<Document | undefined> {
    let options = new picker.DocumentSelectOptions();
    options.maxSelectNumber = 1;
    let chooser = new picker.DocumentViewPicker(this.context);
    let urls = await chooser.select(options);
    if (urls.length === 0) { return undefined; }
    return await this.copyOriginal(urls[0]);
  }
  async pickPhoto(): Promise<Document | undefined> {
    let options = new photoAccessHelper.PhotoSelectOptions();
    options.MIMEType = photoAccessHelper.PhotoViewMIMETypes.IMAGE_TYPE;
    options.maxSelectNumber = 1;
    let chooser = new photoAccessHelper.PhotoViewPicker();
    let selected = await chooser.select(options);
    if (selected.photoUris.length === 0) { return undefined; }
    return await this.copyOriginal(selected.photoUris[0]);
  }
  async capture(): Promise<Document | undefined> {
    // System-owned camera UI: no permanent camera permission and no
    // premature publication of its unprocessed JPEG in the public album.
    const path = this.context.tempDir + '/capture-' + util.generateRandomUUID() + '.jpg';
    let blank = fileIo.openSync(path, fileIo.OpenMode.CREATE | fileIo.OpenMode.WRITE_ONLY | fileIo.OpenMode.TRUNC);
    fileIo.closeSync(blank);
    try {
      let result = await cameraPicker.pick(this.context, [cameraPicker.PickerMediaType.PHOTO],
        { cameraPosition: camera.CameraPosition.CAMERA_POSITION_BACK, saveUri: fileUri.getUriFromPath(path) });
      if (result.resultCode !== 0 || result.resultUri.length === 0) { return undefined; }
      return await this.copyOriginal(result.resultUri);
    } finally {
      if (fileIo.accessSync(path)) { fileIo.unlinkSync(path); }
    }
  }
  private async copyOriginal(uri: string): Promise<Document> {
    let name = new fileUri.FileUri(uri).name;
    if (name.length === 0) { name = 'original'; }
    const dir = this.context.filesDir + '/originals';
    mkdir(dir);
    let destination = dir + '/' + util.generateRandomUUID() + '-source';
    const source = fileIo.openSync(uri, fileIo.OpenMode.READ_ONLY);
    let published = false;
    try {
      const dst = fileIo.openSync(destination, fileIo.OpenMode.CREATE | fileIo.OpenMode.WRITE_ONLY | fileIo.OpenMode.TRUNC);
      let md = cryptoFramework.createMd('SHA256'), total = 0;
      try {
        const data = new ArrayBuffer(1024 * 1024);
        for (;;) {
          let n = await fileIo.read(source.fd, data);
          if (n === 0) { break; }
          total += n;
          if (total > 512 * 1024 * 1024) { throw new Error('原片超过 512 MiB 上限'); }
          const bytes = new Uint8Array(data, 0, n);
          await md.update({ data: bytes });
          writeAll(dst.fd, bytes);
        }
      } finally { fileIo.closeSync(dst); }
      let digest = bytesToHex((await md.digest()).data);
      if (total === 0 || await readDigest(destination) !== digest) { throw new Error('原片校验失败'); }
      published = true;
      return { path: destination, name: name, sha256: digest, raw: knownRaw(name) };
    } finally {
      fileIo.closeSync(source);
      if (!published && fileIo.accessSync(destination)) { fileIo.unlinkSync(destination); }
    }
  }
  discard(document: Document | undefined): void {
    if (document && document.path.startsWith(this.context.filesDir + '/originals/') && fileIo.accessSync(document.path)) {
      fileIo.unlinkSync(document.path);
      native.releasePreview();
    }
  }
  async decodeSDR(document: Document, cap: number, edge: number): Promise<Raster> {
    if (document.raw) { throw new Error('RAW 必须进原始传感器解码路径'); }
    const src = fileIo.openSync(document.path, fileIo.OpenMode.READ_ONLY);
    const decoder = image.createImageSource(src.fd);
    if (!decoder) { fileIo.closeSync(src); throw new Error('无法创建系统图片解码器'); }
    try {
      let info = await decoder.getImageInfo();
      // A DNG/RAW asset with an opaque URI must never be mislabelled SDR.
      let mime = info.mimeType.toLowerCase();
      if (mime.includes('raw') || mime.includes('dng')) { throw new Error('请从文件选择原始 RAW，不使用系统缩略图'); }
      let width = info.size.width, height = info.size.height;
      let ratio = Math.min(1, Math.sqrt(cap / (width * height)), edge / Math.max(width, height));
      const pixel = await decoder.createPixelMap({
        desiredSize: { width: Math.max(1, Math.floor(width * ratio)), height: Math.max(1, Math.floor(height * ratio)) },
        desiredPixelFormat: image.PixelMapFormat.RGBA_8888,
        desiredDynamicRange: image.DecodingDynamicRange.SDR
      });
      try {
        await pixel.applyColorSpace(colorSpaceManager.create(colorSpaceManager.ColorSpace.SRGB));
        const meta = await pixel.getImageInfo();
        width = meta.size.width; height = meta.size.height;
        const compactBytes = width * height * 4;
        const storedBytes = pixel.getPixelBytesNumber();
        const stride = pixel.getBytesNumberPerRow();
        if (width <= 0 || height <= 0 || width * height > cap || storedBytes > compactBytes + height * 4096 ||
          (storedBytes !== compactBytes && (stride < width * 4 || stride * height !== storedBytes))) {
          throw new Error('输入像素格式或尺寸不受支持');
        }
        const stored = new ArrayBuffer(storedBytes);
        await pixel.readPixelsToBuffer(stored);
        let rgba: ArrayBuffer = stored;
        if (storedBytes !== compactBytes) {
          rgba = new ArrayBuffer(compactBytes);
          const srcBytes = new Uint8Array(stored), dstBytes = new Uint8Array(rgba);
          for (let row = 0; row < height; row++) {
            dstBytes.set(srcBytes.subarray(row * stride, row * stride + width * 4), row * width * 4);
          }
        }
        // The premultiplied image is already flattened on black. Straight
        // alpha needs multiplication; the engine always receives opaque RGB.
        const data = new Uint8Array(rgba);
        for (let i = 0; i < data.length; i += 4) {
          if (meta.alphaType === image.AlphaType.UNPREMUL) {
            data[i] = Math.round(data[i] * data[i + 3] / 255);
            data[i + 1] = Math.round(data[i + 1] * data[i + 3] / 255);
            data[i + 2] = Math.round(data[i + 2] * data[i + 3] / 255);
          }
          data[i + 3] = 255;
        }
        return { rgba: rgba, width: width, height: height };
      } finally { await pixel.release(); }
    } finally {
      await decoder.release();
      fileIo.closeSync(src);
    }
  }
  async toPixel(r: Raster): Promise<image.PixelMap> {
    return await image.createPixelMap(r.rgba, {
      size: { width: r.width, height: r.height },
      pixelFormat: image.PixelMapFormat.RGBA_8888,
      alphaType: image.AlphaType.OPAQUE,
      editable: false
    });
  }
  async rawBudget(): Promise<number> {
    // This is maximum process memory reported in MiB, not free RAM.
    // Use only a conservative fraction and let bounded LibRaw reject if
    // unavailable. Real phone thermal/memory qualification is still required.
    try {
      let maxMiB = await appManager.getAppMemorySize();
      if (maxMiB > 0) { return Math.min(1400, Math.floor(maxMiB / 2)) * 1_000_000; }
    } catch (_e) {}
    return 0;
  }
  async render(document: Document, cached: Raster | undefined, preview: boolean, cap: number, recipe: Recipe): Promise<RenderResult> {
    if (!this.prepared) { throw new Error('光谱数据尚未准备'); }
    if (document.raw) {
      return await native.renderRaw(document.path, this.context.tempDir, preview, cap, await this.rawBudget(), recipe);
    }
    const raster = preview && cached ? cached : await this.decodeSDR(document, cap, preview ? 1400 : 9000);
    return await native.renderRgba(raster.rgba, raster.width, raster.height, recipe);
  }
  cancel(): void { native.cancel(); }
  async saveToGallery(result: RenderResult): Promise<void> {
    // Real OS encoder and user-authorised album creation dialog, no broad
    // read/write photo permission or automatic publication.
    const pixel = await this.toPixel({ rgba: result.rgba, width: result.width, height: result.height });
    const packer = image.createImagePacker();
    let path = this.context.tempDir + '/Argentroom-' + util.generateRandomUUID() + '.jpg';
    try {
      const f = fileIo.openSync(path, fileIo.OpenMode.CREATE | fileIo.OpenMode.WRITE_ONLY | fileIo.OpenMode.TRUNC);
      try { await packer.packToFile(pixel, f.fd, { format: 'image/jpeg', quality: 96 }); }
      finally { fileIo.closeSync(f); }
      const encodedLength = fileIo.statSync(path).size;
      if (encodedLength <= 0) { throw new Error('系统 JPEG 编码未生成数据'); }
      const srcUri = fileUri.getUriFromPath(path);
      const helper = photoAccessHelper.getPhotoAccessHelper(this.context);
      let destination = await helper.showAssetsCreationDialog([srcUri], [{
        title: 'Argentroom-' + Date.now(), fileNameExtension: 'jpg',
        photoType: photoAccessHelper.PhotoType.IMAGE, subtype: photoAccessHelper.PhotoSubtype.DEFAULT
      }]);
      if (destination.length !== 1) { throw new Error('未授权保存到相册'); }
      const encoded = fileIo.openSync(path, fileIo.OpenMode.READ_ONLY);
      try {
        const out = fileIo.openSync(destination[0], fileIo.OpenMode.WRITE_ONLY | fileIo.OpenMode.TRUNC);
        try {
          await fileIo.copyFile(encoded.fd, out.fd);
          if (fileIo.statSync(out.fd).size !== encodedLength) { throw new Error('相册写入不完整'); }
        } finally { fileIo.closeSync(out); }
      } finally { fileIo.closeSync(encoded); }
    } finally {
      await packer.release(); await pixel.release();
      if (fileIo.accessSync(path)) { fileIo.unlinkSync(path); }
    }
  }
}
