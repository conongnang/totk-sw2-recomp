# Longshot's coverage of TotK Switch 2

What Longshot (at `b4d56f52`) already has of what TotK's Switch 2 Edition needs, and what it lacks. Read for the
starting point; `progress.md` says what has changed since. The lists are in `data/`:

| File | What |
|---|---|
| `data/totk_sw2_main_nvn_procs.txt` | the 729 NVN proc names TotK's main asks `nvnDeviceGetProcAddress` for (its whole `nvnLoadCProcs` table, not what it calls) |
| `data/nvn_procs_in_longshot.txt` | the 411 of them `host/nvn_native.c` `impls[]` implements (at least 61 are empty no-ops, 8 return a constant) |
| `data/nvn_procs_missing_in_longshot.txt` | the 318 it lacks: a missing proc logs its first call and returns 0 (1 for `*Initialize`); `HOS_NVN_STRICT=1` stops instead |
| `data/totk_sw2_main_imports.txt` | main's 745 undefined dynamic symbols |
| `data/imports_stubbed_in_longshot.txt` | the 98 that fall to generated logging stubs returning 0 (namespaces in `builder/crates/build-driver/src/hle.rs` `OS_NAMESPACES`) |
| `data/longshot_hle_functions.txt` | the host's HLE functions |

## Builder

- `builder/crates/game-files/src/checks.rs` `SUPPORTED_BUILD = "e0f3ccfa"`; `build-driver/src/read.rs` `read_exefs`
  refuses any other build. The stock builder's `check` on TotK's .nup says "This .nup has no game executable (no
  exefs/main)": its NUP reader does not take the program from TotK's two-package container (base with ExeFS and RomFS,
  then an add-on with a RomFS).
- For a build the hook-site tables (`game/sites/sites.toml`, `game/mods/*/sites.toml`) do not list, the lift places no
  site and leaves the built-in mods out (docs/dev/reference/hooks.md, "How a site is placed").
- The lifter (Rust, `builder/crates/sem`) handles pointer authentication (as no-ops), LSE atomics, `ldapr`, RMIF/SETF,
  CRC32, AES/SHA, dot product and FRINT32: all TotK's main uses beyond Armv8.0.
- `image/src/build.rs` lays out the NSO modules of the ExeFS only: no NRO. TotK loads `libPorterDll` (Zelda Notes) from
  its RomFS with `nn::ro`, which the host does not implement; main's 29 imports of that module bind to trampolines that
  stop the game if called.

## Host

- OoT and MKW are gated in the generic host: `host/hos_main.c` `hos_game_is_mkw` (MKW's build id; MKW addresses in
  `hos_thread.c`, `nvn_native.c`, `nn_vi.c`), `hos_mem.c` `hos_mem_init` (OoT's build id), `nvn_native.c` reports NVN
  API 231.40 because OoT (SDK 22.2.8) needs it (TotK's SDK is 20.5.22), `shadow_slot.h` and `scene_format.h` tune OoT's
  targets, `game/README.md` lists camera speed in `nn_vi.c`, ocarina controls in `nn_hid.c`, widescreen sizes in
  `hos_main.c`.
- Of main's 745 imports: 353 have a host HLE function, 98 fall to logging stubs (audio 65, ro 6, oe 4, vi 4, nifm 4,
  swkbd 4, nfp 3, hid 2, prepo 2, err, web, diag, account 1 each), 294 run as lifted SDK code.
- `nn::fs`: 33 of 40 implemented; TotK's `MountRom(const char*, int, void*, size_t)` and
  `QueryMountRomCacheSize(size_t*, int)` overloads (an extra `int`), `MountAddOnContent` and its cache-size query,
  `ExtendSaveData`, `GetSaveDataSize(Max)` are not; their service calls get an empty success reply (`hos_svc.c`).
- `nn::oe`: `GetCurrentGraphicsScale` returns 1.0; `SetGraphicsTargetFrameRate` is a stub. `nn::vi`: HDR status and paper
  white answered, VRR "unsupported", the 4 `SetLayerNextHdr*Metadata` stubs.
- Movies: the movie library is lifted; `host/nn_video.c` decodes VP8/VP9 (FFmpeg) and AV1 (dav1d / Media Foundation);
  no H.264 or AAC. TotK's movies are `.webm` (VP9 on Switch 1; the Switch 2 RomFS keeps the same files).
- Audio: `host/nn_audio.c` reimplements the renderer at the API level with its own mixer; only I3DL2 reverb and Aux are
  processed (118 of 183 audio imports); TotK's delay, biquad, limiter and buffer-mixer calls are stubs.
- hid: 20 of 50 (Npad, six-axis, vibration, the controller applet); keyboard and mouse states are stubs.

## Renderer

- NVN 2 in place over guest memory (`host/nvn_native.c` → op stream → `gpu/vk`), SM86 programs through Eden's recompiler
  to SPIR-V (`gpu/vk/eden`), mesh and task programs on `VK_EXT_mesh_shader` or a compute fallback, the Switch 2 GOB
  swizzle (Tegra X1's with offset bits 5 and 6 swapped), DLSS/FSR/XeSS as PC-side upscalers.
- OoT in the renderer: `vk_draw.cpp` names OoT program keys, `vk_shader.cpp` `kDekuWebVertexCode`, `vk_temporal.cpp`
  replaces OoT's upscale network by its program key, the jitter comes from OoT hook sites.
- Missing NVN procs by feature: DLSS 58, ray tracing 27, dirty tile maps 15, device command buffers 9 and message
  buffers 11, mesh tasks 5 (3 implemented), HDR window metadata 10, transform feedback 7, checkpoints and debug 12,
  subroutines 5, GL interop 4, other draw/state calls 50 (integer clears, `ClearTexturei`, `DrawTexture`,
  `(Tiled)Downsample`, `ResolveDepthBuffer`, `PushGraphicsConstants`, exclusive scissor, tessellation levels,
  `ReportValue`, `FenceSync`, indexed fast clears), plain getters 102. Longshot has 18 procs TotK's table lacks, so TotK
  is on an older NVN 2 revision: check object layouts where they matter.
