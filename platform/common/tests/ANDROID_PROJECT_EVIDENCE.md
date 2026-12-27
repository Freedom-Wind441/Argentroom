# Native interoperability checkpoint

The frozen source is the **actual Android exporter** test artifact from
`research/camera-portable-project` commit
`c4396038a648dce3d3f460c2a27c948cebf6515e`,
[run 52100294013](https://github.com/zy839971925-zyy/Argentroom/actions/runs/52100294013),
artifact 17971429979 (retained by GitHub until 2027-01-03).
43 Android unit/Robolectric tests passed. The source is a public CC0
iPhone XS original from raw.pixls.us, not a private user photograph.
Do not add the 10 MB fixture to production git history.

| Item | Bytes | SHA-256 |
|---|---:|---|
| Artifact ZIP | 10196089 | 474922aad0c7173917f875591a84c85e6da68b71c43748eb9cb7402c48349b9b |
| reports/desk-proofs/android-actual-cc0.argentroom | 10295546 | a2716529da4bdf3af5db8841a112a9f76b17e8603969259cc5be2366f5f7dec7 |
| DNG payload | 10290665 | 50bc64ee8cfbbfb6c0531e29ab428ff985506a16fe2d1d2e74656f21b54505f6 |

A separately verified native projection maps Portra 400, 2383, tone,
halation and input white balance (4200 K, 1.15 tint). The common C++ test
and the standard N-API host test both used the actual extracted bytes,
16-bit LibRaw, shared spectral renderer and a second deterministic render,
then edited EV and observed changed pixels. The host is not an iPad,
Harmony device, or visual parity guarantee. Advanced Android options are
preserved in the full original manifest, but not all are implemented in
the native interfaces yet. The Apple project store retains the foreign
document separately from editable native settings. Harmony stores a verified, persistent source and original manifest and
now supports native non-destructive working-recipe save and independent
revisions. Unsupported mappings are signs of partial compatibility,
not a substitute for a physical photograph or equivalence test.

The exact 4,837-byte manifest extracted from the actual artifact is retained
as a **test fixture only** (SHA-256
`21f7b1ff65e1675e046fce95f626a4849683333b5caae227515f253fd01d7a28`).
`reconstruct_android_fixture.py` combines that exact manifest with the
pinned CC0 original, validates the source and complete document SHA-256/size,
and reproduces the original Android artifact byte-for-byte. Host verification
used `cmp` with the originally downloaded 10,295,546-byte export; no generated
settings or substituted image was used. This avoids breaking platform CI
when the GitHub artifact expires. It is a deterministic reconstruction of a
previously verified real Android export, not a new Android test run.


## Ordinary material and physical rebate derivatives

The second actual Android exporter fixture is produced by
`CameraPortableProjectTest.actualStandardMaterialFixtureForPortableBridge`
from the same CC0 DNG, with the Android print EDR control explicitly disabled.
Its exact 4,838-byte manifest
`android-standard-materials-manifest.json` has SHA-256
`fff847e1c4d77a19f80d734f1318d850b79692099720221bc71b036c5fbfbb9d`.
The complete actual Android export is 10,295,547 bytes, SHA-256
`b127ea35d3cf135cb046c83688b69d9627f9fe1b047963ac16de789f4abf08c6`.
The reconstruction script's `--standard-materials` flag verifies both the
manifest and the complete previously exported file. No camera image is
committed to source control.

The pure native writer retains every source byte and unknown recipe token.
It maps only known film IDs, compatible active print stock, positive direct
scan/negative print route, and an explicitly composition-preserving standard
physical rebate. A recognized LC display transform is cleared only when the
user deliberately changes to another ordinary stock. Unsupported old DI,
negative scan, EDR, custom development, grain/grade/filtration combinations,
fixed-gate or annotated frames reject the requested transition while allowing
a copy of the original complete package.

`verify_portable_materials.py` validates the genuine Android producer and
creates the eight independent derivative cases. The actual Android
`actualPortableMaterialDerivativesRoundTrip` test reimports and loads all eight,
including the actual engine configuration and unknown preserved data. The
`ar_material_render_test` exercises those cases through the actual decoded
scene-linear source and shared optical engine. The standard silver grade is
also directly compared with explicit Android Y68/M0/C0 filtration of the same
actual RAW. The Harmony host N-API model verifies exact file bytes against those
Android-importer-validated outputs. These are bounded, reproducible host proofs,
not a blanket cross-device or all-advanced-recipe color-equivalence claim.
