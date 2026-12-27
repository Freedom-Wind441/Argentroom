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
user deliberately changes to another ordinary stock. The first ordinary-material milestone rejects old DI,
negative scan, unmapped EDR, custom development, grain/grade/filtration combinations,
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


## Physical print highlight expansion (EDR)

This later native mapping uses the existing paper-specific optical
`edr_tone_map` engine stage. It is **not** display HDR. A previously saved
native recipe without an explicit value still renders with the old native
off default; an actual imported Android flag is applied and can be deliberately
edited. Native material changes with active EDR require a known mapped value,
rather than silently assuming the old native preview represented it. Reversal,
negative direct scanning and silver prints do not activate this colour-paper
stage.

The actual driver reads the existing canonical stock catalog and exact profile
tables. Host N-API checked all 1,750 film/paper/default combinations (814
active); a real scene-linear CC0 source rendered 1,398,784 RGBA bytes at this
host preview size, with absent/explicit off and reversal/silver bypasses
exact, on producing genuinely changed image data. The independent shared
engine proof at 504 x 378 (16-bit processed RAW) changed 79,743 of 762,048
RGBA bytes for Portra 400 printed on Kodak 2383; maximum code change 159.
Explicit Android optical flags and product bridge result matched exactly;
legacy off SHA-256 `7231ccd64c5ef29774e902ba90c91dca3a5116f926e346da32c44e9194a19fa3`
and on SHA-256 `32ec1dbcfcf14ab88e1f6eb22db0f3382c7da18552dc07bda9e4196553ac0c3b`.
This demonstrates real functionality, not calibrated absolute colour accuracy.

The `verify_print_edr_projects.py` writer derives six project combinations
from the two actual Android export fixtures. Original DNG and all unrelated
tokens are preserved. The native turn-on derivative has SHA-256
`10bc7e0dd27550adc9b0a98a23e040c22898158d214ec0a76cd7b867e508b793`,
identical to a previously actually produced Android container with the same
source and EDR enabled. The actual Android
`actualNativePrintHighlightExpansionDerivativesRoundTrip` test imported all
six, verified independent source identities, exact source hash and actual
engine print flags (including the positive dormant-flag route).
Production Harmony N-API wrote each exact independent writer artifact and
reopened its source and recipe. No device, install or hardware performance
claim is made by these host checks.

## Native film process: print, direct scan and digital intermediate

The portable output route now uses the real shared physical engine. A native
recipe without the new field still uses the historical native automatic
route (negative print, reversal direct scan). A projected foreign Android
recipe instead retains its actual effective route. A direct scan and a
digital intermediate are **different** negative processes; neither is
described as optical paper printing. DI uses the film's genuine target
printing-density calibration. The original `scanFilm`, `digitalIntermediate`
and `diBlue` flags are retained as exact tokens unless their effective route
or active control is changed. EDR remains dormant while scanning/DI. A
historical explicit positive-to-paper route is retained, not silently
converted to direct reversal; normal reversal choices cannot select DI.
A previously saved native project without the route field cannot claim
equivalence with a foreign non-default route it never displayed.

`verify_native_scan_projects.py` starts from the frozen, actual Android
CC0-camera export documented above. Nine derivatives include real direct
scan, DI, blue correction, DI + crop/physical rebate, changed negative
film, switch to reversal and back, and reactivation of print. One
controlled historical fixture deliberately sets the dormant DI flag
under direct scan to test exact preservation; it is not represented as
a second camera capture. The writer permits no unsupported arbitrary
custom development, advanced grade, or unrepresented legacy material
controls. Six invalid transitions are rejected without publishing.
The existing six EDR packages have the exact previous hashes. The
production Harmony project writer produces all nine new package bytes
and the fourteen previous material/EDR bytes identically. The Android
import test checks actual `ParamsState.toParams()` route/blue flags, dormant
EDR, crop, physical rebate, distinct original archive keys, and the
unmodified DNG SHA.

Independent `ar_native_scan_routes_test` decodes the genuine CC0
iPhone XS DNG at 16-bit, 504×378. Historical native output is byte-identical
to the earlier baseline; explicit print, negative scan, DI and DI blue
compensation have distinct real output. Direct independent shared C++
parameters, using the actual cancellable production call, match each
route, including monochrome negative DI and monochrome direct scan.
An uncropped 645 rebate is 555×410 in both scanning modes; cropped 135 DI
is 293×291. Removing the rebate exactly recovers the unframed DI. EDR
and the selected dormant paper do not change normal DI/negative scan.
On the historical explicit positive print route, the active paper's
real EDR table does matter, verified separately. These are host renderer
and native model proofs, not measurements of any physical phone or
claim that every advanced Android control has been ported.
