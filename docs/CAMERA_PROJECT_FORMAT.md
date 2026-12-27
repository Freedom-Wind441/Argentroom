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

## Selected-original batches / 批量操作

Android's original archive also supports selecting up to 256 originals and
saving them together in a new, uniquely named directory chosen through the
system document picker. Each file is still an independent version 1 project,
not a new archive format. A file is first written to a new `.argentroom.part`,
closed, renamed by the selected document provider, and read back completely.
Only the returned final document with the expected source and container hashes
and exact EOF is counted as verified. Existing documents are never requested
as write targets. If a provider cannot safely rename or remove an incomplete
file, the result reports that uncertainty rather than claiming success.
Completed projects remain when cancellation or a later failure occurs.

For recovery, **Restore multiple photo projects** uses the system multi-file
picker. Inputs are read serially and never changed. A byte-identical project
previously imported is skipped only after its complete container SHA-256 and
the retained source's actual SHA-256 are both verified against its durable
receipt. Current local editing is never overwritten. The importer writes the
identity receipt before the private original becomes visible. Older imports
without the separate receipt may qualify only if their actual source and
canonical full container reproduce the exact input digest. A different
container, different saved recipe, or a missing/damaged retained source can
instead produce a separate private original. The explicit single-project
restore still creates another copy even for an already restored project.

Batch operations preserve partial results and show every item's outcome.
Retrying a selection will still verify the chosen inputs; known exact imports
do not allocate another full staging original. No automatic background sync,
persisted external folder grant, or automatic recovery after process death is
requested. A provider can preserve an unfinished part after abrupt process
termination; it is not counted as a successful backup. An interrupted restore
never exposes a source before its source-bound recovery and identity receipts
are prepared. Reopen the original archive or repeat the selection explicitly
to recover after an interruption.

安卓原片库可以一次选择最多256张，保存在用户明确指定的新建目录中。每个
工程均独立写入、重命名并真实回读核验；取消时保留此前通过核验的成果，
无法确认的残留会明确提示。批量恢复时，只有完整容器摘要与实际保留原片
摘要均通过才跳过已恢复的同一工程，绝不覆盖当前工作配方；同源不同配方
可并存，也仍可通过单件恢复主动新建副本。本功能不是整个应用状态的
自动云同步；用户自主选择存储位置并保管工程。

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

The native Apple and OpenHarmony studio now represent manual orthogonal
0/90/180/270-degree turns in the same upright coordinate space as Android:
EXIF/LibRaw orientation is applied once first, then the explicit turn, then
the selected crop and actual spectral development. The original reference is
sampled in that same space. Turns are source-specific, not part of a reusable
look, and do not rewrite the DNG/JPEG. A supported newly derived project can
write this direction and crop back into the original manifest without
rewriting unrelated fields. Non-orthogonal straighten, crop-dependent
unmapped masks or stamps remain limited; the app must not reverse-map
incompatible geometry. Older saved native projects that never stored the
original Android turn are not silently reoriented or allowed to overwrite
it: reimport the original project to represent the direction explicitly.
Native simulator/package compilation and real-device validation remain
separate from the portable host geometry proofs.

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
