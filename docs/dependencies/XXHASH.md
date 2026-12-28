# Native full-content memo hashing — xxHash 0.8.3

Source: https://github.com/Cyan4973/xxHash, tag v0.8.3, exact Git commit
`e626a72bc2321cd320e953a0ccf1584cad60f363`.
The upstream amalgamated `xxhash.h` and complete BSD-2-Clause `LICENSE` are
available at the commit. No executable, library binary or data model is added.

- Original `xxhash.h` SHA-256: `17973c0dc49d9854ca26caa191f0e12f7a424b68858d9a78de3860d959d85e4b`.
- Locally adjusted `xxhash.h` SHA-256: `285d761ab8c9c7105c253def887cd0684a82879bd1d97ad2dbf6925347e87804`.
- Complete upstream `LICENSE` SHA-256: `6ffedbc0f7878612d2b23589f1ff2ab15633e1df7963a5d9fc750ec5500c7e7a`.
  The source copy and `app/src/main/assets/legal/xxhash/LICENSE.txt` are identical.

The only change to the upstream header is in `XXH_vld1q_u64` for GCC AArch64:
replace the misaligned typed vector dereference with the exact defined byte
vector intrinsic already used in the upstream Clang/other compiler branch
(`vreinterpretq_u64_u8(vld1q_u8((uint8_t const*)ptr))`). The actual GCC 13 ARM64
UBSan alignment failure reproduced in independent run 52226286310; upstream
issue https://github.com/Cyan4973/xxHash/issues/1198 and open PR #1199 describe the
same issue. Our adjustment uses an already present upstream load, not pending
third-party code. The one-line modification changes no digest arithmetic.

Independent corrected run https://github.com/zy839971925-zyy/Argentroom/actions/runs/52227721714
verified all complete old/new optical outputs, 544 known digest answers across
all 32 byte alignment offsets, full-span mutation checks, 16 concurrent digest
queries, three memo slots, 18 concurrent renders, denial/cancellation/lease
accounting, original E2E, ASan and UBSan. LeakSanitizer unavailable in this
research environment. These are Linux ARM64 results, not a physical phone
speed or energy claim. x86_64 real DNG and optical A/B checks also passed.

Only ephemeral in-process film/print-density memo keys change. Every prior
parameter and input byte participates; the two 64-bit words are retained so the
comparison uses the complete 128-bit digest. Length-delimited profile IDs
avoid ambiguous concatenation. No external cache persistence, original-source
identity, package integrity, recipe fingerprint or SHA-256 proof changes.
`SPK_MEMO_LEGACY_FNV_TEST` exists only for explicit native A/B tests and is not
set by production build systems. No generic use as a cryptographic signature.
