# Camera photo projects / 单图显影工程

An explicit **Save photo project** action in the original archive stores one
unchanged camera DNG or JPEG plus its **current saved** non-destructive edit,
manual rotation and the allowlisted same-shutter exposure metadata retained by
Argentroom. Use **Restore photo project** on another installation to make a
new private original. It does not republish a calendar/MediaStore photo,
rebind another photo by its name, overwrite any existing original/recipe, or
transfer a database, credentials, edit history or already developed prints.
The original archive's separate **Copy original** command still saves only the
source bytes. Both use the system Storage Access Framework document picker.

「保存显影工程」是一张原始图片与当前已保存配方的迁移包。用户可在另一台手机的
原片库打开同一份工程，恢复为新的原片并继续无损编辑；裁切、旋转、白平衡、
胶片/相纸设置和边框参数仍由该配方描述。对没有保存配方的原片，工程明确记录
“只有原片”；不会凭当下默认设置猜测旧配方。如果已主动重置，则记录重置状态。
相机私有原片仍会随卸载、清除数据而移除。请把重要工程保存到独立的可信位置。
这不是全部原片库、历史版本、成片或系统相册关系的备份。

## Version 1 interoperable stream

MIME `application/octet-stream`, suffix `.argentroom`. No compression or
encryption. Original DNG/EXIF may still contain private camera metadata such
as GPS if present in the original; the app never strips or rewrites the copied
original. Choose the save destination intentionally, including whether a
document provider is a cloud service. A package's SHA-256 is for corruption
detection and identity, not author authentication.

| Field | Encoding |
| --- | --- |
| Header | ASCII `ARGPROJ`, followed by byte `0x01` |
| Manifest length | 4-byte unsigned big-endian, 1..4 MiB + 32 KiB |
| Manifest | Strict UTF-8 JSON object (same bounded parser as presets) |
| Original bytes | Exact `sourceBytes`, 1..512 MiB |
| Integrity trailer | Raw 32-byte SHA-256 over header, length, manifest and original |
| EOF | No further data |

The manifest schema ID is `org.argentroom.camera-project`, version 1.
`source` is the original generated camera filename (not a path),
`sourceBytes` is an integer, `sourceSha256` is 64 lowercase hex. The
`recipeState` is `EDITED`, `RESET` or `ORIGINAL_ONLY`. For EDITED,
`recipe` is the existing complete Argentroom preset JSON and `rotation` is
0/90/180/270 clockwise degrees relative to EXIF. Other states omit the recipe
and use zero rotation. `shotTags` is a small JSON string map carrying only
validated supplementary camera make/model, aperture, shutter, focal length
and ISO for the same shutter's DNG. No absolute source URI is portable.
The format does not freeze rendering engine builds or promise bit-identical
rendering across future algorithms/platforms.

The format is deliberately sequential and uncompressed, allowing a 512 MiB
RAW to be transported with a 64 KiB payload buffer. No archive decompressor,
path extraction, arbitrary filenames, inflated dimensions or native image
decoding is invoked while transferring. A source signature distinguishes
classic camera TIFF/DNG/JPEG containers; it does not assert successful later
RAW decoding.

## Publication / recovery

Import checks the complete stream, exact source length/digest, recipe schema,
trailer and EOF before preparing private state. It rehashes the flushed
staging file, checks free disk space and publishes a fresh filename via a
no-replace hard link on the same private filesystem. A verified, source-bound
portable-recipe snapshot and any same-shutter fields precede this visibility
operation. A process interruption after it but before the regular working
recipe reaches disk is recovered when that original is first opened. Recovery
fills only a genuinely missing recipe; an existing edit or deliberate reset
always wins. A failed input never creates a visible original/MediaStore row.
Abandoned private transfer parts are not originals; the user-selected package
is independent. Device power-loss and provider-specific filesystem semantics
are separate from the process-interruption contracts.

The app camera provider grants read-only source access. Camera capture writes
its separate staging files directly. See Android's [Storage Access
Framework](https://developer.android.com/training/data-storage/shared/documents-files)
and [FileProvider](https://developer.android.com/reference/androidx/core/content/FileProvider).
