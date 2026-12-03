# Renderer work plan: TotK Switch 2 on Longshot's NVN 2 + Vulkan path

Research notes (2026-12-03), no code changed. The plan is ordered by when the game hits each part: build, device, memory,
window, shaders, textures, first frames, movies, gameplay, PC features. Each row says what TotK needs, what Longshot does
now (file and function), what to implement and how a run tells. Offsets are into TotK's Switch 2 `main` as the NSO lays it
out (`main+0x...`); in Longshot's guest layout `main` starts at `0x80020000` (so `main+0xc1059c` is `0x80c3059c`, as
[notes-oot-assumptions.md](notes-oot-assumptions.md) cites it). Companion notes: [notes-host-plan.md](notes-host-plan.md),
[notes-oot-assumptions.md](notes-oot-assumptions.md) (the OoT gates; rows B16, B17, H3-H5 there).

## 1. Findings that set the plan

1. **TotK calls 4 of the 318 procs Longshot lacks, and none of them at device, pool, window or program setup.** A static
   census of `main` (section 2) finds 273 NVN procs referenced outside `nvnLoadCProcs`; 269 are in `host/nvn_native.c`
   `impls[]`. The 4 others are all command-buffer calls: `nvnCommandBufferReportValue` (48 reference sites),
   `SetColorReductionEnable` (2), `SetColorReductionThresholds` (2), `Downsample` (1). DLSS (58), ray tracing, mesh tasks,
   dirty tile maps, device command and message buffers, HDR window metadata and the 102 getters have no reference: the
   729-name table is the SDK's whole `nvnLoadCProcs`.
2. **TotK's shaders are vertex, fragment and compute only.** Of 17,880 distinct NVN 2 control sections in the Switch 2
   archives (`Shader/`, `Lib/`, `Effect/`), 10,743 are vertex, 6,881 fragment, 256 compute (stage kind at control +0x56);
   no tessellation, geometry, task or mesh stage. Longshot's mesh path (`VK_EXT_mesh_shader`, the compute fallback) is
   not needed.
3. **NVN API: TotK needs 231 and a minor of at least 30** (`main+0xc10598`: `GetInteger(0) == 0xe7`, `GetInteger(1) >= 0x1e`).
   Longshot's 231.40 (`devinfo[]`) passes. TotK also checks the GLSLC GPU-code version range (`GetInteger(0x2e/0x2f)`,
   `main+0x847e74`): Longshot answers 201/201, the NVN 2 shader code version.
4. **TotK's packaged textures are in the Switch 1 GOB layout; Longshot reads every block-linear texture in the Switch 2
   layout (offset bits 5 and 6 swapped).** All 1,400 textures common to the `Nin_NX_NVN` and `Nin_Ounce_NVN2` layout
   archives (`UI/LayoutArchive/{Title,Boot,Common}`) are byte-identical in mip 0, with the same BNTX header (version 4.1,
   target `NX  `) and the same packaged-layout bytes (`[log2 block height,0,0,0,7,0,1,0]`); the TexToGo files are the same
   case. Longshot copies packaged data raw (`nvnTextureInitialize`) and unswizzles with the Switch 2 GOB
   (`gpu/vk/texdecode/block_linear.cpp`, `texture_tiles.h`, the `native_tiling = 1` passes in `vk_texture.cpp`). Unless
   TotK's own code converts first, every file texture comes out scrambled in 32-byte runs. This is the first thing a run
   must settle (section 6).
5. **The Switch 2 census would feed Switch 1 shaders to the SM86 path.** The RomFS holds both platforms; NVN 1 control
   sections (0x880 bytes) carry the same magic `0x98761234` as NVN 2's (0xd8 bytes), and +0x56 reads 0 in them, so
   `builder/crates/build-assets/src/census.rs` `control_at` accepts them as vertex stages (row B16 of the OoT notes).
6. **OoT appears to run on TotK's engine family** (agl, gsys, Terrain, NDSR networks, bfsha, R11G11B10F scene light with
   RGB9E5 through R32UI views, square D32F character shadow maps resized every frame, 260x260 terrain normal tiles moved by
   CPU copies, counters that gate clears). Several of Longshot's "OoT" behaviours are therefore likely right for TotK too;
   gate the ones that change storage sizes (scene format, shadow slots), keep the generic ones and verify them.
7. **TotK has no gameplay upscale network.** `Lib/agl` holds no NDSR (unlike OoT's gameplay network); the only network is
   `Lib/Rouleau/rouleau_resource-legacy.Nin_Ounce_NVN2.sarc` (one NDSR, 83 compute stages), used by `MovieRenderer`
   (`rouleau_ndsr_upscaled_texture`; classes `roulibr::nvn::internal::Rouleau540PX1_5V2` ... `RouleauRGB1080PX1V1`). Longshot's
   temporal chain (`gpu/vk/vk_temporal.cpp`) hooks OoT's network dispatch and never engages on TotK; a TotK upscaler needs
   TotK Recomp's hook point (before the bloom, on the R11G11B10F light target).

## 2. Which NVN procs TotK calls

### Method

`nvnLoadCProcs` (exported, `main+0xc11f20`) asks `nvnDeviceGetProcAddress` for each name and stores the answer through
the GOT into its slot: 726 slots, the 729-name list minus `nvnBootstrapLoader` (an import, `HLE(nvnBootstrapLoader)` in
`nvn_native.c`), `nvnLoadCProcs` and `nvnPrivate0`. A linear scan of `main`'s text with a register tracker (ADRP, ADD,
LDR/STR unsigned-offset; registers killed by other writes, x0-x18 by calls, all by returns) counts, for each slot, the
loads of its GOT entry outside the loader plus the direct references to the slot that the linker relaxed from GOT loads
(`adrp`+`add` of the slot). A count is a reference site, not a call count, and approximate. Calls through a pointer the
tracker cannot follow, or from `sdk` (which keeps its own tables), are not counted; the Porter module's 33 imported
`pfnc_nvn*` are all implemented.

### Missing in Longshot and referenced by TotK

| Proc | Sites | When | Longshot now | To implement | Run signal |
|---|---:|---|---|---|---|
| `nvnCommandBufferReportValue(cmd, u32 value, addr)` | 48 | first frames (TotK Recomp's Switch 1 note: `main+0x7b9274` modes 1-3, counter values in GPU order that the CPU reads after the fence) | `unimplemented`: logs the first call, returns 0, writes nothing; a CPU poll on that word never sees its value | record `NOP_CLEAR_BUF` `{dst = x2, size = 4, value = w1}`: `vk_replay.cpp` writes clears up to `clear_cpu_max_bytes` (256) in stream order on the CPU, as it writes the reports, so the value stays ordered with the `ClearBuffer` resets of the same word (TotK Recomp `nvn_api_cmd.c` does the same) | `nvn: nvnCommandBufferReportValue is not implemented` (x1 value, x2 a pool address) before the fix; after it, no hang or "gate never opens" at the first frames |
| `nvnCommandBufferSetColorReductionEnable` / `...Thresholds` | 2 + 2 | render-pass setup | logged once, 0 | empty procs (a Maxwell/Ampere bandwidth hint for blending into compressed targets) | the two "not implemented" lines go |
| `nvnCommandBufferDownsample(cmd, src, dst)` | 1 | where the game resolves its one MSAA target (`MultisampleStateSetSamples` has 1 site) | nothing recorded: the target stays stale or black | record `NOP_COPY_T2T` with whole level-0 regions and `NVN_COPY_FLAGS_LINEAR_FILTER_BIT`; `gpu/vk/vk_xfer.cpp` `copy_t2t` already resolves a multisample source (`vkCmdResolveImage`) and blits between sizes | the first-call log names the moment; a black or frozen element in whatever pass reads the resolve |

Confirm at run time: `unimplemented` logs each missing proc's first call with x0-x2 and lr; `HOS_NVN_STRICT=1` stops the
game there instead. Grep the log for `is not implemented`. Anything else showing up there means the census missed a path.

### Implemented in Longshot as an empty or constant proc, and referenced by TotK

| Proc (sites) | Longshot | TotK concern | Action |
|---|---|---|---|
| `SetPointSize` (8) | `{}`; `vk_shader.cpp` gives `fixed_state_point_size = 1.0` when the vertex stage writes no size | TotK Recomp's census: `SetPointSize 5` ~14 a frame, 4 point vertex programs rely on it (maxwell.md 5.3, check 14) | record the size in the draw state and pass it as `RuntimeInfo::fixed_state_point_size` (it keys the vertex variant); low priority |
| `SetLineWidth` (4) | logs a non-1 width once | `4.5` ~1 a frame (two line draws into a 144x144 R8 target) | leave (1 px), or `wideLines` later |
| `ColorStateSetAlphaTest` (2), `SetAlphaRef` (2) | the function is stored in `nvn_color_st.alpha_func`, never read by `gpu/vk`; the reference is dropped | only matters if a non-ALWAYS function is set | log the first non-ALWAYS bind; if seen, Eden's `RuntimeInfo` alpha-test fields |
| `SetDepthBounds` (2) | logs once | a depth-bounds test is an optimisation unless a light-volume shader relies on it | leave; `depthBounds` dynamic state if lighting leaks |
| `SetConservativeRasterEnable` (2), `SetSampleMask` (2) | `{}` | rare; meaning unknown in TotK | log the first enable |
| `SetRecordingMode` (7), `SetComputeOverlapMode` (2), `QueueBuilderSetPrimaryQueue` (1), `SetTiledCache*` (15), `SetShaderScratchMemory` (2), `SetPatchSize` (1), `TextureInvalidateTexels`, `TextureFlushTexels`, `*FlushMappedRange` (write watch sees CPU writes) | `{}` | none (no tessellation stages exist) | leave |
| `DeviceRegisterFastClearColor` (2) | returns 0, "not registered" | the game keeps its normal clears | leave |
| `TextureBuilderGetZCullStorageSize` (2) | 0 | no ZCull storage | leave |

TotK references 9 procs the Switch 1 game did not (TotK Recomp's `NVN_API` set): `ProgramBuilderSetDefaults`,
`...SetDevice`, `...SetShaders`, `ProgramInitializeFromBuilder`, `CommandBufferSetRecordingMode`, `SetComputeOverlapMode`,
`PushComputeConstants`, `QueueBuilderSetPrimaryQueue`, `QueueWaitSync`. All are in `impls[]` from mkw-recomp and Longshot.
Of Longshot's 411 procs in TotK's table, 142 have no TotK reference (mesh tasks, separate textures and samplers, multi-draw
indirect count, native images...). Appendix A lists the 273 referenced procs with their site counts.

## 3. Work plan in boot order

### Phase 0: before the first build that runs

| # | TotK needs | Longshot now | To implement | Run / build signal |
|---|---|---|---|---|
| 0.1 | a game gate for renderer and host rules | `host/hos_main.c` `hos_game_is_mkw` only; the renderer (`gpu/vk`) has no game identity (`vk_api.h` `MkwVkHost`) | `hos_game_is_totk()` / `hos_game_is_oot()` on `hos_main_build_id`; a game id (or build id) field last on `MkwVkHost`, `MKWVK_API_VERSION` 88 -> 89 (both binaries rebuilt, architecture.md "The renderer") | `vk:` start lines name the game |
| 0.2 | the census to take Switch 2 stages only | `census.rs` `archives` takes every `.zs/.bfsha/.sarc/.pck` under `Shader/ Layout2Shader/ Lib/ Movie/ Effect/`; `control_at` accepts NVN 1 controls (same magic, +0x56 = 0) | skip names containing `.Nin_NX_NVN.` (and require the NVN 2 control size: the next control or the code at +0xd8) | the program count falls to Switch 2 stages only: about 17.9k distinct controls; no `driver_faults` or Eden errors from NX code at prepare |
| 0.3 | no OoT pipeline lists | `build-assets/src/pipelines.rs` ships OoT's lists | ship none for TotK (OoT notes B17) | prepare reports no `missing` shipped pipelines |
| 0.4 | storage sizes as the NVN 2 driver answers them | `nvn_native.c` `made_desc` (scene format, PsychoV35 only) and `shadow_slot_layout` (any square one-level D32F 385-1920) change `GetStorageSize/Alignment` | gate both on `hos_game_is_oot()`; re-enable `shadow_slot` for TotK only after measuring (TotK resizes its character and sun shadow maps every frame too, maxwell.md section 6; its Switch 2 `Graphics` heap is 403,456 KiB) | `HOS_NVN_LOG_OBJECTS=1`: TotK's texture sizes equal `nvn_tex_layout` of their own description |

### Phase 1: device

| # | TotK needs | Longshot now | To implement | Run signal |
|---|---|---|---|---|
| 1.1 | `nvnBootstrapLoader("nvnDeviceGetProcAddress")`, then `nvnLoadCProcs` | `HLE(nvnBootstrapLoader)`, `NV(nvnDeviceGetProcAddress)` -> `nvn_native_proc` (bsearch over `impls[]`, unknown names get a logging stub) | nothing | `nvn: native NVN layer: 429 procs`; TotK asks for its 726 slot names, 411 are found, 315 get a logging stub, and only the 4 of section 2 should log |
| 1.2 | `DeviceBuilderSetFlags`, `DeviceInitialize` | `NV(nvnDeviceInitialize)` | nothing (TotK picks the builder flags from two bytes of its own graphics settings, `main+0xc105b0`) | `nvn: native NVN device (flags ...)` |
| 1.3 | version 231.>=30; properties 0, 1, 9 (texture bindings), 0xa (counter alignment), 0x2a (ASTC support), 0x2e/0x2f (GLSLC GPU code range), 0x39 (linear render target stride alignment, 15 sites), 0x5a (debug layer), 0x67 (NVN 2 only) | `devinfo[]`, MKW's driver run under Unicorn, `[0]=231 [1]=40`; 0x2e/0x2f = 201; 0x2a = 1; 0x39 = 128; 0x67 = 256 | nothing unless a run disagrees; `devinfo[]` stays MKW's (TotK's `sdk` holds no plain proc names, so its driver's table was not read) | `HOS_NVN_DEVINFO_LOG=1` lists every id; a GLSLC mismatch shows as programs refused by the game, a version mismatch as no graphics setup at all |
| 1.4 | `SetDepthMode`, `SetWindowOriginMode` | stored; the vertex conversion follows `nvn_depth_minus_w` | nothing | `nvn: depth mode ...`, `nvn: window origin upper left`; a "prepared shaders were made for" warning means the prepared programs need the mode TotK picks |

### Phase 2: memory pools, queues, command buffers, descriptor pools

| # | TotK needs | Longshot now | To implement | Run signal |
|---|---|---|---|---|
| 2.1 | 21 `MemoryPoolInitialize` sites, `MapVirtual` (render targets in virtual pools), `InvalidateMappedRange` (54 sites: readbacks), `Map`, `GetBufferAddress` | `nvn_native.c` pools in place, virtual pools above 1 TB with 64 KiB page maps (`vmap_*`), `rx_nvn_pool_created` imports early in chunks (`vk_memory.cpp` `max_import_size`, `prefetch_chunks`) | nothing for the API; watch the 4.4 GiB `TextureHeap` pool (Switch 2 HeapDef): it must stay imported, never mirrored whole in VRAM (its textures are `VkImage`s of their own) | `mem:` lines: mirror sizes; a 4+ GiB mirror attempt or a refused import |
| 2.2 | texture storage offsets past 2 and 4 GiB in that pool | `nvn_tex_builder.off` and `nvn_dpool.off` are `int64_t`; GPU address = pool + offset in 64 bits | nothing in Longshot; TotK 1.2.1 sign-extended a 32-bit offset (TotK Recomp 53d3f8e), 1.4.3 kept 64 bits, and a 4.4 GiB heap only works on the console if the Switch 2 loader does too | the first TexToGo textures past 2 GiB of the pool have sane GPU addresses (`HOS_NVN_LOG_OBJECTS`) |
| 2.3 | two queues (`QueueInitialize` 2 sites; `SetPrimaryQueue`, `SetQueueMemory`, `GetQueueMemorySize`), `QueueWaitSync`, events (`SignalEvent`, `WaitEvent`, `EventSignal`: 1-3 sites each) | per-queue replay state and cross-queue waits (`vk_replay.cpp` `submit_job`, rule 1 of "Rules from MKW") | nothing | `vk: a wait not met in replay order` stays rare |
| 2.4 | command buffers with memory callbacks (`SetMemoryCallback` 11, `SetCommandMemoryCallbackEnabled` 10), `Add*Memory` 11, `Get*MemoryUsed` 13, `CallCommands` 29 | recordings in host memory (`cmd_alloc`), callbacks never called, `GetCommandMemoryUsed` reports `hw_used` (Maxwell-size estimates from TotK Switch 1, `hw_fix`), handle copies kept per 64 KiB of control memory (`nvn_rec_shift`) | nothing first; if TotK sizes heaps from `GetCommandMemoryUsed` and runs out, report NVN 2 sizes | no die at `Add*Memory`; `nvn:` lines on handle copies stay bounded |
| 2.5 | NVN 2 headers must not inline command writes into Longshot's object | `nvnCommandBufferInitialize` sets `inline_cur = ~0`, `inline_end = 0` at +0x20/+0x28 (NVN 55's inline fast path, TotK Switch 1 `main+0x70644c`): such paths always fall back to the API | nothing expected (MKW and OoT, NVN 2, needed nothing more); a narrow scan of `main` for the NVN 55 form (`ldp [x, #0x20]`, `sub`, `cmp #imm`) found none, which is not proof | a guest crash writing near `0xffffffffffffffxx`, or a corrupt `CMDB` magic |
| 2.6 | `TexturePoolInitialize`, `SamplerPoolInitialize` (1 each), `RegisterTexture` (15), `RegisterSampler` (3), `BindImage` (23) with `GetImageHandle` (no `RegisterImage`) | registrations queued with the submits (rule 3); images share the texture ids (`NV(nvnDeviceGetImageHandle)` returns the id) | nothing | an image bind that resolves to no texture logs from `vk_draw.cpp` |

### Phase 3: window and present

| # | TotK needs | Longshot now | To implement | Run signal |
|---|---|---|---|---|
| 3.1 | `WindowBuilderSetTextures` (2-4), `SetNumActiveTextures`, `SetPresentInterval`, `WindowInitialize`, `SetCrop`, `AcquireTexture`, `QueuePresentTexture`; no NVN colour-space or HDR-metadata call | `nvn_native.c` window procs; pacing in `nvnWindowAcquireTexture` (`hos_vi_native_acquire`); `rx_nvn_present` -> `vk_replay.cpp` `present_tagged` (handed over after the CPU's signal only while a queue waits on one) | nothing for the API | `nvn: window of N textures (M active), WxH format F`: the size says which output TotK chose (docked or handheld, `nn_applet.c` `GetOperationMode`) |
| 3.2 | the window format | the present copies the window texture into the swapchain, HDR10 when OoT's HDR rows are on | if `nn_vi.c` reports HDR and TotK then makes a 10-bit or float window texture, the present must know its encoding; first runs: answer SDR | the format in the window line; washed-out or dark picture |
| 3.3 | present interval changes several times a second | `nvnWindowSetPresentInterval` -> `hos_vi_native_interval`; the MKW pacer hook is gated | nothing | `nvn: the game sets present interval` (first 6) |

### Phase 4: shaders and programs

| # | TotK needs | Longshot now | To implement | Run signal |
|---|---|---|---|---|
| 4.1 | programs from `Shader/*.Nin_Ounce_NVN2.bfsha` (11), `Lib/agl` (7 BAHS `.sharcb`), `Lib/gsys` (1 BAHS), `Lib/Terrain`, `Lib/Rouleau` (NDSR), `Effect/*.Nin_Ounce_NVN2.esetb.byml.zs` (1,587 files, 85% of all stage occurrences), `Lib/NintendoSDK/TextureShader.bnsh` (1 vertex + 1 fragment) | the census reads BNSH (also inside byml), BAHS, NDSR, NDVE (`census.rs`); the NVN 2 control is 0xd8 bytes with the code size at +0x44, as TotK's | the `Nin_NX_NVN` filter (0.2); `Lib/gsys`'s two `.gsh` (`Gfx2` magic) are ignored already | prepare: about 17.9k distinct stages; `vk: program ...` translation failures by key |
| 4.2 | `ProgramBuilder*` + `InitializeFromBuilder` (5), `ProgramSetShaders` (5), `SetShadersExt` (1, 0x18-byte entries) | `nvn_native.c` `set_shaders` (16 or 0x18 strides), `rx_nvn_program_created` | nothing | programs created with 2 stages (vertex+fragment) or 1 (compute) |
| 4.3 | SM86 code through Eglantine's Ampere lowering into Eden's Maxwell front end | `gpu/vk/vk_shader.cpp` translate, `vk_progcache.cpp` keyed by stage hash and translator stamp | nothing generic. The Switch 1 translator bugs TotK Recomp fixed in Ryujinx (TXD gradient order 2.13, BFE/BFI past bit 31 3.10, SHF by 0 3.11, gather rounding 2.10, NaN min/max 3.1, FP64 in cutscenes 3.8) were Ryujinx's; Eden is yuzu's line, which played TotK, but the Ampere lowering is new: check the Depths terrain, terrain faces at grazing angles, AMD wall edges, cutscenes | per-pass dumps (`RX_VK_DUMP`) of the Depths and the prologue cave against the console |
| 4.4 | the agl BC4 encoder (renders a BC4 3D texture's planes through `RGBA16UI` views; maxwell.md 1.13) | `vk_texture.cpp` makes raw views where the driver takes the usage; `vk_draw.cpp` skips OoT's agl encoder program `53509044401d78d2` when its targets have no view | replace the key test with the rule itself (skip any draw whose targets got no view), since TotK's agl encoder has its own key unless the agl build is the same | `vk: draws of program ... left out: its targets have no view`; device lost at an area load |

### Phase 5: textures

| # | TotK needs | Longshot now | To implement | Run signal |
|---|---|---|---|---|
| 5.1 | **the GOB layout of TotK's data** (finding 4): UI BNTX through `SetPackagedTextureLayout` (1) / `SetPackagedTextureData` (4); TexToGo writes its data into the pool and passes the same address as packaged data (TotK Recomp 53d3f8e: source = pool CPU address + offset) | raw copy at `nvnTextureInitialize`; Switch 2 GOB in `texdecode::deswizzle`, `texture_tiles::unswizzle`, the GPU unswizzle (`upload_unswizzle_gpu`, `block_linear_unswizzle_2d.comp`, `native_tiling = 1`) and the ASTC decoder (`native_tiling = 1`) | see section 6: first log the 8 layout bytes TotK passes and look at the boot logo; then either (A) convert packaged data Switch 1 -> Switch 2 at `nvnTextureInitialize` (per 128 bytes, exchange bytes 32-63 and 64-95; in place when source = storage) or (B) a TotK-wide Switch 1 layout: `native_tiling = 0` in the three `vk_texture.cpp` passes and Switch 1 variants of the two CPU paths and the write-back swizzle | right or scrambled boot logo, title, HUD icons |
| 5.2 | BC1/BC4/BC5/BC7 (most TexToGo), some ASTC (the terrain material arrays: two 121-layer ASTC 8x8 arrays in Switch 1, CPU-filled with no flush, maxwell.md 2.2) | BCn as native Vulkan formats; ASTC decoded on the GPU (Eden `astc_decoder.comp`) to RGBA8, or kept as BC3 when the VRAM allowed is under 8.5 GB or the GPU is integrated (`astc_bc_policy.h`); CPU decoder fallback (`texdecode/astc.cpp`); CPU writes seen through write watch (`hos_gpu_track`) | consider BC7 rather than BC3 for TotK's terrain arrays (ASTC 8x8 is 2 bits a texel: RGBA8 is 16x, BC3/BC7 4x); `GetInteger(0x2a)` = 1 stays (the files are ASTC either way) | `vk: texture pipelines made before the game ... (ASTC decoder yes, BC encoder yes)`; magenta terrain = ASTC zero or undecoded blocks |
| 5.3 | VRAM: the Switch 2 TextureHeap is 4.4 GiB (Switch 1: 495 MiB); 12,753 TexToGo textures at 2x, mip-0 texels 3.9 G -> 13.1 G | per-texture images with the eviction rules (`sieve_evict.h`, `vram_pressure.h`, `texture_ahead.h`) | measure first; then an option to drop the pack's top mip at upload on cards under 8 GB (the 1.4.3 sizes) | `mem:`/`vk:` budget lines; evictions per second in the field |
| 5.4 | storage size, alignment and level offsets of the Switch 1 block-linear layout (the packaged data was laid out by them) | `host/nvn_layout.c` (deko3d with the NVN SDK's truncating block-height pick, packaged block heights, MINIMAL_LAYOUT) | nothing | `nvn: texture format ... unknown: storage size 0` never appears |
| 5.5 | texel reads and writes: `ReadTexels` (2; BC4 material textures read back into a roughness atlas, maxwell.md 2.2), `WriteTexels` (4) | `rx_nvn_read_texels` / `rx_nvn_write_texels` | nothing; the layout choice of 5.1 applies to them too | torch-lit stone blocks lit (the NXN symptom of a never-uploaded BC4) |

### Phase 6: the first frames

| # | TotK needs | Longshot now | To implement | Run signal |
|---|---|---|---|---|
| 6.1 | `ReportValue` (48) | missing | `NOP_CLEAR_BUF`, section 2 | first frames go on |
| 6.2 | `ReportCounter` (120), `ResetCounter` (4): timestamps, samples passed | `vk_replay.cpp` `NOP_REPORT_COUNTER`: written in stream order on the CPU; timestamps since the frame's present at `RX_VK_TS_SCALE` 0.1 (rule 4: dynamic resolution); samples passed read 4096 (everything visible, `RX_VK_OCC_FIXED`), the queries' counts later (`occ_reported`) | nothing first. TotK's dynamic resolution follows GPU time (maxwell.md 7.21): with 0.1 it should hold its top size; TotK reads occlusion results two updates late (1.2.1 `f_70010c3298`) to cull, which 4096 never blocks | `nvn: the game reports counter type N` (which types); the render size TotK settles on |
| 6.3 | conditional rendering (`SetRenderEnableConditional` 62, `SetRenderEnable` 78): TotK wraps nearly every clear in it (maxwell.md 1.4) | read at replay on the CPU from words written in stream order (`NOP_RENDER_COND`; `HOS_COND_RECORD` 0) | nothing (OoT gates clears the same way: "as TOTK does") | a black 3D scene = conditions read wrong |
| 6.4 | clears with partial channel masks and scissors, mid-pass (maxwell.md 1.3) | `vk_draw.cpp` `clear_color_target`: a clear pipeline for partial masks; `clear_after_draws` | nothing | `st_masked_clears` counts |
| 6.5 | `ClearBuffer` (48) on small counters | in stream order on the CPU up to 256 bytes, then on the GPU | nothing | lights switching off for a frame = order broken |
| 6.6 | `UpdateUniformBuffer` (118) between draws, per-object uniform blocks rewritten right after the submit (TotK Recomp's uniform snapshot) | data copied at record (`NV(nvnCommandBufferUpdateUniformBuffer)`); submit-time captures of written pages (rule 2), `ub_snapshot` where pools have no VRAM mirror | nothing; check `live reads` in the memory check stays near 0 | objects with another object's matrix late in the frame |
| 6.7 | `BindTexturesDeferred` (43): handles read when the submit runs | deferred binds keep the game's array and read it at submit (`nvn_p_bind_handles.src`) | nothing | black 3D (BotW's symptom of handles read at record) |
| 6.8 | depth formats D32F and D16 (TotK Recomp's census; no D24S8), R11G11B10F light target, RGB9E5 through R32UI views, sRGB views, swizzles | format classes share images (`vk_texture.cpp`), `MUTABLE_FORMAT` | nothing | — |

### Phase 7: title, menus, movies

| # | TotK needs | Longshot now | To implement | Run signal |
|---|---|---|---|---|
| 7.1 | movies (`.webm`, VP9) through `MovieRenderer`, upscaled by the Rouleau NDSR networks (compute, cooperative matrices) | `host/nn_video.c` decodes VP8/VP9; network dispatches translate with cooperative matrices (`vk_coopmat.cpp`) or fall to `vk_draw.cpp` `upscale_stub` (linear upscale); `movie_networks_slow` leaves networks out after a >40 ms few-draw frame | check the opening movie on a GPU with and without cooperative matrices; `gameplay_network` keys stay OoT's (inert) | `vk: movie upscaling uses the linear compute path`; a frozen or black movie |
| 7.2 | `Downsample` (1) | missing | section 2 | — |
| 7.3 | lines and points in UI or debug passes (`SetLineWidth 4.5`, `SetPointSize 5`) | 1 px / 1.0 | section 2 table | thin lines, missing point sprites |

### Phase 8: gameplay

| # | TotK needs | Longshot now | To implement | Run signal |
|---|---|---|---|---|
| 8.1 | GPU-written textures the CPU reads: 1x1 pick targets and 260x260 R16 grass maps through `MemoryPoolInvalidateMappedRange`, terrain normal tiles (260x260, nine levels) moved by CPU copies, BC4 read back by `ReadTexels` | `rx_nvn_invalidate` waits for the part writing the range back; `drawn_writeback.h` writes back small mip-chained targets two frames after drawing (written for the same terrain tiles); `readback_early.h`, `readback_late.h` | nothing; verify | garbled ground under baked tiles; Link in gloom in the Depths (zeros read back, TotK Recomp) |
| 8.2 | the G-buffer passes sample their own targets at the fragment's pixel (TotK Recomp check 10: 425-667 such draws a frame) | `vk_draw.cpp` `draw_hazards`: such a draw gets a pass of its own (rule 5), except a draw sampling a target it writes itself | measure the pass count in the field; TotK Recomp's `VK_EXT_attachment_feedback_loop_layout` + by-region barrier is the faster form | dark 16x14 px rectangles on the ground (stale reads), or a drop in fps with pass counts in the thousands |
| 8.3 | custom border colour (0.5, 0.5, 0.5, 0.5) for the grass interaction map | `VK_EXT_custom_border_color` with `customBorderColorWithoutFormat` (`vk_main.cpp`), else transparent black | nothing | grass flat away from Link, no cut |
| 8.4 | provoking vertex last, primitive restart 0xffff, byte indices, indirect draws (`DrawElementsIndirect` 2, `DispatchComputeIndirect` 1) | `VK_EXT_provoking_vertex` last; `NOP_PRIMITIVE_RESTART`; GPU indirect (`vkCmdDrawIndexedIndirect(Count)`) | nothing | — |
| 8.5 | the frame pipeline: TotK waits on the previous present's fence once a frame (`SyncWait` 6, `QueueFenceSync` 2) | render thread one frame ahead (`RX_VK_PRESENTS_AHEAD` 1), captures at submit | nothing | `vk: frame overlap` lines; TotK's own frame pacing (real-time mode is host work) |

### Phase 9: PC features

| # | TotK needs | Longshot now | To implement | Run signal |
|---|---|---|---|---|
| 9.1 | DLSS / FSR / XeSS on TotK's scene | `vk_temporal.cpp` replaces OoT's gameplay network dispatch (scene camera from vertex UBO 3 at 0x30/0x120, actor motion from `skin_check`, jitter from OoT's `jitter.view*` sites, `pre_bloom.h` for DLAA); never engages on TotK | a TotK hook after TotK Recomp `vk_dlaa.c`: the R11G11B10F light target right before the bloom chain's first pass, camera from the scene camera block (c4), per-object motion from the two copies of the bone/place blocks (c5, c7, c6), Halton jitter in the projection; until then the Upscaler rows hide or say "not available" for TotK | the Upscaler row's state; no DLSS line in the log |
| 9.2 | resolution and aspect beyond the console's | present scaling only; OoT's output sizes come from OoT sites (`nn_applet.c`, `game/sites`) | TotK sites for output, swapchain and scene sizes (TotK Recomp's patch sets, re-found in the Switch 2 main) | — |

## 4. NVN 2 revision: TotK (231.30 or later) against Longshot (231.40)

| What | Finding | Matters? | How to detect |
|---|---|---|---|
| API version | TotK: major `== 231`, minor `>= 30` (`main+0xc10598`); OoT needs `>= 40`; MKW's driver says 39 | no: 231.40 passes | no graphics setup at all, no `nvn: window` line |
| Proc table | TotK's 729 names lack 18 of Longshot's: `NativeImage*` (11), `TextureInitializeFromNativeImage`, `SyncInitializeFromNativeSyncHandle`, `PushDebugGroup{Static,Dynamic}`, `PopDebugGroupId`, `InsertDebugMarker{Static,Dynamic}`; TotK's `sdk` carries the NativeImage C++ API but `main` asks for none | no: additions only, and TotK references no debug-marker proc at all | — |
| Object reserved sizes | NVN keeps them within a major; Longshot's objects are its own layouts checked against the reserved size (`gpu/render/rx_nvn.h` `NVN_FITS`; `nvn_view` exactly 16 bytes) | unlikely | a die from `gw`/`in_window`, a corrupt magic (`'TEX'`, `'POOL'`, `'CMDB'`, `'WIND'`) |
| Structures the game hands in | `NVNcopyRegion`, `NVNbufferRange`, `NVNshaderData` (16 bytes; `SetShadersExt` 0x18), `NVNmappingRequest` (0x28), `NVNpackagedTextureLayout` (8), `NVNcounterData` (16), `NVNrectangle` | unlikely (same major) | dies with sizes in their text (`SetRenderTargets with %d targets`, `window with %d textures`, `virtual pool storage ...`) |
| Device properties | ids TotK queries are listed in 1.3; the values are MKW's driver's | possible for alignments | `HOS_NVN_DEVINFO_LOG=1`, compare with a TotK Switch 2 driver run under Unicorn if one ever disagrees (the driver's procs are not named in TotK's `sdk`) |
| Command memory | callbacks set and enabled but never called; `GetCommandMemoryUsed` from Longshot's estimates | only if TotK sizes something from it and fails | a die or an allocation failure after `GetCommandMemoryUsed` |
| Inline command fast path | none found by a narrow scan of `main` (2.5) | unlikely | as 2.5 |

## 5. Shaders: format and census

- Same format as OoT's: TotK's `Nin_Ounce_NVN2` archives hold NVN 2 control sections of 0xd8 bytes (magic `0x98761234`, stage
  kind at +0x56: 0 vertex, 1 fragment, 5 compute) and code areas sized at +0x44, and the device's GLSLC range (201) is the
  one TotK checks. The Switch 1 archives beside them carry 0x880-byte controls with the same magic (kind field reads 0).
- Counts by control-section hash (Switch 2 files only): `Shader/` 2,610 occurrences, `Lib/` 1,804, `Effect/` 32,374;
  17,880 distinct (10,743 vertex, 6,881 fragment, 256 compute). `material` alone has 1,970 stages (687 vertex, 1,283
  fragment) in one BNSH, keeping the Switch 1 set's 518 option names. The first build counted 23,943 programs from 27,986
  stages including the NX files (OoT notes B16).
- The census needs no TotK-specific reader: BNSH (bfsha, esetb byml), BAHS (`Lib/agl`, `Lib/gsys`, `ApplicationPackage`),
  NDSR (`Lib/Rouleau`). It needs the platform filter (0.2). `Layout2Shader/` and `Movie/` do not exist in TotK.
- The program cache and pipeline cache are keyed by stage hashes and the driver; nothing in them is OoT's. The shipped
  pipeline lists are OoT's (0.3). A TotK pipeline list comes later from play (`precompile_save.h`).

## 6. The texture layout question (5.1) in detail

Evidence: TotK's Switch 2 UI BNTX equal its Switch 1 BNTX byte for byte (1,400 of 1,400 shared textures), with the BNTX
target `NX  ` and the packaged-layout bytes `[bh,0,0,0,7,0,1,0]`; the TexToGo files keep the Switch 1 block layout
(findings.md). Longshot's swizzle is the Switch 2 hardware's (Eglantine's `NativeGobOffset`: Eglantine, an emulator in
which the game's own NVN 2 driver runs, turns it on for every Switch 2 image; DKB Recomp saw DK Bananza's files scrambled
with the Switch 1 layout and right with this one). An emulator that runs the real driver needs no rule for TotK's data;
Longshot replaces the driver, so it must do whatever the driver does with it. The `sdk` names a `ForceTegraRawSwizzling` setting (beside NvRm colour
formats), so the platform knows a Switch 1 swizzle mode; where it applies is unknown.

Steps:

1. Log, once per distinct value, the 8 bytes of `nvnTextureBuilderSetPackagedTextureLayout` and whether the packaged source
   equals the texture's storage (TexToGo) or not (BNTX). Compare with OoT's bytes on the same build (Longshot's own run): a
   difference marks the layout generation per texture and makes option A exact.
2. Look at the first frames (Nintendo logo, title, HUD icons) with `RX_VK_SHOTS` or a dump: Switch 1 data read as Switch 2
   shows each 64x8-byte GOB with its 32-byte runs at bytes 32-63 and 64-95 of every 128 exchanged: blocky noise inside
   otherwise right-coloured textures.
3. If scrambled: option A, convert packaged data at `nvnTextureInitialize` (block-linear only: not linear, not buffer
   textures), as the console's driver would at that call; or option B, a TotK-wide Switch 1 layout in the renderer (one
   switch: the `native_tiling` uniforms, `texture_tiles.h`, `texdecode/block_linear.cpp` segment table and row offsets, the
   write-back swizzle). B also covers textures TotK fills by CPU without packaged data (terrain ASTC arrays) if the console
   runs TotK's textures in the Switch 1 mode; A covers them only if TotK converts those itself. The terrain arrays and the
   grass map tell which: right with A means A.
4. GPU-rendered targets live in `VkImage`s and are unaffected, except their write-back into guest memory, which follows the
   same choice.

## 7. TotK behaviours TotK Recomp had to handle, against Longshot's design

| Behaviour (TotK Recomp) | Longshot | Verdict |
|---|---|---|
| Uniform snapshot: per-object blocks rewritten right after the submit (`vk_usnap.c`) | submit-time captures of every written page (rule 2), `ub_snapshot` where pools have no mirror | covered |
| Inline uniform updates between draws (`op_update_ub` overlay) | data copied at record, written in GPU order at replay | covered; performance unmeasured on TotK's terrain |
| Occlusion queries never block; not ready counts as visible | samples passed read 4096 at record, query counts applied later (`occ_reported`, `RX_VK_OCC_FIXED`) | covered |
| Conditional clears on counters, timestamp counter word 0 | conditions read at replay from words written in stream order | covered (OoT and MKW use the same idiom) |
| GPU-written textures read by the CPU (pool invalidate, small-target fence write-back, `ReadTexels`) | `rx_nvn_invalidate`, `drawn_writeback.h`, `readback_*`, `rx_nvn_read_texels` | covered by design; verify grass map, pick, terrain tiles |
| Texture pool offsets above 2 GiB | 64-bit offsets throughout; the Switch 2 heap needs them up to 4.4 GiB | covered on Longshot's side (2.2) |
| Feedback loops in the G-buffer passes | a pass of its own per such draw (`draw_hazards`) | correct; possibly slow (8.2) |
| Masked and scissored clears | clear pipeline (`clear_color_target`) | covered (TotK Recomp still skips them) |
| Custom border colour 0.5 | `VK_EXT_custom_border_color` | covered where supported |
| Provoking vertex last | `VK_EXT_provoking_vertex` | covered |
| Point size 5, line width 4.5 | 1.0 / 1 px | to do (minor) |
| Dynamic resolution from GPU timestamps | timestamps scaled 0.1 from the present | covered; check the size TotK holds |
| Frame ahead (`sync_ahead`) | render thread one frame ahead, captures | covered differently |
| The swapchain and resolution path (patch-page sites for output, swapchain and scene sizes; FSR 1 on the present; aspect overlays) | present scaling; OoT's output sites | to do with TotK sites (9.2) |
| HDR from the tonemap's float target (`vk_hdr.c`) | OoT's HDR Native / PsychoV35 path | to do for TotK; answer SDR first (3.2) |
| DLAA / DLSS / FSR before the bloom (`vk_dlaa.c`) | OoT network replacement | to do (9.1) |

## 8. OoT-specific code to gate

| File, function | What it does | Effect on TotK | Action |
|---|---|---|---|
| `host/nvn_native.c` `made_desc`, `host/scene_format.h` `hos_scene_format` | R11G11B10F 2D targets answered and made RGBX16F under PsychoV35 | changes sizes and formats of TotK's light target; TotK aliases it through R32UI views | gate on OoT (OoT notes H5) |
| `host/nvn_native.c` `shadow_slot_layout`, `host/shadow_slot.h` | square one-level D32F 385-1920 answered the next 384-step's storage | may match TotK's shadow maps and grow its render-target heap | gate on OoT, measure for TotK (H4) |
| `host/nvn_native.c` detached window (`hos_site_present_window_made`, `..._pre_acquire`, owner +0x70/+0xc0/+0xc8) | OoT's output preview | inert without its sites | leave |
| `host/nvn_native.c` `devinfo[1] = 40` | OoT's minor | TotK accepts | leave (H3) |
| `gpu/vk/vk_draw.cpp` keys `5fa56485a6b07619` (AMD no-opt cloth), `dc5db6b9f2ab0da3` (Quadro BC4 split), `73320e720a317817` (exposure log) | OoT program special cases | inert | leave |
| `gpu/vk/vk_draw.cpp` skip list default `53509044401d78d2` | agl BC4 noise volumes without views | TotK's agl encoder likely has another key | make the rule key-free (4.4) |
| `gpu/vk/vk_draw.cpp` `gameplay_network`, `upscale_stub`'s RGB9E5/R11G11B10F gameplay fallback | OoT's upscale networks | inert; the movie rules apply to Rouleau | leave, verify movies (7.1) |
| `gpu/vk/vk_shader.cpp` `kDekuWebVertexCode` | NVIDIA inlining for one OoT program | inert | leave |
| `gpu/vk/vk_shader.cpp` + `eden/.../ir_opt/lens_eye_pass.h` `LensEyePass` | rewrites a fragment program recognised by its constants (1.26984131, 16:9 terms) and its vertex ring | a false match in TotK is unlikely but silent | gate on OoT |
| `gpu/vk/vk_shader.cpp` noperspective outputs written times w | every program (OoT's AMD water fix) | applies to TotK | leave, watch screen-space passes |
| `gpu/vk/vk_temporal.cpp`, `vk_dlss.cpp`, `vk_fsr4.cpp`, `vk_xess.cpp`, `temporal_jitter.h`, `pre_bloom.h`, `dlss_actor.h`, `hidden_mesh.h` | the temporal chain on OoT's network | inert | hide the Upscaler rows for TotK until 9.1 |
| `gpu/vk/sim_turf_*`, `vk_world_layer.cpp`, `program_hooks.h` | mod features fed by the game side | inert without the game side's data | leave |
| `builder/crates/build-assets/src/census.rs` | both platforms' shaders | Switch 1 stages translated as SM86 | filter (0.2) |
| `build-assets/src/pipelines.rs` shipped lists | OoT pipelines | time only | ship none (0.3) |

## 9. Run checklist

Before the first run: 0.1-0.4 and 6.1 (`ReportValue`). Then, in the log:

1. `nvn: native NVN layer: 429 procs`, `nvn: native NVN device`, depth mode and window origin lines.
2. `is not implemented`: only `ReportValue` (until fixed), `SetColorReduction*`, `Downsample` may appear; anything else is a
   census miss.
3. `nvn: window of N textures ... WxH format F`: the output TotK chose.
4. Boot logo and title: right, or scrambled in 32-byte runs (section 6). The packaged-layout bytes logged.
5. `nvn: the game reports counter type N`: which counters TotK reads.
6. `vk: draws of program ... left out`, `vk: a wait not met in replay order`, `vk: a draw ... a pass of its own` counts.
7. Prepare and first start: program counts near 17.9k distinct stages, no NX stages, `driver_faults` empty.
8. Debug switches that help: `HOS_NVN_STRICT=1`, `HOS_NVN_DEVINFO_LOG=1`, `HOS_NVN_LOG_OBJECTS=1`, `HOS_NVN_LOG_VMAP=1`,
   `HOS_NVN_WATCH_RT=<guest>`, `RX_NVN_WATCH_TEX=<w>x<h>`, `RX_VK_DUMP`, `RX_VK_SHOTS`.

## Appendix A: NVN procs TotK references (reference sites, approximate)

| Object | Procs (sites) |
|---|---|
| DeviceBuilder (2) | SetDefaults 1, SetFlags 1 |
| Device (9) | GetImageHandle 12, GetInteger 26, GetTexelFetchHandle 1, GetTextureHandle 89, GetTimestampInNanoseconds 4, InstallDebugCallback 1, RegisterFastClearColor 2, SetDepthMode 1, SetWindowOriginMode 1 |
| QueueBuilder (9) | GetQueueMemorySize 2, SetCommandMemorySize 2, SetComputeMemorySize 2, SetControlMemorySize 2, SetDefaults 2, SetDevice 2, SetFlags 2, SetPrimaryQueue 1, SetQueueMemory 2 |
| Queue (8) | FenceSync 2, Finalize 5, Finish 8, Flush 18, Initialize 2, PresentTexture 2, SubmitCommands 5, WaitSync 1 |
| CommandBuffer (85) | AddCommandMemory 11, AddControlMemory 11, Barrier 204, BeginRecording 12, BindBlendState 9, BindChannelMaskState 11, BindColorState 9, BindDepthStencilState 9, BindImage 23, BindMultisampleState 2, BindPolygonState 9, BindProgram 43, BindStorageBuffer 125, BindTexture 326, BindTexturesDeferred 43, BindUniformBuffer 415, BindVertexAttribState 152, BindVertexBuffer 82, BindVertexStreamState 155, CallCommands 29, ClearBuffer 48, ClearColor 38, ClearDepthStencil 13, ClearTexture 2, CopyBufferToBuffer 1, CopyBufferToTexture 1, CopyTextureToBuffer 1, CopyTextureToTexture 5, DispatchCompute 33, DispatchComputeIndirect 1, **Downsample 1**, DrawArrays 14, DrawArraysInstanced 1, DrawElements 136, DrawElementsBaseVertex 12, DrawElementsIndirect 2, DrawElementsInstanced 20, EndRecording 14, Finalize 12, GetCommandMemoryUsed 13, GetControlMemoryUsed 13, Initialize 11, PushComputeConstants 1, ReportCounter 120, **ReportValue 48**, ResetCounter 4, SetAlphaRef 2, SetBlendColor 9, **SetColorReductionEnable 2**, **SetColorReductionThresholds 2**, SetCommandMemoryCallbackEnabled 10, SetComputeOverlapMode 2, SetConservativeRasterEnable 2, SetDepthBounds 2, SetDepthClamp 8, SetDepthRange 19, SetDepthRanges 2, SetLineWidth 4, SetMemoryCallback 11, SetMemoryCallbackData 11, SetPatchSize 1, SetPointSize 8, SetPolygonOffsetClamp 9, SetPrimitiveRestart 7, SetRasterizerDiscard 2, SetRecordingMode 7, SetRenderEnable 78, SetRenderEnableConditional 62, SetRenderTargets 15, SetSampleMask 2, SetSamplerPool 2, SetScissor 19, SetScissors 2, SetShaderScratchMemory 2, SetStencilMask 9, SetStencilRef 9, SetStencilValueMask 9, SetTexturePool 2, SetTiledCacheAction 10, SetTiledCacheTileSize 5, SetViewport 18, SetViewports 2, SignalEvent 1, UpdateUniformBuffer 118, WaitEvent 1 |
| MemoryPoolBuilder (4) | SetDefaults 22, SetDevice 20, SetFlags 22, SetStorage 22 |
| MemoryPool (9) | Finalize 7, FlushMappedRange 149, GetBufferAddress 17, GetFlags 185, Initialize 21, InvalidateMappedRange 54, Map 6, MapVirtual 1, SetDebugLabel 2 |
| BufferBuilder (3) | SetDefaults 30, SetDevice 32, SetStorage 31 |
| Buffer (8) | Finalize 31, FlushMappedRange 4, GetAddress 247, GetMemoryOffset 1, Initialize 31, InvalidateMappedRange 2, Map 9, SetDebugLabel 4 |
| TextureBuilder (22) | GetFlags 3, GetStorageAlignment 18, GetStorageClass 3, GetStorageSize 23, GetZCullStorageSize 2, SetDefaults 30, SetDepth 13, SetDepthStencilMode 12, SetDevice 32, SetFlags 16, SetFormat 29, SetHeight 13, SetLevels 14, SetPackagedTextureData 4, SetPackagedTextureLayout 1, SetSamples 13, SetSize2D 16, SetStorage 19, SetStride 13, SetSwizzle 12, SetTarget 29, SetWidth 13 |
| TextureView (10) | GetLayers 1, GetLevels 1, GetTarget 1, SetDefaults 59, SetDepthStencilMode 1, SetFormat 4, SetLayers 29, SetLevels 35, SetSwizzle 26, SetTarget 5 |
| TexturePool (2) | Initialize 1, RegisterTexture 15 |
| Texture (20) | Finalize 11, FlushTexels 4, GetDepth 3, GetFlags 11, GetFormat 3, GetHeight 8, GetLevels 2, GetMemoryOffset 1, GetMemoryPool 1, GetSamples 2, GetStride 2, GetSwizzle 2, GetTarget 5, GetViewOffset 1, GetWidth 10, Initialize 17, InvalidateTexels 1, ReadTexels 2, SetDebugLabel 7, WriteTexels 4 |
| SamplerBuilder (10) | SetBorderColor 2, SetCompare 3, SetDefaults 5, SetDevice 5, SetLodBias 2, SetLodClamp 2, SetMaxAnisotropy 3, SetMinMagFilter 4, SetReductionFilter 2, SetWrapMode 4 |
| SamplerPool (2) | Initialize 1, RegisterSampler 3 |
| Sampler (11) | Finalize 4, GetBorderColor 1, GetCompare 1, GetLodBias 1, GetLodClamp 1, GetMaxAnisotropy 1, GetMinMagFilter 1, GetReductionFilter 1, GetWrapMode 1, Initialize 5, SetDebugLabel 3 |
| ProgramBuilder (3) | SetDefaults 5, SetDevice 5, SetShaders 5 |
| Program (5) | Finalize 5, Initialize 5, InitializeFromBuilder 5, SetShaders 5, SetShadersExt 1 |
| WindowBuilder (6) | SetDefaults 2, SetDevice 2, SetNativeWindow 2, SetNumActiveTextures 2, SetPresentInterval 2, SetTextures 2 |
| Window (6) | AcquireTexture 2, Finalize 1, Initialize 2, SetCrop 2, SetNumActiveTextures 1, SetPresentInterval 3 |
| Sync (3), EventBuilder (2), Event (2) | Sync Finalize 1, Initialize 3, Wait 6; EventBuilder SetDefaults 2, SetStorage 2; Event Initialize 2, Signal 3 |
| State objects (32) | BlendState SetBlendEquation/SetBlendFunc/SetBlendTarget/SetDefaults 8 each; ChannelMaskState SetChannelMask 10, SetDefaults 1; ColorState SetAlphaTest 2, SetBlendEnable 8, SetDefaults 8, SetLogicOp 8; DepthStencilState SetDefaults 1, SetDepthFunc/SetDepthTestEnable/SetDepthWriteEnable/SetStencilFunc/SetStencilOp/SetStencilTestEnable 8 each; MultisampleState SetAlphaToCoverageEnable/SetDefaults/SetMultisampleEnable/SetSamples 1 each; PolygonState SetCullFace/SetFrontFace/SetPolygonMode/SetPolygonOffsetEnables 8 each, SetDefaults 1; VertexAttribState SetDefaults 5, SetFormat 4, SetStreamIndex 3; VertexStreamState SetDefaults 3, SetDivisor 2, SetStride 3 |

The four in bold are the ones `impls[]` lacks. Everything not in this table (the other 453 slots of the 726) has no
reference in `main` outside `nvnLoadCProcs`.
