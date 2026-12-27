# Native geometry experiment

This isolated candidate reuses precisely the shared engine crop coordinates:
center is normalized separately by width and height, extent is normalized to
the longest scene side. Meter the complete scene before cropping. Do not
pre-crop merely to save memory: a bright center outside the selected crop
changes the exposure meter, and physical scale also changes. Verified six
odd-dimension crop cases against direct shared-engine invocation, including
actual physical edge dimensions, deterministic reset and invalid tiny crop.

Real fixtures / Linux x86-64 host only:

* Android-authorized test fixture, iPhone XS DNG, checksum
  50bc64ee8cfbbfb6c0531e29ab428ff985506a16fe2d1d2e74656f21b54505f6.
  With 3.4x-like crop of 0.294 x 0.22 and a 500,000-pixel effective target:
  default tiny proxy 240x180 = 43,200 pixels, new crop-aware genuine 16-bit
  full decode plus source resample 817x611 = 499,187 pixels (11.55x area).
  Observed host single-run ~0.53s vs ~2.69s, not a phone measurement.
  Full decode requested 3MP but available actual crop is 1185x887 =
  1,051,095 pixels, never upscaled. Actual integer crop geometry is checked
  to stay within the requested ceiling. Source checksum unchanged.
* Cropped-only input picture transforms exactly the same decoded pixels as
  the same region cut from the full input reference (three real RAW modes).
  For the 500k example, RGBA reference buffer 23,165,744B -> 1,996,748B.
  For the complete-source example, 48,771,072B -> 4,204,380B.
  Standard N-API A/B old/new no-crop render and reference byte-identical,
  moving crop center changes true source region, exact reset; P3 reference
  RGBA is the exact original encoded-coordinate region, not sRGB-clipped.
* Real Sony A7 III ARW, admitted raw budget 352MiB: crop preview's full
  decode is rejected by existing budget, then qualified real half-size
  RAW reopens at 3000x2000, processed 16-bit, success. Never use fallback
  proxy for final export. The admitted budget is not measured free memory.

The native UIs expose source-specific nondestructive crop, including a visible
native Apple preview rectangle and actual source sliders; personal color
looks do not silently change cropping. Apply an imported Android crop only
when its coordinate system is supported (no unimplemented manual rotation
or straighten). The original Android manifest remains complete for return
transport. Crops use wider source proxies only when needed; source shape
cache keys isolate deep vs ordinary crop. This is a test candidate: physical
iPhone/iPad/Harmony firmware performance is not proven, full portrait/landscape
camera capture and all advanced Android controls remain separate tasks.
