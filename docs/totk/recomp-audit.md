# TotK Recomp's fixes against TotK NS2E: the audit

Every fix TotK Recomp (`D:\git\totk-pc-recomp`, the Switch 1 port, MIT, at 95d97d4) records, checked against this fork
on `main` f588494a7 (2026-12-10). Four sources, swept whole:

| Source | Rows | a covered | b not needed | c gap (incl. c?) |
|---|---:|---:|---:|---:|
| `docs/agents/symptoms.md` (54 rows, plus S55 for the Depths ground) | 55 | 36 | 10 | 9 |
| `docs/maxwell.md` (sections 1-7, 114 rows; section 7 repeats rows of 1-5) | 114 | 89 | 16 | 9 (7 distinct) |
| `recomp/patches-v143.txt` (176 sites in 43 rows, plus the spin list and the one hook) | 43 | 25 | 4 | 14 |
| Renderer fix commits (583 candidates by keyword; 50 rows for the ones that fix the renderer) | 50 | 25 | 15 | 10 |
| Host and game fix commits (383 candidates; about 110 fixes in 53 rows) | 53 | 26 | 18 | 9 |

Status: **a** covered here (where), **b** not needed here (why), **c** a gap that applies (a port plan), **c?** not
decidable from code alone (what a run must show). Impact: 1 crash or hang, 2 missing or broken rendering, 3 wrong
gameplay, 4 visual quality, 5 performance, 6 other. Addresses are Switch 1 1.4.3 `main+` unless marked S2 (`f_8…`,
`0x8…`, this fork's guest layout). Most of the Maxwell rows are covered because the shaders go through Eden's
recompiler, which already carries yuzu's handling of them, and because NVN 2 is replayed command by command.

The source tables (parts 1-5 below) were written by five read-only sweeps, one per source, each checked in the fork's
code. Six rows of part 3 were first judged on an older checkout and are corrected here to **a** (fix/dynres,
fix/handmouse and fix/shadowq ported them): P012, P019, P031, P032, P034, P043.

## The gaps, ranked by what a player meets

One row per fix; the IDs point into the parts below, where each source's row has its own detail. The Depths ground on
AMD (issue #9; TotK Recomp 05f3643; R001, S55) is on `fix/depthground` and left out of the batches.

| Rank | Gap | Rows | Impact | Vendor | Port plan, in short |
|---:|---|---|---|---|---|
| 1 | **Recall and Ultrahand target guards**: the optional reference at obj+0x6b0 holding all ones, and the target read from a stale holder (random crashes during an ability pick; now reachable since fix/ultrahand made the pick work) | P035, P036, S41, H003, H004 | 1 | any | The S2 counterpart of 1.4.3 main+0x1bd0138 among the callers of the link function `f_8018d6ac`; a `replace` site at the target load reusing `host/totk_pick.c`'s check, the null test widened to null-or-negative. **Batch 1** |
| 2 | **Model scene report row guard**: gsys::ModelScene::calcGPU_ follows a report handle with no bound (crash while using Ultrahand or aiming) | P037, S43, H005 | 1 | any | Find the per-object loop in the S2 main; send a handle below -1 or a row index >= 0x8000 to the game's own handle reset. **Batch 1** |
| 3 | **`GetCommandMemoryUsed` after CallCommands**: the fork counts a called recording's bytes as used (Switch 1: a renderer heap crash near Zora's Domain, traced by MacNativeGames) | R002 | 1 | any | `host/nvn_native.c` `inline_recording`: a call adds no command memory and 24 B of control memory per handle; a copy adds the recording's size. Game-free test over the counters. **Done 2026-12-10** (`73b10a66b`, docs/totk/branch-batch2.md) |
| 4 | **Charged spear hits above 60 fps**: the attack's hit list fills and a stale slot reaches the hit handler | P006, H002 | 1 | any | Reproduce at 120 fps first (the lifted code may read a mapped stale slot without faulting); then find the hit-record insert from the 1.4.3 function's shape |
| 5 | **Dual-source blending**: SRC1 blend factors are mapped but Eden is never told, so the shader has no second output | M060, M105 | 2 (c?) | any | Count pipelines with SRC1 factors in a run; if any, set `RuntimeInfo.dual_source_blend` in `gpu/vk/vk_shader.cpp` and key the program variant on it **Not reached** (fix/renderstate census, 3 runs at Lookout Landing, 200 s each: no draw blends with an SRC1 factor; fix/batch2 found none either): left as is ([branch-renderstate](branch-renderstate.md)) |
| 6 | **Alpha test**: `nvnColorStateSetAlphaTest` is stored, `SetAlphaRef` does nothing, Eden's `alpha_test_func` is never set (TotK has 2 call sites) | M061 | 2 (c?) | any | Log draws with a function other than ALWAYS; if any, record the ref in `host/nvn_native.c` and pass function and ref to Eden (program variant) **Not reached** (the same census: no draw with an alpha function other than ALWAYS): left as is ([branch-renderstate](branch-renderstate.md)) |
| 7 | **Depth read as data through a linear sampler**: blended depths at object edges (halos, positions in mid-air) | R004 | 2 | any | Check a frame dump first; then a nearest-filter variant of the slot's sampler for non-compare depth reads (`gpu/vk/vk_draw.cpp`) **Ported on fix/renderstate** (6 programs read the scene depth or its 320x180 / 160x90 / 192x192 reductions through LINEAR_MIPMAP_LINEAR samplers; now nearest, `RX_VK_DEPTH_DATA_LINEAR=1` off, `RX_VK_DEPTH_DATA_AB=<n>` alternating). The A/B at a still pose measured no difference above the frame-to-frame noise ([branch-renderstate](branch-renderstate.md)) |
| 8 | **Tenbez Shrine launchers above 60 fps** (`SpeedForOunce` tuned at 60; the ball lands short at 90-120) | P041, H018 | 3 | any | **Ported on fix/gameplay60** (branch-gameplay60.md): `totk.shutterSpeed` at `f_826cd03c+0x60`, the Ounce node's value times fit(r)/fit(0.5) above 60; placed, unit-tested, not reached in a run (hand check in the shrine) |
| 9 | **Camera stays close after aiming with the mouse** (orbit state not kept on the way back from aiming) | P018 | 3 | any | **Ported on fix/gameplay60** (branch-gameplay60.md): `totk.orbitState` at `f_803551d8+0x628` (the code is 1.4.3's), 4 -> 3 seen in run gp60-camA3; the latched close-up not reproduced (hand check in the open) |
| 10 | **Grass cut at Grass range 200 %**: the grown cut map may not be written back to the CPU | H050 | 3 (verify) | any | **Checked, not needed by sight (fix/quality)**: cut grass stays cut at 200 % as at 100 % (runs q-g200b, q-g100b); this fork reads GPU results back on the game's invalidates with no 64 KiB limit. The cut sound per swing: a hand check by ear |
| 11 | **Chinese and Korean shared fonts are empty** (`host/nn_applet.c` pl gives a 0-byte font) | H015 | 3 (verify) | any | **Checked, not needed (fix/quality)**: zh-Hans and ko runs draw the title, HUD and inventory text right; the Switch 2 RomFS has its own CJK fonts (`Font/Font_CNzh`, `Font_KRko`, `Font_TWzh`) |
| 12 | **Temporal AA point and motion**: ~~the engine runs after fog and particles~~, ~~no reactive mask~~, ~~depth taken after faded foliage~~ (all on `fix/taa2`, branch-taa2.md); camera-only motion (trails behind characters) still open | S23, S24, S25, R036, R037, R038 | 4 | any (FSR 3.1 on AMD checked) | Done on `fix/taa2`: the effects point after the composite, the reactive mask from the post-composite transparents, the early depth. Left: per-object motion (`vk_mvobj_*`, R038) |
| 13 | **Wide lines and point size**: `SetLineWidth` (the game asks for 4.5) and `SetPointSize` are ignored | M057, M058, M107 | 4 | any | Record both; `vkCmdSetLineWidth` with `wideLines`, Eden's `fixed_state_point_size` **Lines ported on fix/renderstate** (one program, a 144x144 line strip at 4.5 and 2.25, now drawn that wide). **Point size: reached, not ported**: program `cfefe632712e28b2` draws points (65536+ in 200 s) into a half-size 3-target buffer with the state's size 5 and a shader that writes none (1 px here); needs a program-variant answer for the size (`vk_shader.h` Answer) ([branch-renderstate](branch-renderstate.md)) |
| 14 | **Logic ops and DST_ALPHA on RGBX targets** never reach the pipeline / read the stored alpha | M062, M066 | 4 (c?) | any | Count them in a run; then `logicOpEnable` in the pipeline key; DST_ALPHA to ONE on X formats **Not reached** (fix/renderstate census: no logic op other than COPY, no DST_ALPHA / ONE_MINUS_DST_ALPHA / SRC_ALPHA_SATURATE on an RGBX / BGRX target): left as is ([branch-renderstate](branch-renderstate.md)) |
| 15 | **Puddles and water flicker** (the volume mask's top face ties with the surface depth) | R035, S18 | 4 (verify) | any | Look at a pond with and without TAA; if it flickers, a depth bias toward the viewer on the volume-mask draws. **fix/quality: not checked**, no water reached by scripted input from the test saves (branch-quality.md section 3); needs a save beside a pond |
| 16 | **Load-dependent quality** lowers the LOD under load | P001 | 4 | any | **Ported (fix/quality)**: `totk.lodSteady` (`f_806dbc00`+0x90, `floor_u32` w10 to 9) and the Graphics > Detail row Steady detail (`HOS_TOTK_LOD_STEADY`), off by default |
| 17 | **DLSS / FSR 4 / XeSS auto exposure** on TotK's pre-bloom input: distant Depths blocks flash | R039, S21 | 4 | NVIDIA, FSR 4, XeSS | **Ported as an option (fix/quality)**: the Upscaler row Fixed upscaler exposure (`upscaler_fixed_exposure`, off) leaves out DLSS's, FSR 4's and XeSS's auto exposure on TotK's pre-bloom input; unrun here (no NVIDIA, no FSR 4 build). FSR 4 and XeSS do not take TotK's pre-bloom input in SDR at all (HDR context only for native PQ) |
| 18 | **D16 shadow compares**: the reference not rounded to 16 bits | R005 | 4 (low) | driver | Round Dref for D16 views in Eden's image compare emit, only if a stripe is seen **Not needed so far**: no stripe or acne in the fix/renderstate runs' shots (Lookout Landing, daylight, sun shadows on the ground and on Link), as branch-shadows found ([branch-renderstate](branch-renderstate.md)) |
| 19 | **Native zstd for 6fc84352**: done on fix/perf (branch-perf.md): `zstd.frames` at `f_803a8de0`, the static-context caller, in-place calls and refused frames left to the game's decoder; HOS_ZSTD_CHECK: 40,960 decodes, 0 differed, 4x faster than lifted | P029, H032 | done (fix/perf) | any | Merge fix/perf |
| 20 | **GPU memory blocks allocated on the render thread**: done on fix/perf (branch-perf.md): the headroom thread in `vk_vma.cpp` (RX_VK_HEADROOM); frames over 22 ms after the world 15-23 a run to 0-1 on the RX 9070 XT. Host memory types (readback, type 3) not covered | S54 | done (fix/perf) | AMD most | Merge fix/perf |
| 21 | **Demoted pixels keep running**: every KIL is a demote, never a terminate (alpha-tested foliage costs on AMD) | R011 | 5 | AMD most | An Eden IR pass: `OpTerminateInvocation` where no derivative or implicit-LOD sample follows |
| 22 | **Spin waits**: a host core at 100 % while the game spins (857 SVC-free loops) | S38, H001 | 5 (verify) | any | One LLVM check that load PRE cannot move a poll's reload out of the loop; then checkpoints at the loops if it can |
| 23 | **Save commit on the game's thread** (95-135 ms at each save on Switch 1's port) | H024 | 5 (measure) | any | Measure the commit time; if over a frame, publish on a worker |
| 24 | **Feedback-loop pass splits**: cost unmeasured | M103 | 5 (measure) | any | Count passes a frame in the field |
| 25 | **Mouse on the other cameras** (scope, horse, lock-on, climbing, wakeboard, dialogue) | P021-P028 | 6 | any | **Done on fix/cameras** ([branch-cameras.md](branch-cameras.md)): 46 per-camera stick and angle sites like `totk.aim*`, one table-driven `camera_load`; the three watch-only loads (lock-on's input test, the waterfall's height, HorseLockOnEmpty) stay stick input as on Switch 1 |
| 26 | **Free camera** | P042 | 6 | any | **Done on fix/cameras**: `totk.freeCamera` before the component-link load in the camera update (`f_80700120+0x274`), the overrides +0x180/+0x198 and up offset as TotK Recomp's `freecam.c`; on with the Debug tab's Free camera row (off by default); no lock stage |

Batch 1 (ranks 1 and 2: the crash guards) is done on `fix/guards` ([branch-guards.md](branch-guards.md)): both sites
found in the Switch 2 main (`f_81c69a2c+0x90`, `f_8049a2dc+0x34c`), guarded, tested game-free. Runs: the report guard
catches a planted bad handle and WoE's row index while aiming a bow; without it the game did not fault there in this
port (the far read lands in guest space read as zeros). The ability site was not reached by a script (no target under
Ultrahand) and waits for a hand check.

Batch 2 (ranks 3-7) on `fix/batch2` ([branch-batch2.md](branch-batch2.md)): rank 3 ported with a game-free test (the game
calls recordings 16.8 million times in 170 s; Zora's Domain left for a hand check); rank 4's site found in the Switch 2
main (`f_82a039c0`) and guarded, the charged spear left for a hand check; ranks 5 and 6 not reached in a census run
(`RX_VK_CENSUS=1`: 0 draws); rank 7 reached (6 programs sample depth as data through a linear filter), ported on
`fix/renderstate`.

## 1. `docs/agents/symptoms.md`


Source: `D:\git\totk-pc-recomp\docs\agents\symptoms.md` (54 rows: graphics 25, timing 8, threads 10, device lost 7,
memory 4) plus S55, the Depths terrain row the brief asked for. The fork was checked on **`main` (f588494a7)** with
`git grep`/`git show main:`. Status: a = covered here, b = not needed, c = a gap that applies, c? = undecided.
Impact: 1 crash/hang, 2 missing/broken rendering, 3 gameplay, 4 visual quality, 5 performance, 6 other.
"19c9b64" is TotK Recomp's first import, where several of its early fixes already are.

| ID | Source ref | Symptom | Status | Where / why | Port plan (files; vendor) | Impact |
|---|---|---|---|---|---|---|
| S01 | symptoms.md:13; `vk_memory.c`/`vk_texture.c` write-watched mirrors (19c9b64) | magenta/brown/stale textures, caves or sky wrong (CPU-filled, no flush) | a | Write watch on guest pages (`host/nvn_native.c` `hos_gpu_track`) and submit-time captures; branch-world: the CPU-filled terrain ASTC arrays, sky and caves right | - | 2 |
| S02 | :14; `TOTK_WB_MERGE` e2fdb5b | rain only splashes, waterfall mist blinks (write-back copies GPU range over CPU-spawned particles) | a | `gpu/vk/vk_memory.cpp`: the write-back copies only words that differ from the pool's shadow and skips pages the CPU wrote since (`cpu_words`, the shadow "forget", comment near the late-pages fix). Rain itself has never been seen in a run (branch-qa) | Check on a rain save | 2 |
| S03 | :15; `vk_texture.c` `vk_texture_write_back_small`, `nvn_ext.c` `nvn_pool_invalidate` (0beafeb) | cut grass stays up, fire does not spread | a | `rx_nvn_invalidate` (vk_replay.cpp) waits for the write-back; `drawn_writeback.h`, `readback_early/late.h`; branch-world world-4: cut grass gone. Fire spread not checked | - | 3 |
| S04 | :16; `nvn_api_cmd.c` Bind*Deferred, `vk_exec.c` `resolve_target`, `nvn_api_obj.c` compare (19c9b64) | black scene, black dialog background or loading map | a | Deferred binds read at submit (`nvn_p_bind_handles`, renderer plan 6.7); 3D targets get 2D slice views (`vk_texture.cpp`, 2D_ARRAY_COMPATIBLE); `nvnTextureCompare` memcmps the whole descriptor, swizzles included (`host/nvn_native.c`) | - | 2 |
| S05 | :17; `vk_pipeline.c` `target_wmask` (19c9b64) | lime silhouettes, rectangles in the sky | a | `target_write_mask` (`gpu/vk/draw_key.h`, used by vk_draw.cpp): no write mask for a target the fragment shader leaves unwritten | - | 2 |
| S06 | :18; `vk_exec_draw.c` feedback, `TOTK_FEEDBACK` (19c9b64) | dark/magenta 16x16 blocks, missing characters | a | `vk_draw.cpp` `draw_hazards`: a draw sampling its own targets gets a pass of its own. TotK Recomp's feedback-loop layout is faster (renderer plan 8.2) | Optional perf: `VK_EXT_attachment_feedback_loop_layout` in vk_draw.cpp; any | 2 |
| S07 | :19; `vk_exec_draw.c` `ssbo_slot` (19c9b64) | tile rectangles (storage buffers in the wrong slot order) | b | A Ryujinx binding-order bug; Eden's recompiler tracks each storage buffer by its constant-buffer address and Longshot binds by that descriptor | - | 2 |
| S08 | :20; `vk_exec_draw.c` `restart_for` (19c9b64) | streaks on cliffs, stretched characters | a | Primitive restart replayed (`NOP_PRIMITIVE_RESTART`, vk_replay.cpp); integer attributes typed for Eden (`vk_shader.cpp` `AttributeType` from the NVN format) | - | 2 |
| S09 | :21; `vk_memory.c` `vk_mem_mirror_seal` 0f2cc10 | huge stretched slabs in the Depths (mirror sealed before the CPU write landed) | b | A race in TotK Recomp's shadow-to-mirror copy under sync_ahead. Longshot's mirrors are filled from submit-time captures on the GPU timeline (`vk_memory.cpp` `msync_pass_add`), with no CPU-side seal. If slabs are ever seen, `mem_check.h` is the verify tool | - | 2 |
| S10 | :22; record-time index widening (known risk) | garbage geometry on title/load screens (8-bit indices) | a | Native `VK_INDEX_TYPE_UINT8_EXT` (`vk_main.cpp` `index_uint8`, vk_draw.cpp). No CPU widening; a device without it skips the draw | - | 2 |
| S11 | :23; known open risk (masked clears skipped) | black tiles, masks not cleared | a | `vk_draw.cpp` `clear_color_target`: a clear pipeline for partial channel masks and scissors (renderer plan 6.4) | - | 2 |
| S12 | :24; known open risk | garbage in feedback effects at first use (images start undefined) | a | `vk_texture.cpp` image creation: colour and depth images cleared to zero (vkCmdClearColorImage / ClearDepthStencilImage after the UNDEFINED barrier) | - | 2 |
| S13 | :25; `vk_exec_draw.c` `prepare_draw` (19c9b64) | empty clouds/fog for the session (one-shot draw skipped while its pipeline built) | a | `gpu/vk/no_stutter.h` `decide` (fix/nostutter): a draw is left out only if a later frame makes it again; compute dispatches wait; GPL libraries link at once | - | 2 |
| S14 | :26; c0 driver constants (translator) | fog that never parts, flicker in tile rows | a | `vk_shader.cpp`: driver constants replaced (`ReplaceConstant` BaseInstance/BaseVertex/DrawID) through Eden's constant-propagation pass | - | 2 |
| S15 | :27; translator output defaults | no sun shadows (unwritten outputs read as 0, not (0,0,0,1)) | a | Eden's `EmitPrologue` `DefaultVarying` (`eden/.../backend/spirv/emit_spirv_special.cpp`) | - | 2 |
| S16 | :28; view type | one flat ambient colour (1-layer array sampled as 2D) | a | `vk_draw.cpp`: view type from Eden's `Shader::TextureType` for each binding | - | 2 |
| S17 | :29; origin mode | upside-down text | a | `nvnDeviceSetWindowOriginMode` stored and followed by the vertex conversion (`host/nvn_native.c`, renderer plan 1.4) | - | 2 |
| S18 | :30; `vk_pipeline.c` `vk_pipeline_volume_bias` cc84958 | puddles flicker with the camera still (water volume mask LEQUAL against quarter-size depth) | c? | No volume bias in the fork. The cause is precision in the game's own passes, so it likely applies; the fork has not looked at water yet (branch-world, branch-taa) | First a capture of a still puddle (region mean over frames). If it flickers: find the volume draw by its shape (top face, LEQUAL, quarter-size depth) and give it a depth bias toward the viewer in `vk_draw.cpp` dynamic state, gated on TotK's build id; any vendor | 4 |
| S19 | :31; `vk_dlaa.c` `vk_dlaa_camera_copied` 121b4fd | DLAA: low-angle water flickers with a ~3-frame period | a | fix/taa e388cb828/1401b35c2: the jitter goes into the GPU's copies of the scene camera block (`vk_draw.cpp` `uniform_range`, `gpu/vk/totk_taa.h`). Low-angle water not yet looked at (branch-taa "left" 1) | Check at a pond with `RX_VK_TOTK_TAA_DEBUG=alternate` | 4 |
| S20 | :32; `vk_dlaa.c` `cam_offset` 121b4fd | DLAA: world behind the inventory smears (off-centre projection taken as jitter) | b | The fork never reads a jitter back from a block: it adds its own phase to blocks `camera_block` takes for the scene camera, and passes the engine its own phase. Inventory open/close right in run taa-move-fsr | - | 4 |
| S21 | :33; `dlss_fixed_exposure` efb8962 | DLSS: distant fogged blocks in the Depths flash darker/lighter | c | **fix/quality: an option** (Fixed upscaler exposure, off; DLSS, FSR 4, XeSS). Before: `vk_dlss.cpp` created the feature with `AutoExposure` whenever `hdr`, which `temporal_hdr_input()` makes true for TotK's pre-bloom linear input | In `vk_dlss.cpp` feature creation: no AutoExposure for TotK's pre-bloom input (a fixed exposure of 1.0 or a pre-exposure), a setting like `dlss_fixed_exposure`; NVIDIA. FSR 3.1 also computes its own exposure (`vk_fsr3.cpp`): check the Depths on AMD | 4 |
| S22 | :34; `vk_texture.c` `vk_texture_by_id` (19c9b64) | flicker / a texture swapped with a similar one (newest picked at shared storage) | b | Textures resolve through the game's registered texture-pool descriptor (`RegisterTexture` queued with the submits, renderer plan 2.6), not by storage address | - | 2 |
| S23 | :35; `vk_dlaa.c` `effects_point` 40c0071 | DLAA: dust and particles in fog vanish or smear; fog looks processed | a (`fix/taa2`) | The engine runs at the effects point: the first single-target draw with the scene depth after the composite without depth, before the transparents `64d2638b9957bc92` (`totk_taa.h` `effects_draw`, `vk_temporal.cpp` `temporal_pre_bloom`), once it has held 60 frames; the particles are drawn over its picture unjittered. `RX_VK_TOTK_TAA_POINT=bloom` gives the old place (branch-taa2.md) | - | 4 |
| S24 | :36; `vk_dlaa.c` `effects_point` (composite wait) | DLSS/FSR with particles after: white dotted outline along ridges against the sky | a (`fix/taa2`) | The effects point waits for the composite without depth (7bd579d's rule, the default with every engine); `RX_VK_TOTK_TAA_POINT=lighting` is the point before it, for a check at night | - | 4 |
| S25 | :37; `vk_dlaa.c` effects_point by the lighting's depth | DLAA: picture flickers frame to frame (effects order changes, Ultrahand view in fogged shrine) | a (`fix/taa2`) | The point is keyed on the scene camera's own depth (the lighting's is another one, `Depth::Other`), and TotK Recomp's 60-frame safety net is kept: a frame without it runs the engine at the bloom's start and restarts the count; a frame whose composite has nothing drawn after it keeps the count | - | 4 |
| S26 | :43; patch under `realtime` (debugging.md) | stuck until reload, weapons locked after Fuse (timer remainder <= FLT_EPSILON) | a | fix/realtime: the FLT_EPSILON compare's step scaled (`host/totk_frame.c`, site after `f_80590ea0+0x22b8`, branch-realtime.md); quicksave notes the same field | - | 3 |
| S27 | :44; report timestamps (known risk) | slow motion in GPU-heavy scenes, dynres never drops | a | Timestamps scaled (`RX_VK_TS_SCALE`, vk_replay.cpp); fix/dynres holds dynamic resolution at 100 % (`host/totk_dynres.c`); the real-time step sets game speed from present intervals | - | 3 |
| S28 | :45; one display tick | frame counter wanders 50-60 (two 60 Hz clocks) | a | `host/nn_vi.c`: the vsync event and the present pacing are raised together from one pacer; runs held 60.0 and 120 fps (branch-realtime) | - | 5 |
| S29 | :46; sleep overshoot | 30 Hz thread at 27 Hz, slow cutscenes | a | `host/hos_thread.c` `sleep_ns`: sleeps under 1 ms poll/yield, longer ones a high-resolution waitable timer; nn_vi's pacer its own timer; game speed 1.000 measured | - | 3 |
| S30 | :47; `kernel.c` SVC 0x0B no back-off (19c9b64) | 20 fps after a scheduler change (yield back-off) | a | `host/hos_svc.c` 0x0B -> `hos_sleep_logged`, no back-off; short-sleep policy measured (`hos_thread.c`) | - | 5 |
| S31 | :48; `vk_memory.c` `vk_mem_shadow_read` 6807894 | gloom damage on clean Depths ground (readback before the GPU wrote it) | a | `rx_nvn_invalidate` waits for the part writing the range back (vk_replay.cpp; renderer plan 8.1); `RX_VK_LOG_READBACK_AFTER` to verify | - | 3 |
| S32 | :49; patch set `qstamp` 4624bf8 | shrine lamp reflections drop for single frames (query frame stamp counter-3) | b | branch-ultrahand ruled it out: the results were exact (run uh1). Reports are written in stream order and the render thread runs at most one present ahead | - | 4 |
| S33 | :50; per-fps code | climbing/movement wrong above some fps | a | fix/realtime2 (climbing, cloth clock, fades: branch-realtime2.md; `host/totk_frame.c`) | - | 3 |
| S34 | :56; scheduler hand-off | one frame of inconsistent state (woken better-priority thread runs late) | c? | Host threads under virtual cores (`hos_thread.c`); no hand-off on wake was found and no symptom has been seen | A sched trace (`HOS_TLS_TRACE`, the `wake:` lines in `nn_os_sync.c`) around a reported one-frame glitch; port only if seen; any | 3 |
| S35 | :57; core pinning | per-core data corrupted, rare crash in a container walk | a | `vc_set_affinity` follows `SetThreadCoreMask`; `hos_game_cores()` = 6 for TotK (`host/mkw_glue.c`), so `GetCurrentCoreNumber` never answers 6 or 7 | - | 1 |
| S36 | :58; arbiter vs mesosphere | rare hang or lost wake | a | `host/hos_svc.c` WaitForAddress/SignalToAddress after mesosphere's KAddressArbiter, with atomic check-and-sleep | - | 1 |
| S37 | :59; stlr/ldar | flag handshake loses a wake | a | The lifter lowers LDAR/STLR with Acquire/SeqCst ordering (`builder/crates/sem/src/mem.rs`) | - | 1 |
| S38 | :60; `kernel.c` `rt_spin_gate` 3984344 | a host core at 100 % while the game waits (SVC-free spin loops) | c | Not done: notes-host-plan section 12 lists the 857 spin waits; under virtual cores a spinner keeps its core until the 2 s escape | Checkpoints at the spin loops (TotK Recomp `tools/spin_waits.py` re-run on the Switch 2 main) as sites or a lifter pass yielding the virtual core; `game/sites/sites.toml`, `host/hos_thread.c`; any vendor (CPU) | 5 |
| S39 | :61; `nvn_api_cmd.c` GetCommandMemoryUsed (19c9b64) | crash on world load (driver-reported command sizes) | a | `host/nvn_native.c` `hw_used` reports Maxwell-size estimates from TotK Switch 1 (renderer plan 2.4); world loads work; a called recording counts as on the console since `73b10a66b` | - | 1 |
| S40 | :62; save itself | crash with one save only | b | Not code: a save that crashes on hardware too | - | 6 |
| S41 | :63; sets `optref` 507e27d and `ability` dde624e (`runtime/ov_ability.c`) | random crash reading 0xffff... or a small address in Recall/Ultrahand target pick | c | Neither guard is in the fork. fix/camcrash guarded only the camera's pick (`host/totk_pick.c`, 3 sites) and says the abilities' pick is unguarded (branch-camcrash "left"). The LDL fix (c137d14f4) fixed zero picks, not stale holders | Find 1.4.3 main+0x1bd01c0's function in the Switch 2 main by its context; add `replace` sites like `totk.pickTarget*` for the holder test (null or negative) and the target check (`hos_mem_region`), in `host/totk_pick.c` and `sites.toml`; CPU, any vendor | 1 |
| S42 | :64; set `autobuild` (patches-v121 only) c0a8568 | crash previewing an Autobuild blueprint holding an actor | b | 1.2.1-only: TotK Recomp's 1.4.3 patch file has no such set, and the Switch 2 build comes after 1.4.3 | - | 1 |
| S43 | :65; set `report` dde624e (WoE reportguard) | crash using Ultrahand or aiming, in the model scene's report loop | c | No report-row guard in the fork (no site in `sites.toml`; not among the mapped patch sites) | Find gsys::ModelScene::calcGPU_'s per-object loop in the Switch 2 main by its masked context; add a guard site: a negative handle or a row index >= 0x8000 goes to the game's own handle reset. `sites.toml` plus a small `host/totk_*.c`; CPU, any vendor | 1 |
| S44 | :71; single-queue present | device lost a few frames in, GPU writes to 0 (older NVIDIA) | a | Submits and presents go from Longshot's replay thread (`vk_replay.cpp` `present_tagged`) | - | 1 |
| S45 | :72; known fix "in dev" (RDNA1/2 #5) | device lost or garbage on one AMD generation (BC block views of 3D textures) | a | `vk_texture.cpp` `texture_attachment`: a BC volume's blocks are rendered into an uncompressed mip and copied in; raw views only for 2D. Matters on AMD | - | 1 |
| S46 | :73; `skip_cs` 1910ffb | device lost on one scene, every run, one vendor | a | Bisect tools exist: the vk_draw.cpp skip list by program key (`skip_code.h`), crash markers (`crash_markers.h`), `vk_hangdump.cpp` | - | 1 |
| S47 | :74; Intel, game 1.2.1 | freeze on "Nintendo presents", Intel only | b | 1.2.1 only; 1.4.3 boots, and the fork runs other shaders through Eden | - | 1 |
| S48 | :75; prepared shaders | GPU timeout after 1-2 min, frames over 2 s | a | fix/prepare, prepare2, precache, nostutter: programs and GPL libraries prepared at setup | - | 1 |
| S49 | :76; point size | GPU hang at boot with pipeline libraries (points without a point size) | a | `vk_shader.cpp`: `fixed_state_point_size = 1.0f` when the vertex stage writes none | - | 1 |
| S50 | :77; `vk_pipeline.c` cache by UUID (19c9b64) | black window after a driver update | a | Pipeline cache checked against GPU, driver and cache UUID, plus the translator stamp (`gpu/vk/pcache_stamp.h`) | - | 2 |
| S51 | :83; leak per texture init/frame | host memory grows until a commit failure after hours | a | No leak seen: private memory flat over 3 minutes (branch-qa qa-6); `mem_check.h`/`mem_account.h` | An hours-long soak would settle it | 1 |
| S52 | :84; staging per submission | multi-GB peaks while travelling | a | Staging arenas with RAM-side valves (`vk_texture.cpp` reserves, `vk_xfer.cpp`) | - | 5 |
| S53 | :85; dead textures in tables | out of memory after minutes | a | Eviction and retirement (`sieve_evict.h`, `evict_retire.h`, `dead_targets.h`, `target_overlap.h`) | - | 1 |
| S54 | :86; background VMA block d1149e5 (`vk_headroom.c`) | stutter as VRAM fills (vkAllocateMemory on the render thread) | c | Partly done: `vk_vma.cpp` preallocates the texture pool's blocks at start (`blocks_at_start`, about 15 % of VRAM; ~170 ms per 128 MB block on AMD's driver, as the code says). Past that, blocks are still made on the replay thread | A background thread that makes the next block of each pool ahead of need (headroom below the VRAM budget), as `vk_headroom.c`; `gpu/vk/vk_vma.cpp`; matters most on AMD | 5 Done on fix/perf: the headroom thread (branch-perf.md). |
| S55 | (brief) 05f3643; fork issue #9 | Depths terrain missing on AMD | c | In progress on fix/depthground | - | 2 |

### Top gaps

- **S43** report-row guard: a crash (WoE #52/#73) while using Ultrahand or aiming, core gameplay. A one-site port once the loop is found in the Switch 2 main.
- **S41** optref + ability-target guards: a random crash after minutes to hours in Recall/Ultrahand picks; fix/camcrash already has the pattern (`host/totk_pick.c`).
- **S55** Depths terrain on AMD: in progress on fix/depthground.
- **S54** background VMA block allocation: up to ~170 ms hitches on AMD once the preallocated 15 % runs out (Hyrule Field travel).
- **S23** (with S24/S25) temporal AA point before the particles: done on `fix/taa2` (branch-taa2.md).
- S21 DLSS AutoExposure on TotK's linear input (NVIDIA only); S18 puddle flicker needs a check first; S38 spin loops (CPU use only).

## 2. `docs/maxwell.md`


Source: `D:\git\totk-pc-recomp\docs\maxwell.md` (last change c8b88f7). Fork read at worktree `adoring-bardeen-dbab5e`
(re-checked on main f588494a7: fix/taa, fix/dynres, fix/shadowq, fix/handmouse merged). Paths in the fork: `gpu/vk/...` unless stated; Eden = `gpu/vk/eden/shader_recompiler/`. "Log" = the
fork's own run log `work/release/dist/builds/default/diagnostics/logs/totk_ns2e_log.txt` (RX 9070 XT, AMD 26.11.2).
Status: a covered, b not needed, c gap, c? undecided (what a run shows is in the row).

| ID | Source ref | Symptom | Status | Where / why | Port plan (files; vendor) | Impact |
|---|---|---|---|---|---|---|
| M001 | maxwell.md:36 (1.1) | unwritten colour target gets garbage | a | `vk_draw.cpp` `target_write_mask`: 0 for unwritten outputs, and unwritten components masked (amd-fix) | - | 2 |
| M002 | maxwell.md:37 (1.2) | unwritten VS outputs not (0,0,0,1) | a | Eden `backend/spirv/emit_spirv_special.cpp` `EmitPrologue` (`DefaultVarying`, per component); FS inputs by `frt.previous_stage_stores` (`vk_shader.cpp`) | - | 2 |
| M003 | maxwell.md:38 (1.3) | masked / scissored mid-pass clears | a | `vk_draw.cpp` `clear_color_target` (triangle with channel mask), `clear_rect` (scissor 0), `clear_after_draws`. Stencil partial mask cleared whole (logged): TotK has no stencil target (D32F/D16 only). Layer 0 only | - | 2 |
| M004 | maxwell.md:39 (1.4) | conditional clears ignored -> black scene | a | `vk_replay.cpp` `NOP_RENDER_COND`: 64-bit words at addr/addr+16 read in stream order on the CPU; reports also written in stream order | - | 2 |
| M005 | maxwell.md:40 (1.5) | depth mode -w..w vs 0..w | a | `vk_shader.cpp` `vrt.convert_depth_mode = depth_minus_w()` (Eden VS converts z); `vk_main.cpp` depth_clip_control | - | 2 |
| M006 | maxwell.md:41 (1.6) | depth clamp/clip; RADV clamp bug | a | `NOP_DEPTH_CLAMP` -> `rs.depthClampEnable` or EDS3 clamp (`vk_draw.cpp` pipeline build). RADV 2023 bug n/a on Windows AMD | - | 2 |
| M007 | maxwell.md:42 (1.7) | D24 absent on RX 9070, bias units | b | TotK targets are D32F/D16 (TotK Recomp census; fork shadows D16, branch-shadows.md). `vk_formats.cpp` maps D24S8 -> D24_UNORM_S8 with no fallback: if a D24 target ever appears its image fails on AMD (log census of texture formats) | (only if seen) map D24S8->D32_S8 in `vk_formats.cpp` + bias rescale; AMD | 2 |
| M008 | maxwell.md:43 (1.8) | pre-pass/EQUAL z-fight | a | Eden `spirv_emit_context.cpp` `Invariant` on Position when `position_invariant` (`device_policy.h`: every vendor but NVIDIA); NoContraction from FpControl | - | 4 |
| M009 | maxwell.md:44 (1.9) | sampling a bound RT / texture barrier | a | `vk_draw.cpp` `draw_hazards` (a pass of its own after a barrier); `vk_replay.cpp` `NOP_BARRIER` full / fragment barrier. Residual: a draw sampling a target it writes itself is left as is (log: 1 program, 8x8 target) | optional: feedback-loop layout for self-sampling draws; AMD (DCC) | 4 |
| M010 | maxwell.md:45 (1.10) | duplicate attachment overwrites | a | `vk_draw.cpp` `targets()`: later duplicate slot left unattached | - | 2 |
| M011 | maxwell.md:46 (1.11) | per-target write masks, format 0 = off | a | `target_write_mask` per target from `s.chmask`; no format -> no attachment (`targets()`) | - | 2 |
| M012 | maxwell.md:47 (1.12) | sRGB RT views | a | `vk_texture.cpp` format classes, MUTABLE_FORMAT, view format (renderer plan 6.8) | - | 4 |
| M013 | maxwell.md:48 (1.13) | BC4 3D targets via RGBA16UI views | a | `vk_texture.cpp` raw views; `vk_draw.cpp` `targets()` BC extent in blocks; no-view draws skipped (plan 4.4) | - | 2 |
| M014 | maxwell.md:49 (1.14) | draw with no RT skipped | a | `vk_draw.cpp` (~7395) pass sized by the viewport | - | 2 |
| M015 | maxwell.md:50 (1.15) | window origin / Y flip | a | `vk_draw.cpp` dynamic state: negative-height viewport, front face mapped; world runs right | - | 2 |
| M016 | maxwell.md:51 (1.16) | 16 viewports/scissors | b | one viewport/scissor (`vkCmdSetViewportWithCount(1)`); TotK has VS/FS only, TotK Recomp census 0 differing scissors | - | 6 |
| M017 | maxwell.md:52 (1.17) | PS output saturate | b | NVN does not expose it; GLSLC .SAT in code (Eden clamp) | - | 6 |
| M018 | maxwell.md:53 (1.18) | new memory reads zero | a | `vk_texture.cpp` new and pooled images cleared at create (`vkCmdClearColorImage`) | - | 2 |
| M019 | maxwell.md:54 (1.19) | MSAA Downsample | a | `vk_xfer.cpp` `copy_t2t` resolve + blit (6ffe78b7, branch-world.md); TotK never called it in runs | - | 2 |
| M020 | maxwell.md:60 (2.1) | block height rounding | a | `host/nvn_layout.c` NVN's truncating pick (plan 5.4) | - | 2 |
| M021 | maxwell.md:61 (2.2) | CPU-filled ASTC/BC never uploaded | a | write watch (`hos_gpu_track`); terrain arrays right in world runs | - | 2 |
| M022 | maxwell.md:62 (2.3) | same storage, new texture each frame | a | `vk_texture.cpp` images shared by storage + format class; render-target pool | - | 2 |
| M023 | maxwell.md:63 (2.4) | deferred texture handles | a | `nvn_p_bind_handles` read at submit (plan 6.7) | - | 2 |
| M024 | maxwell.md:64 (2.5) | custom border 0.5 (grass) | a | `vk_draw.cpp` sampler build: custom formatless border (log: "custom border colours yes"). Integer formats take the float path | - | 3 |
| M025 | maxwell.md:65 (2.6) | sRGB decode bit | a | sRGB by format (`vk_formats.cpp`) | - | 4 |
| M026 | maxwell.md:66 (2.7) | swizzles | a | `vk_texture.cpp` view component mapping; X formats read alpha 1 (~6078) | - | 2 |
| M027 | maxwell.md:67 (2.8) | sample dimension from instruction | a | `texture_view` per view type; `cube_compat.h` | - | 2 |
| M028 | maxwell.md:68 (2.9) | LOD clamp/bias/no-mip | a | `vk_draw.cpp` sampler: no-mip filter maxLod = minLod+0.25, bias clamped, aniso rules | - | 4 |
| M029 | maxwell.md:69 (2.10) | gather rounding -> dashed edges (AMD) | a | Eden `ImageGatherSubpixelOffset`; `profile.need_gather_subpixel_offset` = `device_policy.h` `gather_offset` (AMD/Intel; log gather_offset=1) | - | 4 |
| M030 | maxwell.md:70 (2.11) | TLD4.PTP register offsets | a | Eden `emit_spirv_image.cpp` (~377): non-constant per-tap offsets as separate gathers | - | 4 |
| M031 | maxwell.md:71 (2.13 TXD) | TXD gradient order (Depths crawl) | a | Eden `emit_spirv_image.cpp` `ImageOperands` takes pairs (du/dx,du/dy),(dv/dx,dv/dy) = TotK's order (the Ryujinx bug is absent). Lowering `lower_to_maxwell.h` 0xb6c: 2D/ARRAY_2D only; others would log "does not lower" | - | 2 |
| M032 | maxwell.md:72 (2.12) | depth compare + reduction | a | sampler: reduction dropped with compare; compare forced when the shader compares (amd-fix); depth twins for R32F/R16 compares (`depth_twin.h`, branch-shadows) | - | 2 |
| M033 | maxwell.md:73 (2.13 ASTC) | ASTC on desktop GPUs | a | Eden `astc_decoder.comp` on GPU, BC3 policy `astc_bc_policy.h`, CPU fallback (plan 5.2) | - | 2 |
| M034 | maxwell.md:74 (2.14) | linear CPU-written textures | a | write watch + re-upload | - | 2 |
| M035 | maxwell.md:80 (3.1) | NaN through min/max/sat (bloom haze) | a | Eden `emit_spirv_floating_point.cpp` NMin/NMax for FMin/FMax/Clamp (Lichii #432); fragment NaN guard `GuardFragmentOutputs` | - | 2 |
| M036 | maxwell.md:81 (3.2) | FMZ 0*Inf=0 | c? | Eden reads FMZ only as FTZ (`ir_opt/collect_shader_info_pass.cpp`); IEEE on every PC GPU. Switch 1 census: 1 of 12,397 shaders. Run/census: count .FMZ FMUL/FFMA in the lowered SM86 programs | if found: Eden `FPMul`/`FPFma` emit select(a==0 or b==0, 0, a*b) for FmzMode::FMZ; vendor-neutral | 4 |
| M037 | maxwell.md:82 (3.3) | denormals per instruction | a | `vk_shader.cpp` `make_profile` float controls (FTZ/preserve from the device; log) | - | 6 |
| M038 | maxwell.md:83 (3.4) | warp 32 vs wave64 | a | `vk_shader.cpp` `profile_graphics`/`profile_pinned`, `pin_subgroup` (requiredSubgroupSize 32 on stages 0xf0 on RDNA4; vertex on the long path `warp_size_potentially_larger_than_guest`) | - | 2 |
| M039 | maxwell.md:84 (3.5) | KIL loses quad derivatives (fog, AMD) | a | Eden `frontend/maxwell/structured_control_flow.cpp` KIL -> `DemoteToHelperInvocation`; profile `support_demote_to_helper_invocation` | - | 2 |
| M040 | maxwell.md:85 (3.6) | implicit LOD in divergent flow | b | no port fixes it; helpers kept by demote; AMD whole-quad mode | - | 4 |
| M041 | maxwell.md:86 (3.7) | RCP(0), LG2(0) | b | same IEEE results | - | 6 |
| M042 | maxwell.md:87 (3.8) | FP64 in shaders | a | `vk_shader.cpp` `host_info` support_float64 = shaderFloat64, else Eden F64->F32 (branch-shaders) | - | 2 |
| M043 | maxwell.md:88 (3.9) | integer vertex inputs | a | `vrt.generic_input_types` from `attribute_type_of` | - | 2 |
| M044 | maxwell.md:89 (3.10) | BFE/BFI past bit 31 (Depths walls, RADV) | a | Eden `translate/impl/bitfield_extract.cpp`, `bitfield_insert.cpp` clamp; SGXT lowered with min(Rb,32) (branch-shaders). Depths ground missing on AMD (fork #9, TotK Recomp 05f3643): in progress on fix/depthground | - | 2 |
| M045 | maxwell.md:90 (3.11) | SHF by 0 (terrain gaps) | a | Eden `integer_funnel_shift.cpp`: 64-bit packed shift, no 32-bit UB | - | 2 |
| M046 | maxwell.md:91 (3.12) | registers read before write | a | Eden `emit_spirv_undefined.cpp`: Undef -> 0 by default (`EDEN_NX2_UNDEF_ZERO`) | - | 2 |
| M047 | maxwell.md:97 (4.1) | one memory, GPU writes read by CPU | a | mirrors/write-backs `vk_memory.cpp`, `rx_nvn_invalidate`, `drawn_writeback.h`, `readback_*` (plan 8.1) | - | 2 |
| M048 | maxwell.md:98 (4.2) | counter reports, samples passed | a | `vk_replay.cpp` `NOP_REPORT_COUNTER`: stream-order `{count, ts}`, SAMPLES_PASSED 4096 + query counts (`occ_reported`); types 0, 1, 16 seen in log | - | 2 |
| M049 | maxwell.md:99 (4.3) | GPU semaphores in order | a | syncs replayed in submit order (Longshot render thread, fence completion) | - | 2 |
| M050 | maxwell.md:100 (4.4) | inline uniform updates | a | `UpdateUniformBuffer` copied at record, written in GPU order; `ub_snapshot` (plan 6.6) | - | 2 |
| M051 | maxwell.md:101 (4.5) | GPU-written 8-bit indices | a | `vk_draw.cpp` native `VK_INDEX_TYPE_UINT8_EXT` (no CPU widening) | - | 2 |
| M052 | maxwell.md:102 (4.6) | compute shared memory size | b | size from NVN2 control +0x64 (`vk_shader.cpp`); AMD 64 KiB covers it | - | 6 |
| M053 | maxwell.md:103 (4.7) | virtual pools alias | a | `host/nvn_native.c` virtual pools (VBASE, 64 KiB pages) over the same storage | - | 2 |
| M054 | maxwell.md:104 (4.8) | CallCommands | a | recordings inlined/walked (plan 2.4) | - | 6 |
| M055 | maxwell.md:110 (5.1) | provoking vertex last | a | `vk_draw.cpp` pipeline `LAST_VERTEX` (`dev.provoking_vertex`) | - | 2 |
| M056 | maxwell.md:111 (5.2) | primitive restart index | a | `NOP_PRIMITIVE_RESTART`, strips only; TotK uses 0xffff. Non-all-ones not emulated (logged only with `RX_VK_LOG_RESTART`) | - | 2 |
| M057 | maxwell.md:112 (5.3) | point size from state | c | `host/nvn_native.c` `SetPointSize {}`; `vk_shader.cpp` sets `fixed_state_point_size = 1.0` when VS doesn't write it. Switch 1: SetPointSize 5 ~14/frame, 4 point VSs rely on it | record `NOP_POINT_SIZE` (nvn_native.c -> NvnState); feed Eden `fixed_state_point_size` (variant key) or read it from the driver bank in `SetFixedPipelinePointSize`; vendor-neutral | 4 fix/renderstate: recorded (NOP_RASTER_SIZE); one TotK program draws points at the state's 5 with no point size written (rank 13): not ported yet. |
| M058 | maxwell.md:113 (5.4) | line width 4.5 drawn 1 px | c | `SetLineWidth` only logs (log: "SetLineWidth 4.5: lines are one pixel"); `vk_draw.cpp` sets 1.0 | record width; `vkCmdSetLineWidth` (already dynamic) with `wideLines` (RX 9070 has it); vendor-neutral | 4 fix/renderstate: ported (`line_width_draw`, `state_rules::line_width`). |
| M059 | maxwell.md:114 (5.5) | polygon offset units | a | `vk_draw.cpp` `d.bias` = units, clamp, factor (NVN API units; D32F targets) | - | 4 |
| M060 | maxwell.md:115 (5.6) | dual-source blending | c? | SRC1 factors mapped (`draw_key.h`) but `RuntimeInfo.dual_source_blend` never set (`vk_shader.cpp` frt) -> no Index 1 output, SRC1 undefined. Run: log pipelines with SRC1 factors | set `frt.dual_source_blend` when a target blends with SRC1 (program variant key); Eden supports it; vendor-neutral | 2 fix/renderstate census: not reached. |
| M061 | maxwell.md:116 (5.7) | alpha test / A2C dither | c? | A2C: a (`ms.alphaToCoverageEnable` / EDS3). Alpha test: `nvnColorStateSetAlphaTest` stored (`nvn_color_st.alpha_func`), `SetAlphaRef {}`, Eden `alpha_test_func` never set; TotK has 2 SetAlphaTest sites (plan census). Run: log draws with alpha_func != ALWAYS | record ref; set `frt.alpha_test_func/reference` (variant key); vendor-neutral | 2 fix/renderstate census: not reached. |
| M062 | maxwell.md:117 (5.8) | logic ops | c? | `logic_op` stored, never put in the pipeline (`vk_draw.cpp` only logs it); TotK has 8 SetLogicOp sites. Run: count logic_op != COPY | `logicOpEnable` for non-COPY on int/unorm targets (`features.logicOp`), in the pipeline key; vendor-neutral | 4 fix/renderstate census: not reached. |
| M063 | maxwell.md:118 (5.9) | scaled / 3-component vertex formats | a | profile `support_scaled_attributes=false` (shader converts); `supported_vertex_format` | - | 2 |
| M064 | maxwell.md:119 (5.10) | XFB, rasterizer discard | a | discard -> dynamic RASTERIZER_DISCARD (`d.discard`); TotK has no XFB | - | 6 |
| M065 | maxwell.md:120 (5.11) | depth bounds, sample mask, conservative | b | `SetDepthBounds` logs when used: never in fork logs; sample mask/conservative no-ops (MSAA at 1 site) | - | 6 |
| M066 | maxwell.md:121 (5.12) | DST_ALPHA on RGBX targets | c? | RGBX -> RGBA images; sampling forces alpha 1 but blending reads stored alpha. Run: log X-format targets blended with DST_ALPHA | `vk_draw.cpp` pipeline: on X targets DST_ALPHA->ONE, ONE_MINUS_DST_ALPHA->ZERO (Ryujinx FilterBlendFactor); vendor-neutral | 4 fix/renderstate census: not reached. |
| M067 | maxwell.md:127 (6) | 3D black, conditional clears | a | = M004 | - | 2 |
| M068 | maxwell.md:128 (6) | cave magenta/black | a | = M021 | - | 2 |
| M069 | maxwell.md:129 (6) | torch-lit blocks unlit (ReadTexels BC4) | a | `rx_nvn_read_texels` (plan 5.5); not looked at in a run | - | 4 |
| M070 | maxwell.md:130 (6) | BC4 3D draws lost | a | = M013 | - | 2 |
| M071 | maxwell.md:131 (6) | ambient light/bloom halo missing | a | = M014 | - | 2 |
| M072 | maxwell.md:132 (6) | warp pad half black | a | = M020 | - | 2 |
| M073 | maxwell.md:133 (6) | coloured squares, Ultrahand/Recall (D16 rounding) | b? | Metal's clear/fragment rounding (MNG); Vulkan rounds both to nearest. Run: Ultrahand/Recall near a D16 EQUAL pass, no squares | - | 4 |
| M074 | maxwell.md:134 (6) | grass flat, no cut | a | = M024; cut seen in world-4 | - | 3 |
| M075 | maxwell.md:135 (6) | cloud flicker, Depths geometry (yuzu 10234) | a | Eden is yuzu's line with the fix | - | 2 |
| M076 | maxwell.md:136 (6) | red dot (clear wrong RT) | a | `clear_color_target` clears by target index | - | 4 |
| M077 | maxwell.md:137 (6) | scrambled at 2x (buffer-cache clears) | b | yuzu buffer cache; ClearBuffer in stream order (plan 6.5) | - | 2 |
| M078 | maxwell.md:138 (6) | vertex explosions (RADV clamp) | b | RADV 2023 driver bug; target is Windows AMD | - | 2 |
| M079 | maxwell.md:139 (6) | pixelated Ultrahand glow | a | = M009 | - | 4 |
| M080 | maxwell.md:140 (6) | black areas for a frame on camera change | a | = M022 | - | 4 |
| M081 | maxwell.md:141 (6) | Gloom textures on terrain (3D block depth) | a | `host/nvn_layout.c` (deko3d per-level block depth) | - | 4 |
| M082 | maxwell.md:142 (6) | Depths terrain gaps (SHF) | a | = M045 | - | 2 |
| M083 | maxwell.md:143 (6) | mangled textures RDNA3 | b? | cause unknown, yuzu's; nothing like it in RDNA4 runs | - | 4 |
| M084 | maxwell.md:144 (6) | slow rain, teleport particles | a | write watch per page (= M021) | - | 4 |
| M085 | maxwell.md:145 (6) | AO broken above 1008p | b | yuzu's rescaler thresholds; the fork has no shader rescaling, the game renders its own sizes | - | 4 |
| M086 | maxwell.md:146 (6) | "detective mode" Link (AMD EDS3 blend) | b | 2023 driver regression; fork uses EDS3 blend on AMD (`vk_main.cpp` `eds3_blend`) and Link draws right on 26.11.2 | - | 4 |
| M087 | maxwell.md:147 (6) | BotW gather shadow edges | a | = M029 | - | 4 |
| M088 | maxwell.md:148 (6) | dashed lines at wall edges (AMD) | a | = M029 | - | 4 |
| M089 | maxwell.md:149 (6) | blocky, jumping foliage shadows (sun map sized by coverage) | a | fix/shadowq (branch-shadowq.md): `host/totk_quality.c` site `totk.shadowSize` (`f_80948d88`+0x480) fixes the size (Shadow resolution setting, default 2048), plus cascade/grass/lightning sets | - | 4 |
| M090 | maxwell.md:150 (6) | BotW black textures, GCN HTILE | b | BotW on GCN; TotK on RDNA4 | - | 2 |
| M091 | maxwell.md:151 (6) | BotW 3D black (deferred handles) | a | = M023 | - | 2 |
| M092 | maxwell.md:152 (6) | BotW albedo squares (dup attachments) | a | = M010 | - | 2 |
| M093 | maxwell.md:153 (6) | BotW HUD dark boxes (swizzle) | a | = M026 | - | 2 |
| M094 | maxwell.md:159 (7.1) | check: provoking vertex | a | = M055 | - | 2 |
| M095 | maxwell.md:162 (7.2) | check: unwritten outputs | a | = M002 | - | 2 |
| M096 | maxwell.md:165 (7.3) | check: masked clears (TotK Recomp skips them) | a | = M003; the fork does masked colour clears | - | 2 |
| M097 | maxwell.md:168 (7.4) | check: D24 -> D32F | b | = M007 | - | 2 |
| M098 | maxwell.md:172 (7.5) | check: counters, conditional rendering | a | = M004, M048 | - | 2 |
| M099 | maxwell.md:177 (7.6) | check: subgroup size | a | = M038 | - | 2 |
| M100 | maxwell.md:181 (7.7) | check: images aliased on pool memory | a | = M022 | - | 4 |
| M101 | maxwell.md:185 (7.8) | check: GPU writes into CPU-visible pools | a | = M047 | - | 4 |
| M102 | maxwell.md:188 (7.9) | check: index buffers | a | = M051, M056 | - | 5 |
| M103 | maxwell.md:191 (7.10) | check: G-buffer feedback loops (dark rectangles) | a | = M009; split passes, not the feedback layout: cost unmeasured (plan 8.2) | perf only: measure passes/frame in the field; feedback layout + by-region barrier if high | 5 |
| M104 | maxwell.md:198 (7.11) | check: border colours | a | = M024 | - | 3 |
| M105 | maxwell.md:201 (7.12) | check: dual-source blend | c? | = M060 | = M060 | 2 |
| M106 | maxwell.md:203 (7.13) | check: FMZ / NaN | a | NaN = M035; FMZ open in M036 | - | 4 |
| M107 | maxwell.md:207 (7.14) | check: point size / line width | c | = M057, M058 | = M057, M058 | 4 |
| M108 | maxwell.md:210 (7.15) | check: block height | a | = M020 | - | 2 |
| M109 | maxwell.md:211 (7.16) | check: depth mode and clamp | a | = M005, M006 | - | 2 |
| M110 | maxwell.md:213 (7.17) | check: depth bias order | a | = M059 | - | 4 |
| M111 | maxwell.md:214 (7.18) | check: sampler LOD | a | = M028 | - | 4 |
| M112 | maxwell.md:215 (7.19) | check: viewport/scissor arrays | b | = M016 | - | 6 |
| M113 | maxwell.md:217 (7.20) | check: depth compare on R32F in compute | a | depth twins also for dispatches (`depth_twin.h`, `vk_texture.cpp` `depth_twin_make`; branch-shadows) | - | 4 |
| M114 | maxwell.md:219 (7.21) | check: report timestamp unit/instant (dynres) | a | `NOP_REPORT_COUNTER`: 19.2 MHz ticks matching `GetTimestampInNanoseconds`, scaled 0.1 from the present (`RX_VK_TS_SCALE`); TotK's dynres/speed handled on fix/realtime (progress Findings) | - | 3 |

Counts: a 89, b 14, b? 2, c 3, c? 6 (the c/c? rows include duplicate section-7 checks: distinct gaps are M057, M058 (c) and M036, M060, M061, M062, M066 (c?)).

### Top gaps

1. **M060 dual-source blend** (c?, impact 2 if TotK uses SRC1): `frt.dual_source_blend` never set in `gpu/vk/vk_shader.cpp`; a one-line census in the pipeline build settles it.
2. **M061 alpha test** (c?, impact 2): NVN alpha test stored but never given to Eden's `alpha_test_func`; `SetAlphaRef` is a no-op (`host/nvn_native.c`). TotK has 2 SetAlphaTest sites.
3. **M057 point size** (c, impact 4): `SetPointSize` ignored (`host/nvn_native.c`), points drawn at 1.0; feed Eden's `fixed_state_point_size`.
4. **M058 line width** (c, impact 4): 4.5 confirmed in the fork's log, drawn 1 px; `vkCmdSetLineWidth` with `wideLines`.
5. **M062 logic op / M066 RGBX DST_ALPHA** (c?, impact 4): pipeline-state gaps in `gpu/vk/vk_draw.cpp`; census first.
6. Covered since the first pass: M089 shadow size (fix/shadowq). Lower: M036 FMZ (census first), M103 feedback-pass cost (measure), M007 D24 (no fallback if it ever appears).

## 3. `recomp/patches-v143.txt`


Source: `D:\git\totk-pc-recomp\recomp\patches-v143.txt` (176 `site` lines in 26 sets, 857 `spin` lines, 1 `hook`).
Here: `game/sites/sites.toml` (`totk.*` rows, `builds.6fc84352`), `host/totk_*.c`, `docs/totk/*.md`.
Status: a covered here, b not needed, c gap. Impact: 1 crash/hang, 2 rendering missing/broken, 3 wrong gameplay,
4 visual quality, 5 performance, 6 other/convenience. Addresses are Switch 1 1.4.3 `main+` unless marked S2 (`f_`/`0x8…`).

| ID | Source ref | Symptom | Status | Where / why | Port plan (files; vendor) | Impact |
|---|---|---|---|---|---|---|
| P001 | `patches-v143.txt:22` steady (586954) | Load-dependent quality lowers LOD under load (set off by default) | c | **fix/quality: ported** (`totk.lodSteady`, `f_806dbc00`+0x90; Steady detail row, off) | Find the graphics settings setup by its `cmp wN,#8` after a field +0x38 load and the list walk to the epilogue; data site forcing 9. sites.toml `totk.lodSteady`, host/totk_display.c; not vendor | 4 |
| P002 | `:25-31` fps60 (2db204, 2db208, 2db22c, 2db360, 2db36c, 2db340, 2db34c) | Present-interval controller's minimum >1 holds 30 fps | b | Switch 2 controller (S2 `0x82c3e114`) already has minimum 1 (progress.md, fix/pacing notes); real-time step makes the interval irrelevant | — | — |
| P003 | `:37` realtime (3e5658) | Game step fixed to whole vsyncs, wrong speed off 30/60 | a | `totk.frameStep` (S2 `f_803783c0+0xa8`), host/totk_frame.c; branch-realtime.md | — | — |
| P004 | `:38-43` realtime (2daa54, 2daa58, 2daa6c, 2daa70, 2daa74, 2daa78) | Global 30 Hz ratio from interval, not real time | a | `totk.globalRatio` (S2 `f_82c3dc98+0x64`), one rule site replaces six words | — | — |
| P005 | `:50` realtime cooldown (2b036c) | Equipment switch locked until a load at measured steps | a | `totk.cooldownFloor` (S2 `f_80590ea0+0x22b8`); verified rt2-2 | — | — |
| P006 | `:59-60` realtime attack hit list (2906d98, 2906dc0) | Crash on charged spear hits above 60 fps (stale stack slot to hit handler) | c | Not found (branch-realtime.md, branch-realtime2.md) | First repro charged spear at 120 here (stale slot may not fault in this lift). Find record insert (1.4.3 86e1d8, null when attacker map +0x190 full) and hit handler (870158) by shape/vtable, then their caller; `jump` site retargeting both empty-list branches to the count check. sites.toml `totk.hitListEmpty`, host/totk_frame.c; not vendor | 1 |
| P007 | `:67-70` cloth (246eac, 345904, 24944c, 28bc98) | Hair/cloth on a 30 Hz clock | b | All four found in S2 but the factor already follows the real-time step (vfr+0x10 = ratio); porting would halve speed (branch-realtime2.md "Ruled out") | — | — |
| P008 | `:75` bounce (562a64) | Trampolines bounce too high above 60 | a | `totk.bounceTest` (S2 `f_8046c364+0x1ac`); not yet exercised in a run | — | — |
| P009 | `:84-87` fade (0a7ac4, 95dd24, 6155e4, 615660) | Fades stop above ~63 fps, objects stay invisible | a | `totk.fadeMeshA/B/C`, `totk.fadeActorA/B` (S2 has 3 mesh fades + 2 actor paths), branch-realtime2 | — | — |
| P010 | `:92-94` output (bdb578, bdb584, 3dcb28) | Swapchain/canvas fixed at console size | a | `totk.windowSize`, `totk.canvasSize`, host/totk_display.c; branch-display.md | — | — |
| P011 | `:98-101` scene (585e48, 585e50, 585e54, 585e60) | Render size fixed | a | `totk.sceneSize` (Render resolution %, `HOS_TOTK_SCENE_PCT`) | — | — |
| P012 | `:108` fixres (5848a8) | Dynamic resolution steps 3D to 90/80 % | a (corrected) | fix/dynres: `totk.dynresScale` holds the dynamic resolution at 100 % (branch-dynres.md) | - | 4 |
| P013 | `:117-120` aspect (628c74, b43460, 1ff04f4, 253fbb0) | Stretched picture off 16:9 | a | `totk.cameraAspect`, `totk.cameraAspectSetup`, `totk.viewportAspect`, `totk.viewportAspectOther` | — | — |
| P014 | `:128-129` fov (628c3c, b4342c) | No FOV option | a | `totk.cameraFov`, `totk.cameraFovSetup` | — | — |
| P015 | `:140-173` mapview (735b00..735b34, 736310..736340, 20f6f64..20f6f94, 20f9de4..20f9e10, 20fa308..20fa334, 20fc760..20fc790, 20ff13c..20ff16c; 28) | Map icons missing outside middle 16:9 | a | `totk.map{Icons,Caves,Dungeons,Names,Locations,Koroks,Reliefs}{Left,Right,Bottom,Top}` (28) | — | — |
| P016 | `:179-180` mouse_direct camera input (874cb4, 874d7c) | Mouse goes through stick curve | a | `totk.cameraInput`, `totk.cameraActivity` (S2 `f_808fd6c4`), host/totk_camera.c | — | — |
| P017 | `:181-182` mouse_direct orbit (18e444, 18f108) | Free orbit not direct degrees | a | `totk.orbitBegin`, `totk.orbitAngles` (S2 `f_803551d8`) | — | — |
| P018 | `:184` mouse_direct orbit_state (18ea34) | Camera stays close after aiming with mouse | a | `totk.orbitState` (fix/gameplay60): the checks did not move, `f_803551d8+0x5f4..` is 1.4.3's code; site before `ldr w8, [x20, #0x188]` at +0x628 | — | — |
| P019 | `:185` mouse_direct hand_input (1d59460) | Ultrahand held object not moved by mouse; no shake-to-detach | a (corrected) | fix/handmouse: `totk.handInput` (branch-handmouse.md, issue #7) | - | 6 |
| P020 | `:190-193` mouse_direct Aiming (23beb94, 23bebc8, 23bee2c, 23beeec) | Bow/throw aim via stick curve | a | `totk.aimStickY/aimPitch/aimStickX/aimYaw` (S2 `f_8248eca0`) | — | — |
| P021 | `:194-197` mouse_direct AimingTelescope (23c0a10, 23c0a1c, 23c0b00, 23c0e80) | Scope: mouse only as linear stick share | a | fix/cameras: the Scope (RS) is the aiming camera on this build, `totk.aim*`, seen turning by the mouse in a run; TotK Recomp's AimingTelescope function (S2 `f_82490c48`) has `totk.scopeStickX/StickY/Pitch/Yaw`, not reached (branch-cameras.md) | — | — |
| P022 | `:198-201` mouse_direct SpecialPower (23d2eec, 23d2ef4, 23d3158, 23d34cc) | Ability camera via stick curve | a | `totk.abilityStickX/StickY/Pitch/Yaw` (S2 `f_824a3770`) | — | — |
| P023 | `:202-205` mouse_direct Horse (23cb274, 23cb2a0, 23cb3f8, 23cb424) | Horse camera: linear stick share only | a | fix/cameras: `totk.horseStickX/Yaw` (S2 `f_8249b9cc`), `totk.horseStickY/Pitch` (`f_8249bb94`) | — | — |
| P024 | `:206-210` mouse_direct SpecialPower offset mode (23d2f30, 23d2f5c, 23d2f6c, 23d2f98, 23d3210) | Recall cursor by mouse | a | Covered differently: offset mode keeps the mouse as its stick (host/totk_camera.c SKIP_OFFSET, input +0x15c bit 8) | — | — |
| P025 | `:211-214` mouse_direct CameraFinder (23c2890, 23c28b4, 23c2934, 23c2964) | Purah Pad camera via stick curve | a | `totk.finderStickY/Pitch/StickX/Yaw` (S2 `f_82492adc`) | — | — |
| P026 | `:237-248` mouse_direct LockOn/Target (23d756c, 23d7594, 23d75b4, 23d75c4, 23d7998, 23d79b8, 23d79c8), LockOnAimingAt (23cecb4, 23cecf8, 23ced0c, 23ced4c), HorseLockOnEmpty (23cc4b4); 12 | Lock-on cameras: linear stick share only | a | fix/cameras: `totk.lockOn*` (S2 `f_824a7c6c`, the turn loaded twice), `totk.bowLockOn*` (`f_8249f594`); the input test and HorseLockOnEmpty (watch-only on Switch 1) stay stick input | — | — |
| P027 | `:217-236, 257-261` mouse_direct ClimbObj (23c3dd0, 23c3dd8, 23c3d64, 23c3d5c, 23c3d70), Wakeboard (23da694, 23da698, 23da840, 23da894, 23daed8), WaterfallClimb (23dced8, 23dd070, 23dd008), Tail (23d4b14, 23d4b1c, 23d4f34, 23d5028), ShieldSurfing (23d0100, 23d0104, 23d02ac, 23d0a34, 23d087c); 22 | Traversal cameras: linear stick share only | a | fix/cameras: `totk.climb*` (S2 `f_82493f18`; an `after` site on the pre-indexed load needs no `mov` rewrite), `totk.wakeboard*` (`f_824ab23c`), `totk.waterfallStickX/Yaw` (`f_824adaa4`, the yaw a W load; its height stays stick), `totk.tail*` (`f_824a53d8`), `totk.shield*` (`f_824a0a24`) | — | — |
| P028 | `:249-256` mouse_direct EventMultiTalk (23c54d4, 23c542c, 23c546c, 23c5554), EventTalkManual (23c90ac, 23c90d8, 23c9140, 23c9170); 8 | Dialogue cameras: linear stick share only | a | fix/cameras: `totk.talk*` (S2 `f_8249589c`), `totk.talkManual*` (`f_82499730`) | — | — |
| P029 | `:271-277` zstd (5f5358, 6d7788, bdc8e8, 27ce4dc, 5f574c, bdc910, 1852314) | Slow lifted zstd decode (loads, stutter) | c | `zstd.stream`/`zstd.frames` have only OoT (e0f3ccfa) entries; notes-host-plan.md §13 item 7 | Add `builds.6fc84352` to `zstd.frames` at S2 MultiFrame `0x80388de0`-equivalent (main+0x388de0; wrapper main+0x388dc0 tail-branches in) and find the stream wrapper; exclude the counterpart of 1.4.3 caller 547a04 (static DCtx; game relies on its reject) by caller check. Verify with a both-ways compare. host/hos_zstd.c gate; not vendor | 5 Done on fix/perf: `f_803a8de0`, excluded caller `f_8071a228` (lr 0x8071a2cc). |
| P030 | `:281-1137` spin (857 back-edges; not among the 176) | Spinning thread holds a core | a | Generic: Longshot's loop-header polls (A64_POLL -> `a64_poll_cur` -> `hos_vcore_checkpoint`, host/mkw_glue.c, hos_thread.c) preempt any loop under virtual cores; no per-loop list needed (notes-host-plan.md §12 asks for a check) | — | — |
| P031 | `:1142` shadow (683604) | Sun shadow map size fixed | a (corrected) | fix/shadowq: `totk.shadowSize` (branch-shadowq.md) | - | 4 |
| P032 | `:1147-1150, 1161-1162` cascade (6fabb8, 6fac40, 6facc8, 6fad4c; 6836ec, 683740) | Shadow cascades end at 160 m | a (corrected) | fix/shadowq: `totk.cascadeNear`, `totk.cascadeFar`, `totk.cascadeScale` (branch-shadowq.md) | - | 4 |
| P033 | `:1178` climb (1f497f4) | Climbing slows above 60 fps | a | `totk.climbFactor` (S2 `f_81ff8e70+0xb0`), verified rt2-climb120/60 | — | — |
| P034 | `:1186-1191` grass (a38e58, a38e64, a38e94, a38ef4, 2063454, 2063460) | Grass range 62.5 m | a (corrected) | fix/shadowq: `totk.grassMap`, `grassExtent`, `grassHalfExtent`, `grassHalfHalf`, `grassScale`, `grassStep`, `grassCut*` (branch-shadowq.md); cutting at 200 % unchecked (H050) | - | 4 |
| P035 | `:1203` optref (1bd01c0) | Crash: optional ref at obj+0x6b0 holds all-ones (#1005) | c | Not ported | Same function as P036: callers of the link function (1.4.3 155ec = S2 `f_8018d6ac`, branch-camcrash.md) that load [x19+0x6b0], cbz, ldr [x8]; data site treating negative as null. sites.toml `totk.optRef`, host/totk_pick.c; not vendor | 1 |
| P036 | `:1216-1217` ability (1bd01c4, 1bd01c8) | Crash reading 0xffff… on Recall/Ultrahand target (stale holder) | c | Not guarded (branch-camcrash.md "Left"); same class guarded at camera pick (`totk.pickTarget*`) | Site at the target load in the P035 function; reuse host/totk_pick.c's readable-target check. not vendor | 1 |
| P037 | `:1229-1230` report (a22d8, a2310) | Crash in gsys::ModelScene::calcGPU_ on bad report handle (Ultrahand/aiming) | c | Not mentioned in docs | Find calcGPU_'s per-object loop: int16 handle at obj+0x98+2*side, compare with -1, rows 2h/2h+1; two data/jump sites sending h<-1 or n>=0x8000 to the handle reset. new host/totk_guard.c or totk_pick.c; not vendor | 1 |
| P038 | `:1244-1245` qstamp (6e1320, 6e1324) | Shrine lamp reflections flicker with sync_ahead | b | Depth query results exact here (branch-ultrahand.md run uh1); no TotK Recomp-style frame-ahead (set off by default there too) | — | — |
| P039 | `:1250` hook (585bd0; FN_ENTER, not among the 176) | Live render-size change for DLSS mode | b | TotK draws no DLSS path here (branch-dlss.md); size set by `totk.sceneSize` at start (live change: P012/next-steps 1.3) | — | — |
| P040 | `:1260` audiodrain (149244) | Sound off for good above ~200 updates/s | a | `totk.audioDrain` (S2 `f_8035d800+0x8d0`) | — | — |
| P041 | `:1282` shutter (25e55d0) | Tenbez Shrine ball lands short at 90-120 fps | a | `totk.shutterSpeed` (fix/gameplay60): the node's evaluation `f_826cd03c` (tests shouldUseOunceKey, reads the Ounce key), after the value's load, x fit(r)/fit(0.5) above 60 | Hand check in the shrine at 120 | — |
| P042 | `:1297` freecam (6286d4) | No free camera (off by default) | a | fix/cameras: `totk.freeCamera` (S2 `f_80700120+0x274`), the Debug tab's Free camera row (off by default) | — | — |
| P043 | `:1321-1323` lightning (62b1fc, 62b3d8, 62b51c) | 2-4x more lightning bolts above 60 fps | a (corrected) | fix/shadowq: `totk.lightningNear`, `lightningFar`, `lightningFlash`, `lightningScale` (branch-shadowq.md) | - | 3 |

Counts (code sites of the 176): a 18 rows / 77 sites; b 3 rows / 13 sites; c 20 rows / 86 sites. Not code sites:
spin waits (P030, a) and the FN_ENTER hook (P039, b).

### Top gaps

1. **P036 ability target guard** (2 sites, crash): same crash class as fix/camcrash; host/totk_pick.c's check is
   already there, only the S2 site is needed (callers of `f_8018d6ac`).
2. **P035 optref guard** (1 site, crash): same function as P036; port together.
3. **P037 ModelScene report guard** (2 sites, crash during Ultrahand/aiming): not looked for at all.
4. **P006 charged-spear hit list** (2 sites, crash above 60): reproduce first; search by the record insert/handler.
5. **P029 native zstd** (7 sites, load time and stutter): known S2 addresses; add `builds.6fc84352`, mind the excluded
   caller.
Then P012 fixres and P032 cascade / P034 grass (quality), P041 shutter and P043 lightning (above-60 gameplay).
Depths terrain on AMD (fork issue #9) is on fix/depthground: in progress, not a patches-v143 site.

## 4. Renderer fix commits


Source: `git -C D:/git/totk-pc-recomp log` over `runtime/vk_*`, `*_spv.h`, `shaders`, `tex*`, `nvn*`, `gfx_shader.c`, `tools/xlate` (fix-keyword grep plus a pass over the non-matching commits on those files). Fork checked at `main` (f588494a7: fix/taa, fix/dynres, fix/shadowq merged). Status: a covered, b not needed, c gap. Impact: 1 crash/hang, 2 missing/broken rendering, 3 gameplay, 4 visual quality, 5 performance, 6 other.

| ID | Source ref | Symptom | Status | Where / why | Port plan (files; vendor) | Impact |
|---|---|---|---|---|---|---|
| R001 | 05f3643 | Depths terrain missing (vertices read through a storage buffer whose address comes from a user UBO, ~500 draws/frame) | c (in progress, fix/depthground, issue #9) | Eden GM tracking `gpu/vk/eden/shader_recompiler/ir_opt/global_memory_to_storage_buffer_pass.cpp` (NVN-biased then unbiased search, run-time fallback); no fix on main | Log the terrain VS's tracked/fallback stats; have an LDG address loaded from a user cbuf bind as an SSBO (TotK Recomp binds the UBO-held address range), or fix the fallback path; pass + `vk_shader.cpp`/`vk_draw.cpp` binding. Seen on AMD | 2 |
| R002 | 054390e, 7795c0a | `GetCommandMemoryUsed` over-reported for recordings that call others; MacNativeGames traced a renderer heap crash near Zora's Domain to it | c | `host/nvn_native.c` `inline_recording` adds the copied bytes to `hw_used` for both `CallCommands` and `CopyCommands` | Call: +0 command, +24 B control per handle; Copy: + the recording's hardware size kept at EndRecording (in `copy_prefix`). Check NVN 2's sizes against the reference first. Not vendor-specific | 1 |
| R003 | fc2863a | Fatal "nvnCommandBufferFenceSync not implemented" | b | Only a mod plugin (Zonai Fieldworks) recorded it; TotK itself doesn't call it (longshot-coverage.md) | - | 6 |
| R004 | 6029719 (part) | Depth textures read as data (no compare) through linear samplers: blended depths at object edges (positions in mid-air, shadow-mask halos) | c | `gpu/vk/vk_draw.cpp` sampler build forces LINEAR only for compares; no point form for non-compare depth reads | Bind a nearest-filter variant of the slot's sampler for depth-aspect views sampled without compare (sampler cache key + bind in `vk_draw.cpp`). Check with a frame dump first. Not vendor-specific | 4 fix/renderstate: ported (`state_rules::depth_data_nearest`). |
| R005 | 6029719 (patch 0009) | D16 array shadow compares: reference not rounded to 16 bits (acne/stripes) | c (low) | No Dref rounding in Eden's image emit; the fork's shadows look right (branch-shadows) | Round Dref to 1/65535 for D16 views in Eden's SPIR-V image compare emit (or in the depth twin path); depends on the driver | 4 fix/renderstate: not needed so far (no stripe seen). |
| R006 | c4108c4 | RGB565/RGB5A1 channel order wrong | a | `gpu/vk/vk_formats.cpp` (RGB565 -> B5G6R5, RGB5A1 -> A1B5G5R5) | - | 4 |
| R007 | a70b171 | Attribute with no format read wrong | a | `vk_draw.cpp:3998`, `vk_shader.cpp:1857` (unset attribute = (0,0,0,1)) | - | 2 |
| R008 | 119884c | Dashed lines along shadow edges on non-NVIDIA (gather rounding) | a | `device_policy.h` gather_offset -> `need_gather_subpixel_offset` (`vk_shader.cpp` make_profile) | - | 4 |
| R009 | 984c9bc, 45df231 | TXD gradients wrong, so terrain picks the wrong mip | a | Eden's interleaved TXD derivatives; `lower_to_maxwell` TXD fields (5ed00638c) | - | 4 |
| R010 | fc87618, c26c3a0, 7b5265d | Light blocky fringe round objects against clouds/fog on AMD (OpKill breaks quad derivatives) | a | Eden emits `OpDemoteToHelperInvocationEXT` (`emit_spirv_control_flow.cpp`; `support_demote_to_helper_invocation = true`) | - | 4 |
| R011 | c8b88f7, be7ca2c | Every demoted pixel keeps running: alpha-tested grass/foliage pay for discarded pixels on AMD | c | Eden demotes every KIL; no terminate path (`needs_demote_reorder = false`) | Emit `OpTerminateInvocation` when no derivative, implicit-LOD sample or QueryLod follows the KIL (an IR pass plus `emit_spirv_control_flow.cpp`; changes the translator stamp). Measure GPU time first. Mostly AMD | 5 |
| R012 | 09df34a, 5e12c09 | Ballots propagated into branches: Yunobo's ball vanishes, diagonal shadow stripes on sunlit ground | b | Bug in Ryujinx's AST optimizer; Eden emits subgroup ops where they are; wave64 handled (`device_policy.h` warp64, `warp_size_potentially_larger_than_guest`) | - | 2 |
| R013 | c0e66fe | BFE/BFI past bit 31, SHF by 0, unwritten registers undefined | a | Eden `bitfield_extract.cpp`/`bitfield_insert.cpp` edge cases, `integer_funnel_shift.cpp` safe_shift, `emit_spirv_undefined.cpp` zero (EDEN_NX2_UNDEF_ZERO) | - | 2 |
| R014 | 9dd5013, 3fab752 | Mesa folding undefined locals; patch 0014 shaking DLSS | b | Mesa only, and their own translator patch; Eden already zeroes undefined values (R013) | - | 6 |
| R015 | 3b5469a | Compare-sampled R32F/R16 textures (compute) fail on AMD | a | `gpu/vk/depth_twin.h`, `vk_texture.cpp` depth_twin_make (branch-shadows) | - | 2 |
| R016 | ba4eae2, 25b200f | BC 3D textures (agl BC4 volumes) missing on Vega | b | Old AMD driver only; the fork has block-texel views (`vk_texture.cpp:4697`) and a BC-volume guard (`:6144`) | - | 2 |
| R017 | 4d7fa27 | Rainbow blocks on terrain on AMD (square arrays made cube-compatible) | a | `vk_texture.cpp:4727/5889`: the cube flag only for cube targets | - | 2 |
| R018 | c33af60 | RDNA2 depth metadata overwrote the next texture in the pool (garbage band, pink glow) | b | Fork images get their own VMA allocations (`vk_vma.cpp`), not aliased into NVN storage | - | 2 |
| R019 | bca7e8a, 6c445ed, 422e3ba, 43704c0 | Alpha-to-coverage dynamic state and GPL broken on RDNA1/2 drivers | b | Older AMD only (the RX 9070 is RDNA4); Longshot keeps per-driver rules in `device_policy.h` | - | 2 |
| R020 | dc75826, 905e2e7, f278e91, 4c95df3, d98996b, b358b8f, f4f9d6d | Intel/ANV: nothing drawn, crashes, flashes, non-coherent transient memory | b | Intel only; Longshot's own device policy | - | 1 |
| R021 | be759ca | Early fragment tests not honoured | a | `vk_shader.cpp:295` (ctl[0x5b]) and `:1519` | - | 4 |
| R022 | 7ceda94 | A pass with no attachments sized wrong (offset viewport clipped) | a | `vk_draw.cpp:7439` (viewport far corner) | - | 2 |
| R023 | f25c818 | NVN texture sizes (block height nibbles, cube arrays) | b | NVN 1 packaging; the fork has its own NVN 2 texture path | - | 2 |
| R024 | de3ed42, 0beafeb | GPU renders the CPU reads were dropped (camera pick label blinking) | a | Longshot write-back/readback (`vk_memory.cpp`); camera pick fixed by the LDL fix (branch-ultrahand) | - | 3 |
| R025 | 1a9d089, 86470f4 | Grass cut map not returned to the CPU: fire doesn't spread, cut grass reacts to every swing (larger map) | a (verify) | Longshot readback; world-4 showed the grass cut; not tried at Grass distance 200% (branch-shadowq) or with fire | If it fails: make the grown cut map a read-back target | 3 |
| R026 | e2fdb5b, da6f5b0, cabbfc5, a161204 | Falling rain and waterfall splashes missing (partial shader storage writes lost) | a (verify) | Longshot merges by word (`vk_memory.cpp` ~3149, ~4252); no run has reached rain (branch-qa) | Check in a rain run | 2 |
| R027 | a248cc9 | Item icon captures missing parts (draws skipped while pipelines build) | a | fix/nostutter: read-back targets and targets made that frame get their pipeline (`RX_VK_PIPE_READ_BACK`) | - | 2 |
| R028 | 1c5c6fd | Quick menu showed a fused object's thumbnail behind the wheel | b | TotK Recomp's own slot_resolve aliasing; Longshot's texture cache differs | - | 4 |
| R029 | 5dcac19 | Anisotropic setting: speckled fringe round the inventory character preview | done (2027-01-01) | `vk_draw.cpp:4606`: the row's aniso is skipped for one-level images, depth compares and samplers that do not repeat on U and V, as TotK Recomp's | If the fringe shows at 16x: also require wrap on U/V | 4 |
| R030 | 213bc6a, 34b340a, 444abcb, c838d96 | Fatal on a short out-of-memory spell or VRAM pressure | a | `vk_main.cpp:2550` new_handler wait; `vk_texture.cpp` OOM retry; vk_memory budget | - | 1 |
| R031 | da94604 | 645 MiB single staging buffer failed on an iGPU | b | Intel 8 GB shared memory; the fork decodes ASTC on the GPU | - | 1 |
| R032 | 1b48c8d | VRAM exhausted on <5 GiB GPUs (ASTC to RGBA8) | a | `vk_texture.cpp:1222` (ASTC to BC when textureCompressionBC) | - | 5 |
| R033 | 7f1dd27, 3d9c80e | HDR highlights clipped by the game's FSR 1 | b | The Switch 2 Edition outputs its own HDR (fix/dlss); TotK Recomp's HDR is synthetic | - | 4 |
| R034 | 65e6dc5, 0eab458 | Water at a low angle flickers with DLAA (viewport jitter the camera didn't share) | a | fix/taa: jitter in the GPU's copies of the camera block (`vk_temporal.cpp` temporal_note_scene_draw) | - | 4 |
| R035 | cc84958, 77cb787, 0350d91 | Puddle/water surface flickers (volume mask's top face ties with the surface depth) | c (verify) | No volume-mask bias; water never checked (branch-world, branch-taa) | Look at a pond with TAA on and off; if it flickers: depth bias toward the viewer on the volume-mask draws (LEQUAL/GEQUAL only, matched by blend/depth signature), TotK-gated in `vk_draw.cpp` pipeline state. Not vendor-specific | 4 |
| R036 | 40c0071, 7bd579d | Temporal pass vs fog/particles: dust in shrine fog vanishes; ridges get a flickering bright outline | a (`fix/taa2`) | The point moved (S23/S24); Longshot's reactive mask is on by default in TotK, copied only after the composite and before the engine (`temporal_totk_reactive_copy`), so it covers the transparents of the frames whose engine runs at the bloom's start and never the sky or fog (seen with `RX_VK_REACTIVE_DEBUG`: specks on the dust only). DLSS, FSR 3.1 and GSR 2 take it; FSR 4 and XeSS take none | - | 4 |
| R037 | 777def6 | Faded foliage the camera stands in writes an invisible near layer into the MV/upscaler depth | a (`fix/taa2`) | At the effects point the engine reads the depth as it is there (no draw after the G-buffer writes it before that point at Lookout Landing); an engine at the bloom's start reads a copy taken at the effects point (`totk_depth_copy`, `RX_VK_TOTK_MV_DEPTH=0` off). Not seen in a forest yet | - | 4 |
| R038 | ad3ecd8, 1d49f64, 9c0dc49, 8dc1fe1 | Trails behind moving characters (camera-only motion) | c | branch-taa stage 4 and branch-taa2 step 4 not done; `actor_motion` is OoT's | Per-object pass: redraw draws that read a user bank with last frame's banks (TotK Recomp `vk_mvobj_*`); bias/reactive mask from G-buffer c0 green (object class); `vk_temporal.cpp`, `totk_taa.h` | 4 |
| R039 | fd08b5c, efb8962 | Distant Depths blocks flash darker/lighter with DLSS auto exposure | c (low) | **fix/quality: an option** (Fixed upscaler exposure, off). Before: `vk_dlss.cpp:1478` set AutoExposure when hdr (TotK's pre-bloom input counts as HDR); FSR 4 and XeSS the same | A fixed-exposure option (TotK Recomp made it optional, off by default). NVIDIA, FSR 4, XeSS | 4 |
| R040 | 28f3fcc | Texture mip bias for the upscaler | a | `vk_draw.cpp` upscale_lod_bias (log2(render/output) - 1) | - | 4 |
| R041 | a02413d, 27df2d8, 0608886, b8800ba | Upscaler armed on the wrong target (dark frame after the quick menu, icon stretched over the menu, camera rune) | a | `totk_taa.h` bloom_start shape rule, whole-viewport rule (4756f44d9); taa-move: inventory right. Quick menu and camera rune not checked | - | 2 |
| R042 | db2e17f, 6d077a9, 9263989, be5f4db, 438aa41 | The game's FXAA/scale draw over the upscaler's picture (tonemap lost, double scaling) | a | `vk_temporal.cpp` totk_scale_draw (behind `RX_VK_TOTK_UPSCALE=1`, not run yet) | - | 2 |
| R043 | 5b23d66 | Whole picture wobbles with DLSS/DLAA | a | fix/taa jitter arithmetic (`temporal_totk_viewport_jitter`, run taa-cam-alt) | - | 4 |
| R044 | 581c1ec, a3fee27, 6ff98e2, f804fac, 43bd965, 10990be, 4edf63a, aa60148, bc5eb0c | Contact shadow / PCSS fixes | b | Features the fork doesn't have | - | 4 |
| R045 | 4e34647, 3a8f93c, 0ae38dd, 0f2cc10, 6807894, 9a81e3e, 3675286, f26a928, 36a83bd, 35b3d37, 9d95cbd, 708e0cf, 0adcc96, d735736 | Black strip, stretched slabs, stale targets, use-after-free, recorder issues | b | TotK Recomp's own chunked replay, shadow storage, sync_ahead and recorder | - | 2 |
| R046 | 710b7f5, 0fcc728, 04fd003, efe9686, c5b1cc7 | Device-lost report contents | a | `vk_draw.cpp:7151` device_fault_report, Longshot's crash report | - | 6 |
| R047 | 47eb44d | Dynamic resolution read a wrapped GPU timestamp | b | Fork holds dynres at 100% (totk.dynresScale, branch-dynres) | - | 4 |
| R048 | ea55586 | FXAA not found on 1.2.1 | b | Version-specific | - | 6 |
| R049 | dbe8daf, f7e5639 | Shader preparation dies with a driver crash | a | branch-precache (driver-crash retry already here) | - | 1 |
| R050 | 582f675 | Wider than 16:9 drawn wrong | a | fix/display | - | 4 |

Counts: a 25, b 15, c 10.

### Top gaps

1. **R001 Depths terrain on AMD** (impact 2): finish fix/depthground. Find why the user-UBO-addressed vertex buffer isn't tracked or bound by Eden's GM pass.
2. **R002 GetCommandMemoryUsed with CallCommands/CopyCommands** (impact 1): a small change in `host/nvn_native.c` `inline_recording`. A heap crash near Zora's Domain is a known result on Switch 1.
3. **R038 moving objects in the temporal pass** (impact 4): per-object motion, so characters don't leave trails under FSR 3.1, DLSS and the others (R037, the separate depth, is on `fix/taa2`).
4. ~~**R036 particles and fog through the temporal pass**~~: on `fix/taa2` (the effects point and the reactive mask).
5. **R004 depth read without compare through a linear sampler** (impact 4, any vendor): add a point-sampler variant; check with a frame dump first.

Next: R035 (water flicker, check at a pond), R011 (demote perf on AMD, measure first), R039, R005.
To verify (marked a): R025 grass cut map at Grass distance 200% and fire spread; R026 rain and waterfall splashes; R041 quick menu and camera rune with the upscaler on; R029 inventory preview at 16x aniso.

## 5. Host and game fix commits


Source: `git -C D:/git/totk-pc-recomp log` with the fix-word grep over `runtime recomp` minus vk/spv/ui/third_party (383
commits). Renderer, perf-tracing, UI/menu, installer, settings-text and docs commits dropped; the rest grouped.
Status: a covered, b not needed, c gap. Impact: 1 crash/hang, 2 rendering, 3 gameplay/audio/input/saves, 4 quality,
5 performance, 6 other. Fork paths relative to the worktree root, checked on main f588494a7; S1 addresses are TotK Recomp's 1.4.3 `main+`.

| ID | Source ref | Symptom | Status | Where / why | Port plan (files; vendor) | Impact |
|---|---|---|---|---|---|---|
| H001 | c294397, 3984344 | Lock-wait loops hang forever: clang hoisted a plain guest `ldr` poll out of the loop (fight hangs) | a (verify) | Lifter polls every back edge (`builder/crates/llvm/src/lib.rs` `poll()`: monotonic flag load + conditional opaque `a64_poll_cur` call), so LICM cannot hoist. Not proven against GVN loop-load PRE, which may move the reload into the cold poll path (monotonic loads do not clobber for MemDep). S2 main also turned all exclusives into LSE and many polls into `ldapr` | Add an llvm test: lift `ldr w9,[x19]; cmp; b.eq loop` at the build's -O, assert the load stays on the no-poll path; if not, mark back-edge loads in spin loops volatile (or make the poll a `seq_cst` fence). Not vendor-specific | 1 |
| H002 | f3efc58, 8fde60d | Charged spear hit above 60 fps: hit pool (10) full, empty list's stale slot passed to hit handler -> fault | c | Not found (`docs/totk/branch-realtime2.md`: shape search over S2 main failed). Lifted code may read a stale but mapped pointer instead of faulting: silent wrong hit, not crash | Read the S1 function from TotK Recomp's generated C/`patches-v143.txt` (main+0x2906d98/+0x2906dc0/+0x2906df0), match in S2 by call targets (hit handler at S1 main+0x870158), add `totk.spearHitList` branch site sending both count==0 branches to the game's check (`game/sites/sites.toml`, `host/totk_frame.c`). Any vendor | 1 |
| H003 | 507e27d, b80a568, 42c4587 | Random crash in main+0x1bd0138: optional ref at obj+0x6b0 holds -1 / freed holder (<4 GiB) | c | No `optref` site; `host/totk_pick.c` guards only the object pick reads (camcrash notes S1 link fn main+0x155ec = S2 `f_8018d6ac`) | Find S2 equivalent of main+0x1bd0138 among callers of `f_8018d6ac` (cbz on [x,#0x6b0]); branch site turning cbz into "null or <2^32 or negative" -> null path; `HOS_TOTK_OPTREF_GUARD`. `game/sites/sites.toml`, new `host/totk_guards.c`. Any vendor | 1 |
| H004 | dde624e, 5d8c2ce | Stale Recall/Ultrahand target crashes (holder reused) | c | Not ported (`branch-camcrash.md` line 89 says the abilities' pick is unguarded) | Replace-site at S2 of main+0x1bd01c4 (ability target load) calling a checker like `totk_pick.c`'s (holder, actor, component, +0x90 readable and not in code/rodata), answer 0. Reuse `host/totk_pick.c`. Any vendor | 1 |
| H005 | dde624e (report part) | Model scene report loop crash on negative handle / row >= 0x8000 | c | Not ported | Locate S2 report loop by the S1 site in `patches-v143.txt` (set `report`), branch site to the handle reset. `game/sites/sites.toml`, `host/totk_guards.c` | 1 |
| H006 | cad5b0c, 065428c | Step < 1/240 s: Havok OOM abort / contact-setup crash on 240+ Hz | a | `host/totk_frame.c` floors step at 1/240 s, cap 240 (`branch-realtime2.md`) | - | 1 |
| H007 | 8235ea8 | Hook's register write-back lost (callee-saved kept in locals) -> vtable overwritten | a | `builder/crates/llvm/src/sync.rs`: a host call with the context keeps nothing, all registers reloaded after a site callback | - | 1 |
| H008 | cacbdf2 | Thread exit via CRT longjmp fast-fails under forced CFG | a | Fork never calls CRT longjmp: own naked `recomp_sj_longjmp` (`host/hos_setjmp.c`), fibers via SwitchToFiber | - | 1 |
| H009 | 213bc6a | Short commit-limit spell ends the game | a | `host/mkw_glue.c` `commit_on_touch` -> `commit_wait` at ERROR_COMMITMENT_LIMIT; `hos_mem.c` refusal path | - | 1 |
| H010 | 34b4fae, 7310481, ec9029d | No AVX2/FMA CPUs crash / wrong fma | b | Release refuses non-v3 CPUs (`builder/crates/build-compile/src/toolchain.rs` `cpu_too_old`); a source build compiles for the CPU | (only if v2 releases wanted: check llvm-mingw `fma` rounding) | 1 |
| H011 | 037a39d, bb6523a, 0c5ef2d | Sound gone above ~200 fps (command ring fills, game mutes) | a | Site `totk.audioDrain` (78d4b601), `tests/test_totk_audio_drain.py` | - | 3 |
| H012 | ea72b01, 8c53e62 | Device-paced back-to-back audio frames: AUX clicks, progressive sound loss | b | Fork's API-level mixer runs on its own 5 ms grid (`host/nn_audio.c` `audio_mix_deadline`), not device-paced | - | 3 |
| H013 | b44caca | Voice consumed count rounds apart from mixer step: skipped source sample | b | Fork advances voices in the mixer loop itself (`nn_audio.c` ~801, `frac += step`), no separate count | - | 3 |
| H014 | 42a1d32 | Stalled device fills 340 ms ring: lasting delay | b | waveOut with fixed blocks drops frames when behind, reopens after 1.5 s stall (`nn_audio.c` `output_frame`) | - | 4 |
| H015 | 41eb234, f0011b8 | Shared fonts handed encoded: CJK face nameless, wrong metrics / lost ellipsis | b (fix/quality: zh-Hans and ko runs right, the RomFS's own CJK fonts) | `host/nn_applet.c` pl HLE returns an empty font of size 0. S2 RomFS rebuilt `Font/*` for zh/ko, so may not matter; no zh/ko game run done | Run with game language zh-Hans/ko; if text wrong, port TotK Recomp `runtime/ov_system.c` font_data (MIT, BFTTF XOR decode, sfnt at Address, header at -8) into `nn_applet.c`; fonts from the user's firmware dump only | 3 |
| H016 | 3a556c5 | amiibo UID took BCC0, ModelInfo series/type swapped, model no. endian -> wrong rewards | a | `host/nn_nfp.c` GetTagInfo (skips BCC0), GetModelInfo (series 0x5a, type 0x57, number LE) | - | 3 |
| H017 | fb252eb, 44df5ae | Lightning chances per frame: storms twice as frequent at 120 fps | a | fix/shadowq: `host/totk_quality.c`, sites `totk.lightningFar/Near/Flash` + `totk.lightningScale` (`branch-shadowq.md`) | - | 3 |
| H018 | c4928ff, 02220fc | Tenbez Shrine launchers too slow above 30/60 fps (ball misses) | a | `totk.shutterSpeed` (fix/gameplay60, branch-gameplay60.md) | Hand check in the shrine at 120 | — |
| H019 | 0681133 | Climbing slow above 60 fps | a | `totk.climbFactor` | - | 3 |
| H020 | bb1b675 | LOD / pre-actor fades stall above 60 (increment truncates to 0) | a | `totk.fadeMeshA/B/C`, `totk.fadeActorA/B`, `totk.fadeFloor` | - | 3 |
| H021 | a80c78f, f482217 | Equipment switch cooldown stuck above 60 | a | `totk.cooldownFloor` | - | 3 |
| H022 | d726630, 138a7d3 | Unchanged commits churn saves/backups; full copy per commit | a | `host/nn_fs.c` journalled commit: noted (written) files only, 0 notes returns at once | - | 3 |
| H023 | 65fd631 | Commit fails when a scanner holds a file under save/<uid>: hours lost | b | Fork commits per file with a journal replayed at start, no directory rename | - | 3 |
| H024 | 6fca957 | Commit held game thread 95-135 ms at every save | c (measure) | Fork's `save_publish` runs synchronously on the game's thread (copies + fsyncs) | Measure `fs: Commit ... in X ms` (fs trace) at autosave; if >16 ms, run publish on a worker with writes/Unmount/next Commit waiting (pattern of TotK Recomp `fs_host.c`); keep quicksave's `hos_fs_save_commits` ordering. `host/nn_fs.c` | 5 |
| H025 | 0214137 | Focus mode 2: main thread parked out of focus, load never finishes | a | `nn_applet.c` `GetCurrentFocusState` always InFocus, `SetFocusHandlingMode` no-op | - | 1 |
| H026 | d81249f, 24c4a27 | Game input blocked forever after menu close (held stick/key) | b | TotK Recomp's own menu input gate; fork's menu/input path is Longshot's (`nn_hid.c` release wait) | - | 3 |
| H027 | 58fd4f6 | Pad presses reach game behind Steam overlay | a | `nn_hid.c` `game_in_front` decides; builder-owned pads | - | 3 |
| H028 | 0efa904, 45a0cd1, dc13b19, 96a8090 | Gyro drift / bias inherited across pads | a | `host/hos_motion.h` learns bias while still, per pad, zero-drift threshold | - | 3 |
| H029 | 101f2c8 | Loader threads hold a virtual core through fs/NVN pool calls | a | `nn_fs.c` `hos_vcore_away/back` around file I/O | - | 5 |
| H030 | 95ae916, 2d92565 | 20 us sleeps take 500 us; OS wake on every short wait | a | `hos_thread.c` sleep_ns timer + pollers, `hos_spin_ns` spin before sleep | - | 5 |
| H031 | 8e15d70 | 128-bit divide per clock read (5 % of samples) | a | `hos_thread.c` `hos_now_ns` ns_per_tick fast path, `hos_ticks` direct | - | 5 |
| H032 | 1f4c6fc | Game's zstd decodes lifted (slow loads) | c | `game/sites/sites.toml` `zstd.frames`/`zstd.stream` have only `builds.e0f3ccfa` (OoT) | Add `builds.6fc84352` entries: MultiFrame S2 main+0x388de0 (DDict wrapper +0x388dc0), check args vs signature, compare both ways like TotK Recomp `TOTK_ZSTD_CHECK`; `host/hos_zstd.c` already decodes | 5 Done on fix/perf (branch-perf.md). |
| H033 | a6c33b0, 1c1ff97 | Dynamic res below 100 % at big scenes: FXAA skipped (no AA) | a | fix/dynres: `host/totk_dynres.c`, sites `totk.dynresScale`, `totk.sceneLimit` (`branch-dynres.md`) | - | 4 |
| H034 | c50f311 | Non-ASCII install path loses RomFS/profile | a | Fork's file layer converts UTF-8 to wide (`host/hos_file_windows.c`) | - | 1 |
| H035 | 67116a3 | zh-CN/zh-TW config codes showed Japanese | b | TotK Recomp ini spelling; fork's Game language is a code list | - | 3 |
| H036 | fa94e36 | ExeFS patches writing .data/.rodata refused | a | `builder/crates/game-files/src/patches.rs` `apply` writes any byte into main before lift | - | 6 |
| H037 | 59c8d20, 3dd7f84, b672c64, ac69f39, 1bebcfd | RomFS mods, restbl merge, pack sizes, cheats | a | fix/hostfeat (`host/restbl.c`, `romfs.c`, cheats) | - | 6 |
| H038 | dcf9c3d, 970d589 | Mod's layout archive loses ultrawide edits | a | `host/totk_layout.c` edits whatever archive is served, skipping values a mod changed | - | 4 |
| H039 | 0db730e, 4a59088, 00b04df | Missing layout folder stretches HUD | b | Fork makes layouts in memory (`totk_layout.c`, cache) | - | 4 |
| H040 | e69ee44, df9ba65, 8ac207f, a57ea11, da86c39, eebf17f | HD packs run out of TextureHeap | b | S2 HeapDef TextureHeap 4.4 GiB (`branch-hostfeat.md`); large outputs via `host/totk_heap.c` | - | 6 |
| H041 | 9dea4b5, 6f97dca, a81324c, ed8fa04, 3fe8d7a, ece386d, c477b67, aa184f9, 77f34a0, b9b8f3d, d865000, b488d9e, b94e812, a5c3e0f, 2d6fba7 | Mod plugin (exlaunch) crashes/hangs | b | TotK Recomp-only plugin system (1.4.3 NROs) | - | 6 |
| H042 | 233d552, 5b840c4, 7544cfd, ff5706c, 8dd7e20, fd994bc, 37551ae | Linux TLS/fiber stacks, thread id, AppImage | b | TotK Recomp's Linux runtime; Longshot guest TLS is in the context | - | 6 |
| H043 | c0a8568, 0e1ddb4, b870a9f, 8eec0ee, 9d66735, 59e4ed9, 4c4bd8c, 61d0075 | 1.1.0 / 1.2.1-only fixes (Autobuild null on 1.2.1, etc.) | b | Fork is one build (S2 1.4.3-based) | - | 6 |
| H044 | 659a2fa, dafc35f, e85a5ff | free_cores crash, preemption timing | b | TotK Recomp's 3-core kernel; fork uses Longshot's vcores (6 cores) | - | 6 |
| H045 | 5c48f62, 2fe6a6d | FPCR/MXCSR fast-path checks (perf, bit-identical) | b | TotK Recomp's C FP helpers; fork's `builder/crates/sem` FP lowering differs | - | 5 |
| H046 | 6e97728, 06d70d0, 6e9ca1e, 869edd4, efeea51, e451ce6, 23d24bb | Crashes with no/poor report | a | Longshot crash record (`host/hos_crash_record.c`, `builder/crates/crash`) | - | 6 |
| H047 | 939eeed, 27f4d40 | Mouse shake keeps stick at full tilt / detach by shake | a | fix/handmouse: `hos_totk_shake_step` (TotK Recomp `mouse_shake_step`), `totk.handInput` (`branch-handmouse.md`) | - | 4 |
| H048 | 22005e7 | Full map names/icons cut off on non-16:9 | a | 28 `totk.map*` bound sites (`host/totk_display.c`) | - | 4 |
| H049 | 6370c7c, ab35619 | Heap committed up front | b | Fork commits the heap on touch already | - | 5 |
| H050 | 86470f4 | Grass cut map grown by grass range > 112 not written back to the CPU: cut grass reacts wrong | b? (fix/quality: cut grass stays cut at 200 % as at 100 %; sound by ear left) | fix/shadowq ported `grass` (`totk.grassCut`, `totk.grassCutPx`); cutting grass at 200 % tried on fix/quality (`branch-shadowq.md` line 116) | Cut grass at `HOS_TOTK_GRASS_RANGE` 200 %; if wrong, make the GPU-written cut map read back at fence waits (renderer write-back, `gpu/`); generic | 3 |
| H051 | 581b5a8 | Gamepad dropped from poll after menu change | b | TotK Recomp menu code | - | 3 |
| H052 | 2cc0a4e | Mod file named for another version left out | b | Version-suffixed names are S1's | - | 6 |
| H053 | 3b97936 | Stale kept restbl table | b | Fork fits the S2 table per build (`host/restbl.c`) | - | 6 |

Counts: a 26, b 18, c 9 (53 rows).

### Top gaps

1. **H003/H004/H005 crash guards** (optref +0x6b0, ability target, model-scene report): random long-session crashes on S1
   players' dumps; same game code in S2. Locate via callers of `f_8018d6ac`; add sites in a new `host/totk_guards.c`.
2. **H002 charged-spear hit list above 60 fps**: crash on S1, silent bad hit or crash here. Needs the S1 function's
   shape from TotK Recomp's generated code to find it in S2.
3. **H001 spin-wait reloads (verify)**: one LLVM test proves the back-edge poll keeps a plain poll load in the loop;
   if GVN loop-load PRE moves it, hangs like TotK Recomp's fight hangs are possible.
4. **H018 Tenbez Shrine launchers above 60** (`SpeedForOunce` reader) and **H050 grass cut map at 200 %** (verify).
5. **H032 native zstd sites for 6fc84352** (load times), then H015 CJK fonts (verify with a zh/ko run) and H024 commit
   timing (measure).
