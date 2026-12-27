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
document separately from editable native settings. Harmony stores a verified,
persistent source and original manifest; native working-recipe save remains
to be implemented. Unsupported mappings are signs of partial compatibility,
not a substitute for a physical photograph or equivalence test.

After the artifact expires, run the original committed Android test again
with the same CC0 fixture and independently update the frozen run, artifact
and digests in a new engineering checkpoint. Never substitute a fabricated
container and claim it originated from Android.
