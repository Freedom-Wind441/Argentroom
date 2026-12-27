// Original native ArkUI darkroom. Image-first adaptive tablet/phone workspace.
import { common, appManager } from '@kit.AbilityKit';
import { image } from '@kit.ImageKit';
import { NativeStudio, Film, Document, Raster } from '../model/NativeStudio';
import { filmCover } from '../model/FilmCovers';
import { Recipe, RenderResult } from 'libentry.so';

@Entry
@Component
struct Index {
  @State private ready: boolean = false;
  @State private busy: boolean = false;
  @State private exporting: boolean = false;
  @State private importing: boolean = false;
  @State private comparing: boolean = false;
  @State private width: number = 390;
  @State private height: number = 800;
  @State private original: image.PixelMap | undefined = undefined;
  @State private developed: image.PixelMap | undefined = undefined;
  @State private sourceName: string = '';
  @State private receipt: string = '';
  @State private status: string = '正在核验本地光谱数据';
  @State private films: Film[] = [];
  @State private papers: Film[] = [];
  @State private filtered: Film[] = [];
  @State private query: string = '';
  @State private film: string = 'fujifilm_velvia_100';
  @State private filmEV: number = 0;
  @State private paperID: string = '';
  @State private highlights: number = 0;
  @State private shadows: number = 0;
  @State private whites: number = 0;
  @State private blacks: number = 0;
  @State private paperEV: number = 0;
  @State private halo: number = 1;
  @State private headroom: number = 4;
  @State private fast: boolean = true;
  @State private grain: boolean = false;
  @State private autoExposure: boolean = true;
  @State private cap: number = 12_000_000;
  @State private isRaw: boolean = false;
  @State private panel: number = 0;
  @State private glass: boolean = false;
  private studio?: NativeStudio;
  private document?: Document;
  private pixels?: Raster;
  private revision: number = 0;
  private debounce: number = -1;
  private accent = '#F3B96A';
  private background = '#11100F';
  private card = '#211F1C';

  aboutToAppear(): void { this.start(); }
  aboutToDisappear(): void {
    this.revision++;
    if (this.debounce >= 0) { clearTimeout(this.debounce); }
    this.studio?.cancel();
    this.studio?.discard(this.document);
  }
  private async start(): Promise<void> {
    try {
      let context = this.getUIContext().getHostContext() as common.UIAbilityContext;
      this.studio = new NativeStudio(context);
      try { this.glass = !(await appManager.isRamConstrainedDevice()); } catch (_e) { this.glass = false; }
      const materials = await this.studio.prepare();
      this.films = materials.films;
      this.papers = materials.papers;
      this.filtered = this.films;
      this.ready = true; this.status = '导入一张照片开始';
    } catch (e) { this.status = '引擎初始化失败：' + String(e); }
  }
  private recipe(): Recipe {
    return { film: this.film, filmEV: this.filmEV, paperID: this.paperID, paperEV: this.paperEV,
      highlights: this.highlights, shadows: this.shadows, whites: this.whites, blacks: this.blacks, halo: this.halo,
      headroom: this.headroom, fast: this.fast, grain: this.grain, autoExposure: this.autoExposure };
  }
  private async open(kind: number): Promise<void> {
    if (!this.ready || this.exporting || this.importing || !this.studio) { return; }
    this.importing = true;
    try {
      let doc: Document | undefined;
      if (kind === 0) { doc = await this.studio.pickPhoto(); }
      else if (kind === 1) { doc = await this.studio.pickFile(); }
      else { doc = await this.studio.capture(); }
      if (!doc) { return; }
      const token = ++this.revision;
      this.studio.cancel();
      if (this.debounce >= 0) { clearTimeout(this.debounce); this.debounce = -1; }
      this.studio.discard(this.document);
      this.document = doc; this.pixels = undefined;
      this.original = undefined; this.developed = undefined; this.comparing = false;
      this.sourceName = doc.name; this.isRaw = doc.raw;
      this.receipt = '原片 SHA-256 ' + doc.sha256.substring(0, 12);
      this.status = doc.raw ? 'LibRaw · 原始传感器解码' : '系统色彩管理 · SDR 解码';
      this.busy = true;
      if (!doc.raw) {
        const raster = await this.studio.decodeSDR(doc, 2_000_000, 1400);
        if (token !== this.revision) { return; }
        this.pixels = raster;
        this.original = await this.studio.toPixel(raster);
      }
      if (token === this.revision) { this.schedule(); }
    } catch (e) {
      this.busy = false; this.status = '读取失败：' + String(e);
    } finally { this.importing = false; }
  }
  private currentFilm(): Film | undefined {
    return this.films.find((stock: Film) => stock.id === this.film);
  }
  private compatiblePapers(): Film[] {
    const current = this.currentFilm();
    if (!current || current.group === 'color_reversal') { return []; }
    return this.papers.filter((paper: Film) => !current.monochrome || paper.monochrome);
  }
  private chooseFilm(stock: Film): void {
    if (this.exporting) { return; }
    this.film = stock.id;
    if (stock.group === 'color_reversal' || (stock.monochrome && !this.papers.some((paper: Film) =>
      paper.id === this.paperID && paper.monochrome))) { this.paperID = ''; }
    this.schedule();
  }
  private paperOptions(): SelectOption[] {
    let options: SelectOption[] = [{ value: '胶片原生匹配' }];
    this.compatiblePapers().forEach((paper: Film) => options.push({ value: paper.name }));
    return options;
  }
  private paperIndex(): number {
    return this.compatiblePapers().findIndex((p: Film) => p.id === this.paperID) + 1;
  }
  private filter(value: string): void {
    this.query = value;
    const q = value.trim().toLowerCase();
    this.filtered = q.length === 0 ? this.films : this.films.filter((f: Film) =>
      f.name.toLowerCase().includes(q) || f.id.toLowerCase().includes(q) || String(f.iso).includes(q));
  }
  private schedule(): void {
    if (!this.document || !this.studio || this.exporting) { return; }
    this.studio.cancel();
    if (this.debounce >= 0) { clearTimeout(this.debounce); }
    const token = ++this.revision;
    this.busy = true; this.status = '光谱显影 · ' + (this.fast ? 'Fast' : 'Exact');
    this.debounce = setTimeout(() => { this.debounce = -1; this.renderPreview(token); }, 160);
  }
  private async renderPreview(token: number): Promise<void> {
    const doc = this.document;
    const service = this.studio;
    if (!doc || !service || token !== this.revision) { return; }
    try {
      const r = await service.render(doc, this.pixels, true, 2_000_000, this.recipe());
      if (token !== this.revision) { return; }
      const output = await service.toPixel({ rgba: r.rgba, width: r.width, height: r.height });
      if (token !== this.revision) { await output.release(); return; }
      this.developed = output;
      if (doc.raw && r.reference.byteLength > 0) {
        const reference = await service.toPixel({ rgba: r.reference, width: r.refWidth, height: r.refHeight });
        if (token !== this.revision) { await reference.release(); return; }
        this.original = reference;
        this.receipt = 'RAW ' + r.effectiveBits + 'bit → ' + r.processedBits + 'bit · SHA-256 ' + doc.sha256.substring(0, 12);
      }
      this.status = '显影完成 · ' + r.width + ' × ' + r.height + (doc.raw ? ' · RAW 代理' : ' · SDR');
      this.busy = false;
    } catch (e) {
      if (token === this.revision) { this.busy = false; this.status = '显影失败：' + String(e); }
    }
  }
  private async exportPhoto(): Promise<void> {
    const doc = this.document; const service = this.studio;
    if (!doc || !service || this.exporting || this.importing) { return; }
    this.exporting = true; this.busy = true; this.revision++;
    service.cancel();
    if (this.debounce >= 0) { clearTimeout(this.debounce); this.debounce = -1; }
    try {
      this.status = doc.raw ? 'LibRaw · 完整解码（非代理）' : '读取完整出片尺寸';
      const result = await service.render(doc, undefined, false, this.cap, this.recipe());
      this.status = '等待保存确认 · ' + result.width + ' × ' + result.height;
      await service.saveToGallery(result);
      this.status = '已保存到相册 · ' + result.width + ' × ' + result.height;
    } catch (e) { this.status = '出片未完成：' + String(e); }
    finally { this.exporting = false; this.busy = false; }
  }
  private abort(): void {
    this.revision++;
    if (this.debounce >= 0) { clearTimeout(this.debounce); this.debounce = -1; }
    this.studio?.cancel();
    if (!this.exporting) { this.busy = false; this.status = '已暂停显影'; }
  }
  @Builder
  private Canvas() {
    Column({ space: 10 }) {
      Row() {
        Column({ space: 4 }) {
          Text('DARKROOM').fontSize(11).fontColor(this.accent).letterSpacing(3)
          Text('光谱暗房').fontSize(22).fontWeight(FontWeight.Medium).fontColor('#F4F0EA')
        }.alignItems(HorizontalAlign.Start)
        Blank()
        if (this.original || this.developed) {
          Button(this.comparing ? (this.isRaw ? '线性参考' : '原片') : '显影')
            .fontSize(13).backgroundColor('#35302B').fontColor(this.accent)
            .height(40).onClick(() => { this.comparing = !this.comparing; })
            .accessibilityText(this.comparing ? '切换到显影照片' : '切换到输入参考')
        }
      }.width('100%')
      Stack() {
        if (this.comparing && this.original) {
          Image(this.original).width('100%').height('100%').objectFit(ImageFit.Contain)
            .accessibilityText(this.isRaw ? '实际线性 RAW 参考' : '原始照片')
        } else if (this.developed) {
          Image(this.developed).width('100%').height('100%').objectFit(ImageFit.Contain)
            .accessibilityText('实际光谱显影结果')
        } else if (this.original) {
          Image(this.original).width('100%').height('100%').objectFit(ImageFit.Contain)
        } else {
          Column({ space: 16 }) {
            Text('ARGENTROOM').fontSize(15).fontColor(this.accent).letterSpacing(5)
            Text('让光成为记忆').fontSize(27).fontColor('#F4F0EA').fontWeight(FontWeight.Medium)
            Text('原始光谱 · 底片 · 印相').fontSize(14).fontColor('#AAA49B')
            Button('从文件导入 RAW').backgroundColor(this.accent).fontColor('#211A13')
              .enabled(this.ready && !this.importing).onClick(() => this.open(1))
          }.padding(20).alignItems(HorizontalAlign.Center)
        }
      }.backgroundColor('#050505').clip(true).borderRadius(24).layoutWeight(1).width('100%')
      Column({ space: 6 }) {
        Row({ space: 10 }) {
          if (this.busy) { LoadingProgress().width(20).height(20).color(this.accent); }
          Text(this.status).fontSize(12).fontColor('#F4F0EA').layoutWeight(1).maxLines(3)
          if (this.busy) { Button('取消').fontSize(12).backgroundColor('#35302B').onClick(() => this.abort()); }
        }.width('100%')
        if (this.sourceName.length > 0) { Text(this.sourceName).fontSize(11).fontColor('#BBB5AB').maxLines(1).textOverflow({ overflow: TextOverflow.Ellipsis }); }
        if (this.receipt.length > 0) { Text(this.receipt).fontSize(11).fontColor('#AAA49B').maxLines(2); }
      }.alignItems(HorizontalAlign.Start).padding(12).width('100%').backgroundColor(this.card).borderRadius(17)
    }.width('100%').height('100%').padding(4)
  }
  @Builder
  private StockCard(stock: Film) {
    Column({ space: 5 }) {
      if (stock.cover) {
        Image(filmCover(stock.id)).width('100%').height(44).objectFit(ImageFit.Contain)
          .accessibilityLevel('no')
      } else {
        Text(stock.experimental ? 'FILM LAB' : 'FILM').fontSize(11).fontColor(this.accent).letterSpacing(2)
          .height(36)
      }
      Text(stock.name).fontSize(13).fontColor('#F4F0EA').fontWeight(FontWeight.Medium).maxLines(2)
      Row() {
        Text(stock.iso > 0 ? 'ISO ' + stock.iso : '光谱').fontSize(11).fontColor('#AAA49B')
        Blank()
        if (stock.experimental) { Text('LAB').fontColor(this.accent).fontSize(10); }
        if (this.film === stock.id) { Text('✓').fontColor(this.accent).fontSize(14); }
      }.width('100%')
    }.alignItems(HorizontalAlign.Start).padding(10)
      .backgroundColor(this.film === stock.id ? '#483522' : '#2A2723')
      .border({ width: this.film === stock.id ? 1 : 0, color: this.accent })
      .borderRadius(15).accessibilityText(stock.name + (this.film === stock.id ? ' 已选择' : ''))
      .onClick(() => { this.chooseFilm(stock); })
  }
  @Builder
  private Shelf(vertical: boolean) {
    Column({ space: 10 }) {
      Row() {
        Text('胶片库').fontColor('#F4F0EA').fontSize(17).fontWeight(FontWeight.Medium)
        Blank()
        Text(this.filtered.length + ' STOCKS').fontSize(10).fontColor(this.accent).letterSpacing(1)
      }.width('100%')
      TextInput({ placeholder: '搜索胶片 / ISO', text: this.query }).fontSize(14)
        .backgroundColor('#2B2824').fontColor('#F4F0EA').height(44).borderRadius(14)
        .onChange((q: string) => this.filter(q))
      if (vertical) {
        List({ space: 8 }) {
          ForEach(this.filtered, (stock: Film) => { ListItem() { this.StockCard(stock); }.width('100%'); }, (stock: Film) => stock.id)
        }.layoutWeight(1).width('100%').cachedCount(4)
      } else {
        List({ space: 8 }) {
          ForEach(this.filtered, (stock: Film) => { ListItem() { this.StockCard(stock); }.width(144); }, (stock: Film) => stock.id)
        }.listDirection(Axis.Horizontal).height(116).width('100%').cachedCount(4)
      }
    }.padding(12).backgroundColor(this.card).borderRadius(23).width('100%')
  }
  @Builder
  private Dial(label: string, value: number, min: number, max: number, update: (value: number) => void) {
    Column({ space: 4 }) {
      Row() {
        Text(label).fontSize(13).fontColor('#F4F0EA')
        Blank()
        Text(value.toFixed(2)).fontSize(12).fontColor(this.accent)
      }.width('100%')
      Slider({ value: value, min: min, max: max, step: max - min > 50 ? 1 : 0.05, style: SliderStyle.OutSet })
        .selectedColor(this.accent).trackColor('#49413A')
        .accessibilityText(label).enabled(!this.exporting)
        .onChange((v: number, mode: SliderChangeMode) => {
          update(v);
          this.schedule();
        })
    }
  }
  @Builder
  private Inspector() {
    Scroll() {
      Column({ space: 15 }) {
        Row() {
          Text('显影参数').fontSize(17).fontWeight(FontWeight.Medium).fontColor('#F4F0EA')
          Blank()
          Text('DEVELOP').fontSize(10).fontColor(this.accent).letterSpacing(2)
        }
        this.Dial('底片曝光 · EV', this.filmEV, -4, 4, (v: number) => { this.filmEV = v; })
        if (this.currentFilm()?.group === 'color_reversal') {
          Text('反转片 · 直接扫描，无相纸曝光').fontSize(12).fontColor('#AAA49B')
        } else {
          Select(this.paperOptions()).selected(this.paperIndex()).accessibilityText('相纸 / 印片')
            .onSelect((index: number) => { this.paperID = index <= 0 ? '' : this.compatiblePapers()[index - 1].id; this.schedule(); })
          this.Dial('相纸亮度 · EV', this.paperEV, -3, 3, (v: number) => { this.paperEV = v; })
        }
        this.Dial('高光', this.highlights, -100, 100, (v: number) => { this.highlights = v; })
        this.Dial('阴影', this.shadows, -100, 100, (v: number) => { this.shadows = v; })
        this.Dial('白场', this.whites, -100, 100, (v: number) => { this.whites = v; })
        this.Dial('黑场', this.blacks, -100, 100, (v: number) => { this.blacks = v; })
        this.Dial('高光光晕', this.halo, 0, 4, (v: number) => { this.halo = v; })
        this.Dial('光晕余量 · EV', this.headroom, 0, 8, (v: number) => { this.headroom = v; })
        Row() {
          Text('自动测光').fontSize(14).fontColor('#F4F0EA')
          Blank()
          Toggle({ type: ToggleType.Switch, isOn: this.autoExposure }).selectedColor(this.accent)
            .onChange((v: boolean) => { this.autoExposure = v; this.schedule(); })
        }
        Row() {
          Text('胶片颗粒').fontSize(14).fontColor('#F4F0EA')
          Blank()
          Toggle({ type: ToggleType.Switch, isOn: this.grain }).selectedColor(this.accent)
            .onChange((v: boolean) => { this.grain = v; this.schedule(); })
        }
        Row({ space: 8 }) {
          Button('快速').layoutWeight(1).fontColor(this.fast ? '#211A13' : '#F4F0EA')
            .backgroundColor(this.fast ? this.accent : '#35302B').onClick(() => { this.fast = true; this.schedule(); })
          Button('精确').layoutWeight(1).fontColor(!this.fast ? '#211A13' : '#F4F0EA')
            .backgroundColor(!this.fast ? this.accent : '#35302B').onClick(() => { this.fast = false; this.schedule(); })
        }
        Row({ space: 6 }) {
          ForEach([3_000_000,6_000_000,12_000_000], (n: number) => {
            Button((n / 1_000_000) + ' MP').fontSize(11).layoutWeight(1)
              .fontColor(this.cap === n ? '#211A13' : '#EEE9DF')
              .backgroundColor(this.cap === n ? this.accent : '#35302B').onClick(() => { this.cap = n; })
          }, (n: number) => String(n))
        }
        Text('本地 C++ 光谱引擎 · LibRaw · SDR 出片。原始照片离线保存，无像素插值放大。')
          .fontSize(12).fontColor('#AAA49B')
      }.alignItems(HorizontalAlign.Start).padding(14).width('100%')
    }.scrollBar(BarState.Auto).backgroundColor(this.card).borderRadius(23).enabled(!this.exporting)
  }
  build() {
    Column({ space: 12 }) {
      Row({ space: 9 }) {
        Text('Argentroom').fontSize(this.width > 620 ? 24 : 19).fontWeight(FontWeight.Medium).fontColor('#F4F0EA')
        Blank()
        Button('文件').fontSize(12).backgroundColor(this.card).onClick(() => this.open(1))
          .enabled(this.ready && !this.exporting && !this.importing)
        Button('相册').fontSize(12).backgroundColor(this.card).onClick(() => this.open(0))
          .enabled(this.ready && !this.exporting && !this.importing)
        Button('相机').fontSize(12).backgroundColor(this.card).onClick(() => this.open(2))
          .enabled(this.ready && !this.exporting && !this.importing)
      }.width('100%')
      if (this.width > 760 && this.height > 440) {
        Row({ space: 12 }) {
          if (this.width > 1040) { Column() { this.Shelf(true); }.width(224).height('100%'); }
          Column() { this.Canvas(); }.layoutWeight(1).height('100%')
          Column({ space: 10 }) {
            if (this.width <= 1040) { this.Shelf(false); }
            this.Inspector()
          }.width(Math.min(328, this.width * 0.42)).height('100%')
        }.layoutWeight(1).width('100%')
      } else {
        Column({ space: 12 }) {
          Column() { this.Canvas(); }.layoutWeight(1).width('100%')
          if (this.panel === 0) { this.Shelf(false); }
          else { this.Inspector().height(Math.max(176, this.height * 0.31)); }
        }.layoutWeight(1).width('100%')
      }
      // Native floating surface, not an image of a navigation bar.
      Row({ space: 8 }) {
        Button('胶片').layoutWeight(1).fontColor(this.panel === 0 ? this.accent : '#F4F0EA')
          .backgroundColor('#292620').height(48).onClick(() => { this.panel = 0; })
        Button('显影').layoutWeight(1).fontColor(this.panel === 1 ? this.accent : '#F4F0EA')
          .backgroundColor('#292620').height(48).onClick(() => { this.panel = 1; })
        Button('出片').layoutWeight(1).backgroundColor(this.accent).fontColor('#211A13').height(48)
          .enabled((this.original !== undefined || this.developed !== undefined) && !this.exporting && !this.importing)
          .onClick(() => this.exportPhoto())
      }.padding(7).backgroundColor(this.glass ? '#BC211F1C' : '#FF211F1C')
        .backgroundBlurStyle(this.glass ? BlurStyle.Thin : BlurStyle.NONE)
        .borderRadius(28).width('100%')
    }.padding({ left: 12, right: 12, top: 10, bottom: 12 }).width('100%').height('100%')
      .backgroundColor(this.background).onAreaChange((_old: Area, next: Area) => {
        this.width = Number(next.width); this.height = Number(next.height);
      })
  }
}
