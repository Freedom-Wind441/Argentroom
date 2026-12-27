# RAW engine qualification — 1.4.7 development only

## Decision
Keep the existing shared, hardened LibRaw 0.22.2 as the scene-linear decoder; it
produces a 16-bit linear ACES2065-1 processed bitmap and the existing CAT02
conversion gives float32 linear ProPhoto. Film development starts from that
buffer, not the display reference. Exact/Fast remain the same spectral engine.

- [LibRaw supported cameras](https://www.libraw.org/supported-cameras) describes
  the all-features build; the actual 0.22.2 build does not enable optional
  DNG SDK/JPEG XL, GPR SDK, X3F or every codec. Nikon HE/HE* is not supported by
  this pin. The [0.22 release](https://www.libraw.org/news/libraw-0-22-0-release)
  is the relevant baseline. Do not swap to development snapshots on hope alone.
- [RawSpeed](https://github.com/darktable-org/rawspeed) (LGPL) is a promising
  benchmark candidate for unpacking CFA data, not a complete RAW development
  pipeline. It would require matching WB, black/white levels, demosaic, color
  transforms, resource limits, actual camera variants and licensing; a second
  decoder does not automatically improve compatibility or accuracy.
- [darktable format notes](https://github.com/darktable-org/dtdocs/blob/master/content/overview/supported-file-formats.md):
  mature development architecture, not a promise of every codec/variant.
  Use desktop results as independent research, not import a desktop UI/graph.
- [Apple CIRAWFilter](https://developer.apple.com/documentation/coreimage/cirawfilter)
  can be a second, platform-only decoder with actual runtime camera support.
  Its exposure/color/denoise behavior is OS-version dependent and a defined
  linear color output must be qualified separately; never silently replace
  the common decode or label an embedded JPEG as RAW.
- Keep the existing LibRaw LGPL-2.1 compliance decision and pinned libjpeg-turbo
  license. The Apple device archive is not release-qualified; distribution
  requires corresponding source, relinking capability and valid signing.

## Actual Linux x86_64 specimen evidence
All specimens pinned in `common/tests/raw-specimens-cc0.json`; original source
is [raw.pixls.us](https://raw.pixls.us/) with explicit CC0 per file and matching
published SHA-256. Do not commit large original specimens or example outputs.
Each accepted file went through both native half-size RAW proxy → linear
ProPhoto → spectral development, and full RAW decode → fractional-area
linear pixel-ceiling resample → spectral development. Output cap in this
test was 3MP, not a blanket limit on the original. 16-bit processed descriptor
reported for every successful result. This is **not** measured phone
performance or all-camera support.

| specimen | full decoded W×H | Effective bits | result |
| --- | ---: | ---: | --- |
| Canon EOS R8 CR3, two samples | 6000×4000 | 14 | both |
| Nikon Z6 NEF, 12-bit compressed | 6048×4024 | 12 | both |
| Nikon Z6 NEF, 14-bit lossless | 6048×4024 | 14 | both |
| Sony A7 III ARW, compressed | 6000×4000 | 14 | both |
| Fujifilm X-T3 RAF, compressed X-Trans | 6240×4155 | 14 | both |
| Panasonic G9 RW2 | 5184×3888 | 12 | both |
| Olympus E-M1 II ORF | 5184×3888 | 12 | both |
| Google Pixel 6 Pro DNG (LJ92 Compression 7) | 4064×3056 | 14 | both |
| OM System OM-1 / OM-1 Mark II ORF | 5220×3912 OM-1 | — | safe unpack failure |

9/11 specimens × two routes = 18/22 passing. Most host preview routes were
0.58–0.94s (X-T3 2.22s; E-M1 II 1.80s). Full decode and 3MP development
2.6–4.8s in most cases; X-T3 19.17s. These are observed single runs on the
Linux host, not performance promises. Reopening a fresh source fd each
request avoids shared POSIX file offset. On an actual Apple device, admitted
memory comes from os_proc_available_memory(), not total RAM.

## Vendor header compatibility and safety
Original preflight rejected *all* non-42 TIFF marker bytes, including genuine
LE RW2 IIU\\0 and ORF IIRO. Qualify exactly the two observed little-endian
markers, preserve the same entire bounded IFD walk, reject a DNGVersion
camouflaged under vendor magic and reject cycles. No vendor-name allowlist
that bypasses security. OM-1 genuine data then reaches LibRaw but still
reports -100009; a disposable diagnostic build shows EOF at final active row
3911 col5218 of 5220×3912 (needs 2 bytes, got 0), so the audited decoder
must reject rather than reading stale buffer bytes or synthesizing active
pixels. OM-1 II also fails. E-M1 II succeeds. Further research should use
an independent valid decoder and original Bayer comparison; do not disable
patch 0020 or padding checks.

## Future routes and limits
Add Apple PhotoKit RAW+JPEG resource selection once verified through actual
asset resources (Files import currently preserves actual RAW; PhotosPicker
does not falsely represent RAW as 8-bit SDR). Add explicit RAW WB, exposure
and wide gamut/high-bit output, external RAW compression tests, signed
distribution compliance and hardware benchmarks separately. Conventional
RAW formats and variants not in the actual corpus remain unverified.
