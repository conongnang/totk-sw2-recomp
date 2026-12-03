# Nintendo Switch 2 Edition

What the Switch 2 Edition of *Tears of the Kingdom* changes against the Switch 1 game 1.4.3, what of it the port can
use today, and what a later port of its own code would take. The numbers come from one dump (base `0400F2C0115B6001`,
display version 1.4.3, with the upgrade pack `0100F2C0115B7001`) compared with the 1.4.3 build of this repository.

## Today: the textures on the Switch 1 build

The Switch 2 Edition's RomFS is the Switch 1 1.4.3 RomFS, byte for byte, with the upgrade pack laid over it. The pack's
world textures keep the Switch 1 TexToGo format, so the 1.4.3 build loads them as an HD texture pack:
TotK Recomp's `tools/switch2_textures.py` writes them into a mod folder from the player's own dump (TotK Recomp's docs/mods.md, "Switch 2
Edition textures") in the Switch 1 port.

## The upgrade pack

15,654 files, 3.4 GB. It replaces 14,026 files of the Switch 1 RomFS and adds 1,628, all of them Switch 2 variants of
platform files (the `Nin_NX_NVN` suffix becomes `Nin_Ounce_NVN2`).

| What | Files | Change |
|---|---:|---|
| `TexToGo/*.txtg` | 13,954 | 12,753 at twice the width and height, 664 at the same size, a few at 4x. Mip-0 texels 3.9 G to 13.1 G, 1.13 GB to 3.19 GB. Same TXTG version (0x11, `6PK0`), same format codes, same block layout: of 249 textures kept at their size, 119 have a byte-identical mip 0 and most others match block for block at the same offsets. |
| `UI/Tex/CharaDirectory/*.bntx` | 61 | The character pictures at 1440 lines instead of 1080 (1310x1080 to 1747x1440), same format. |
| `Shader/*.Nin_Ounce_NVN2.bfsha` | 11 | The same shader archives built for NVN 2 (SM86): `material` keeps all 518 option and uniform names. |
| `Effect/*.Nin_Ounce_NVN2.esetb.byml` | 1,572 | The effect sets rebuilt for NVN 2 (118 MB to 100 MB). |
| `Lib/{agl,gsys,Terrain,Rouleau}`, `Pack/Bootup`, `Env/GameScene` | 7 | Engine resources for NVN 2; Rouleau (movies) is new for Switch 2. |
| `UI/LayoutArchive/{Boot,Common,Title}`, `Font/*` | 7 | Layouts and the Chinese and Korean fonts rebuilt; `Font.bfarc` is identical. |
| `System/HeapSize/*.HeapDef`, `ResourceSizeTable`, `AddressTable` | 3 | Tables for the new names and sizes. |
| `.nro/libPorterDll.Nin_Ounce_NVN2.nro`, `.nrr/AllDll` | 2 | The Zelda Notes module (Nintendo Switch App). |
| `Pack/Actor/Enemy_Mogurudo_*`, `Rumble/Common.bnvib.sarc`, `Lib/NintendoSDK/TextureShader.bnsh` | 6 | Replaced in place. |

Not upgraded: 10,942 baked-lighting textures (`RBake*`), 2,488 distant-LOD textures (`Far*`), the models (`.bfres`),
terrain, sound, voice, movies (`.webm`), physics and events.

The Switch 2 HeapDef grows the heaps (KiB in the table): TextureHeap 506,880 to 4,587,520 (495 MiB to 4.4 GiB),
Graphics 201,728 to 403,456, Actor 466,944 to 573,440, GameTerrain 297,984 to 429,056, Physics 71,764 to 174,248,
VirtualAddressMemory 1,101,824 to 2,125,824, and a new Porter heap of 31,744. Whether the larger actor and terrain heaps
come with a longer draw distance is open: no parameter file in the RomFS changed, so it would be in code.

## The code

| Module | Switch 1, 1.4.3 | Switch 2 Edition |
|---|---|---|
| `main` | `EX-King.nss` for `NX64`, 11.46 M instructions, build id 277178B7… | `EX-King.nss` for `Ounce64`, 11.69 M instructions, build id 6FC84352…; needs `libPorterDll.Nin_Ounce_NVN2.nrs` and `multimedia_compat_nx.nss` |
| `sdk` | `nnSdk-20_5_22`, NVN 1, 23,066 symbols | `nnSdk-Generic_20_5_22`, NVN 2, 27,894 symbols |
| `subsdk0` | `multimedia`, 3.3 MB, 10,111 symbols | `multimedia_compat_nx`, 0.75 MB, 1,680 symbols; the movie and codec libraries moved into `sdk` |

- `main` is a new compile for ARMv8.3, not a patched 1.4.3: 318,101 pointer-authentication instructions (`pacibsp`,
  `retab`, `autibsp` in nearly every function), every one of the 36,782 exclusive loads and stores replaced by LSE
  atomics (18,163 `ldadd`, `cas`, `swp` and kin), and 33,610 `ldapr` loads. With PC-relative fields masked, 34.5% of
  1.4.3's 16-instruction windows still occur in it.
- `tests/diff/lift.py --coverage` on the three modules rejects only `retab`, `ldapr`/`ldaprb`/`ldaprh`, `xpaci` and
  `pacia` (and `udf` padding). LSE atomics already lift. The pointer-authentication branches lift as plain branches and
  the signing instructions as NOPs, since the host never signs pointers.
- `main` asks `nvnDeviceGetProcAddress` for 729 names against 536: DLSS, ray tracing, mesh tasks, dirty tile maps,
  device command and message buffers, HDR window metadata, push constants, workload priorities. The list is the whole
  `nvnLoadCProcs` table, not what the game calls; the shaders being the Switch 1 set suggests a Switch 1 feature set.
- New imports in `main`: `nn::ro` (it loads the Porter module), `nn::oe` graphics scale and target frame rate,
  `nn::vi` HDR (6) and VRR (2) calls and the extended swap interval, `nn::fs::MountRom` with a cache and
  `MountAddOnContent` (the upgrade pack is add-on content), `nn::prepo`, `nn::nifm`. `nn::pl::IsRunningOnOunce` and
  `nn::oe::SetPerformanceConfiguration` are gone.
- `main` exports 75 symbols against 26: the `porter::global` API (item box, virtual amiibo, voice memories, daily
  challenge, photos) and `pfnc_nvn*` with `nvnLoadCProcs`, for the Porter module.
- All 232 `nn::` names the runtime replaces by symbol are still defined in the Switch 2 modules; what the services
  answer on Switch 2 is not checked.

## What a port of the Switch 2 code would take

| Part | Work |
|---|---|
| Input | A NUP reader (the dump's container: a superblock, a SHA-256-checked table of contents, ExeFS and RomFS trees per package, files raw or zstd). |
| Lifter | The pointer-authentication branch forms, `xpac`/`pac`/`aut` as NOPs and `ldapr` as an acquire load, with differential tests. Small. |
| Porter | `nn::ro` that declines to load the module, and the game left to run without Zelda Notes. Not tried. |
| Host | Switch 2 audio (818 new `nn::audio` symbols in `sdk`), controllers, `vi`, `oe`, the add-on mount, the movie path inside `sdk`. |
| NVN 2 | A front end for NVN 2's objects and commands, the Switch 2 block-linear layout, texture and sampler descriptors. |
| Shaders | An SM86 (Ampere) front end. Ryujinx's translator reads Maxwell only. The working ones (Eden's recompiler, Eglantine's Ampere-to-Maxwell lowering) are GPL, so this repository would write its own or change its licence. |
| Game sites | Of the 176 code sites of `recomp/patches-v143.txt`, 69 are found once in the Switch 2 main by their masked instruction context, 21 more than once, 86 not at all (mouse 39, map view 22, real-time 6, fps 5, cloth 4, scene 4 and others). The 857 spin waits come again from `tools/spin_waits.py`. The 1.4.3-only runtime features (freecam, quicksave, menu cursor, direct mouse, DLAA jitter, native zstd) hold 1.4.3 offsets. |
| RomFS patches | The layouts, prompts and frame-rate overlay of `tools/make_romfs_patches.py` read `Nin_NX_NVN` archives; the Switch 2 ones are rebuilt. Mods made for 1.4.3 name the same files. |

What it would bring over the Switch 1 build with the pack: little that the port lacks. HDR, DLSS and FSR, frame
generation, any resolution and frame rate are there already; the open question is draw distance.

## References

- [Longshot](https://git.magicbean.dev/MagicBeanDev/Longshot) (GPL-3.0-or-later): a static recompilation of a Switch 2
  game. A Switch 2 host and NVN 2 replay on Vulkan, SM86 through Eden's recompiler, mesh shaders, a NUP reader, a lifter
  through LLVM IR that handles pointer authentication, LSE and `ldapr`. Its NVN 2 table implements 411 of TotK's 729
  procs; it accepts one build of its own game, has no `nn::ro`, and mixes audio at the API level. Read for behaviour
  only (AGENTS.md, "Reusing code").
- DKB Recomp (GPL-3.0-or-later as a whole): Donkey Kong Bananza on this repository's code, with an NVN 2 front end,
  Eglantine's Ampere lowering and the lifter change for ARMv8.3.
