# Where Longshot assumes Ocarina of Time (or Mario Kart World), and what TotK needs

A map of every place in this tree that is written for Ocarina of Time (build `e0f3ccfa`) or Mario Kart World (build
`d00e4f39`) and would break, misbehave or need a gate when the game is TotK's Switch 2 Edition (build `6fc84352`).
Read against commit `3d994c7f` (2026-12-03). Ordered by when each bites: the build, the boot, then the game side and
the rendering. Each row: file and function, what it does, what TotK gets, and the smallest change.

Verdicts: **done** (already changed in this fork), **gate** (keep OoT's behaviour, off unless the build is OoT's or the
site it serves is placed), **generalize** (make it work for both), **leave** (harmless or generic).

## TotK's image, for reading the addresses below

Computed from the ExeFS NSO headers the way `builder/crates/image/src/build.rs` `Image::build` lays them out (ASLR 0);
the first run's log agrees (progress.md, "The image").

| Module | Base | End | Segments |
|---|---|---|---|
| rtld | `0x80000000` | `0x80020000` | |
| main | `0x80020000` | `0x83c50000` | text `0x80020000`+`0x2c9b3a0`, ro `0x82cbc000`+`0xa077b4`, data `0x836c4000`+`0x4cc128`, bss `0xbfed8` |
| subsdk0 | `0x83c50000` | `0x83d90000` | |
| sdk | `0x83d90000` | `0x84d80000` | data `0x84b37000`+`0x61870`, then bss to the end |

So OoT's code addresses (`0x80..`–`0x83..`) land inside TotK's main, and OoT's data holders (`0x84b..`–`0x84d..`)
land in TotK's sdk (.rodata below `0x84b37000`, .data, then .bss): a read there returns TotK's SDK state, not zero. Addresses at `0x84d80000` and above are
past TotK's image.

## 1. Build (builder/)

| # | File, function | What it does | TotK | Change |
|---|---|---|---|---|
| B1 | `game-files/src/checks.rs` `SUPPORTED_BUILD`, `check`, `check_build_in`, `exefs_problem`; `build-driver/src/read.rs` `ReadStage::read_exefs` | refused every build but `e0f3ccfa` | refused | **done** in `7ac90ad3`: `SUPPORTED_BUILDS = [TOTK_BUILD, OOT_BUILD]`, `is_supported` |
| B2 | `game-files/src/nup.rs` `Nup::pick_title(None)` (callers: `checks::check`, `read.rs` `read_exefs_of` and `ReadStage::romfs`, `title::from_nup`, `examples/nup.rs`) | took `max_by_key(version)`; OoT's .nup is base `0400486024DEC000` v0 plus update v131072, both with an exefs | TotK's two titles are both version 0 (title 0 `0400F2C0115B6001`: exefs dir 1, romfs dir 2, 305,872 files; title 1 `0100F2C0115B7001`: exefs `NONE`, romfs 15,654 files). `max_by_key` returns the last maximum, the add-on, whose exefs walk is empty: "no exefs/main". | **done** in `ef80be1e`: the newest title whose exefs holds a file (`Nup::is_program`), `Nup::add_ons` for the rest |
| B3 | (same, the romfs) | the build indexes the picked title's romfs | All 15,654 files of title 1 are also in title 0's romfs under the same names with the same SHA-256 in their TOC records: the base romfs is already complete, upgrade included. | **leave**: index title 0 alone. `MountAddOnContent` (host, not implemented) can be answered from the same index |
| B4 | `checks.rs` `NEEDED`, `romfs_missing` | the romfs must hold `Pack/ZsDic.pack.zs`, `System/Resource/`, a `*.Nin_Ounce_NVN2.HeapDef.byml.zs` | TotK has all three (`System/HeapSize/Product.Nin_Ounce_NVN2.HeapDef.byml.zs`) | **leave** |
| B5 | `checks.rs` `damaged_note` | says "a complete dump is about 23.8 GB, an incomplete one 23.3 GB" | TotK's .nup is 19.5 GB | **done** 2027-01-01: the sentence gives TotK's size |
| B6 | `game-files/src/title.rs` `known_name` | OoT's id only gets the name with its colon | TotK's name comes from title 0's metadata (kind 5), colon dropped by the dumper | **generalize**: add `0x0400F2C0115B6001` "The Legend of Zelda: Tears of the Kingdom" (cosmetic) |
| B7 | `image/src/build.rs` `Image::build` | NSO modules back to back from `0x80000000`, imports bound, no NRO | generic; `libPorterDll`'s 29 imports bind to trampolines (stop if called) | **leave** here; the host needs `nn::ro` that declines (H13) |
| B8 | `build-driver/src/hle.rs` `hle_set`, `OS_NAMESPACES` | host `imp_*`/`HLE()` names ∩ module symbols, every sdk `nvn*`, OS-facing free functions of 41 namespaces as logging stubs returning 0 | generic (first build: 531 HLE, 22 NVN, 160 stubbed). `ro` is in `OS_NAMESPACES`, so `nn::ro::*` returns 0 ("success") without loading anything | **leave** the set; implement `nn::ro` (H13) |
| B9 | `lift/src/whole/edits.rs` `Edits::new`, `edits/src/lib.rs` `plan_edits` | the "supported build's patches" of the doc comments are gone: the edits are the placed sites plus the host's entry hooks | entry hooks are `memcmp memcpy memmove memset strcmp strlen` (sdk symbols): 6 functions edited in the first build | **leave** (fix the stale doc comments some day) |
| B10 | `game/crates/site-table/src/tables.rs` `load`; `builder/crates/sites/src/lib.rs` `find_unlocated`, `apply` | a build with no `builds.<id>` entry is not refused outright: every one of the core's 223 sites (all required, all with a `signature`) goes to `find_unlocated`, which looks for OoT's 2-to-3-word masked signature in TotK's main; one required core site not found exactly once makes it `None` (nothing placed) | nothing placed in the first build, but only because at least one of 223 short OoT signatures is not unique in TotK. A future table edit could let OoT hooks land in TotK code. The 6 mods' `sites.toml` (camera-centering, shadows, sprint-walk, text, voice-language, widescreen) are read only when the core's load is `Some` | **gate**: in `load`, `if !named { return Ok(None) }` for the core (no core row names the build: unsupported, place nothing), or make signature-only finding opt-in per table |
| B11 | `sites/src/named.rs` `parse_named`, `lift/src/whole/mod.rs` (`locations.c`) | the named locations of the build only | none for TotK: `gen/locations.c` empty, every `Location::addr()` 0 | **leave**: this is what keeps most of the game side inert |
| B12 | `assets/profiles/guest.profile.xz` (OoT's), `profile/src/lib.rs` `Profile::never_ran`, `build-compile/src/options.rs` | hot units at O2, never-run units at O0, by entry + code hash; "never ran" only for the profile's own build | no cold units, ~no hot ones: every one of TotK's 386 units at `LONGSHOT_IR_LEVEL` O1 (compile 181 s, fine) | **done** 2027-01-01: TotK's own profile is committed in its place ([branch-deck41.md](branch-deck41.md)) |
| B13 | `assets/profiles/longshot_vk.profdata.xz` | the renderer's own PGO | recorded on OoT: 6 % more instructions in the renderer's threads than TotK's own | **done** 2027-01-01: TotK's own recording in its place ([assets/profiles](../../assets/profiles/README.md)) |
| B14 | `build-assets/src/texts.rs` `STRINGS`, `make` | rewords OoT's ocarina microphone hint in `LayoutMsg/ActionGuide_00.msbt` of each `Mals/*.sarc.zs`; `msbt_strings` takes UTF-8 MSBTs only | TotK's `Mals/<lang>.Product.142.sarc.zs` (15 languages): no such string; 0 reworded, the step reads 15 archives for nothing | **done**: `build-driver/src/build.rs` `oot_assets` |
| B15 | `build-assets/src/prompts/mod.rs` `FONT`, `layout.rs` `LAYOUTS`, `textures.rs` `TEXTURES` | the button prompts from `Font2/Scalable/External.Nin_Ounce_NVN2.bfotf.zs` and `UI/Layout2Archive/Common.Product.100.Nin_Ounce_NVN2.{blarc,bntx}.zs` (ocarina icons, Talk ring) | none of them exist (TotK: `Font/Font.Nin_Ounce_NVN2.bfarc.zs`, `UI/LayoutArchive/Common.Product.140.Nin_Ounce_NVN2.blarc.zs`): the step fails, a finish warning | **done**: TotK's own prompts (`build-assets/src/prompts/totk.rs`) |
| B16 | `build-assets/src/census.rs` `FOLDERS`, `archives` | every BNSH under `Shader/ Layout2Shader/ Lib/ Movie/ Effect/` into `longshot_shaders.bin` for the first start's precompile; `gpu/vk/vk_shader.cpp` reads every stage as Ampere (128-byte header, `LowerToMaxwell`) | TotK's romfs holds both platforms: `Shader/` 11 `*.Nin_NX_NVN.bfsha.zs` beside 11 `*.Nin_Ounce_NVN2.*`, `Effect/` 1,593 `Nin_NX_NVN` beside 1,587 `Nin_Ounce_NVN2`, `Lib/` 3 beside 4 (`Lib/NintendoSDK/TextureShader.bnsh` is the NVN 2 one). The census took them all (first build: 23,943 programs from 27,986 stages): the Switch 1 (Maxwell) stages would be translated as Ampere | **generalize**: skip any file whose name has `.Nin_NX_NVN.` (keep unsuffixed files); before the first shader preparation (`--no-prepare-shaders` dodges it today) |
| B17 | `build-assets/src/pipelines.rs` `ship`; `assets/pipeline_states/tour.bin.xz`, `contrib/` | OoT's pipeline lists, keyed by OoT stage code hashes, built before the title | none match TotK's stages: counted `missing` at prepare (`gpu/vk/vk_draw.cpp`, the shipped list's prepare), time only | **done**: `oot_assets`, and the lists are no longer in the repository |
| B18 | `build-assets/src/hero.rs` `RECIPES` | the launcher banner from OoT's `Event/Movie/Dm_StaffCredit_0005.webm` | no recipe: no banner | **leave** |
| B19 | `build-compile/src/rust.rs` | the game side (`liblongshot_rs.a`, `game/crates`, every system mod) is always compiled and linked (cargo in a checkout) | nothing is gated at build time | **leave**: the game side is gated at run time (section 3) |
| B20 | `recomplauncher.json` (`nup_build_id`, the dump label), `README.md`, `scripts/longshot_saves.py`, `game/crates/modtool/src/emulators.rs` `TITLE` | OoT's id, version and build in texts and the emulator mod import | launcher and tools only | **generalize** when the launcher or `mod import` is wanted |

## 2. Boot (host/)

| # | File, function | What it does | TotK | Change |
|---|---|---|---|---|
| H1 | `host/hos_main.c` `hos_game_is_mkw` (MKW's id `d00e4f399e411d0613aa8d26b1c02fef`); users: `hos_thread.c` the idle-loop skip at lr `0x825c6844`, `nvn_native.c` `hos_mkw_pacer = x19` at lr `0x806bce28`, `nn_vi.c` the pacer's interval write (`+0x210`) and log (`G64(0x837de940)`) | MKW's frame pacer and idle loop | all behind `hos_game_is_mkw()` (false) or `hos_mkw_pacer` (stays 0). In TotK `0x825c6844` and `0x806bce28` are main text and neither follows a `bl` | **leave**. Add `hos_game_is_oot()` and `hos_game_is_totk()` beside it (full ids) for the gates below |
| H2 | `host/hos_mem.c` `hos_mem_init` | OoT gate: `output_boot_enabled` (a 7.5 MiB host-owned output preview region at a 1280x720 boot) only for `e0f3ccfaf50065ae4ea01eb5aeb13b1a45da3348`. Every build: `hos_total_memory` 9809 MB (the Switch 2 application's, `memory_mb` overrides), heap from `0x10_0000_0000` up to the lowest address region in the 512 GB window, regions top-down | TotK gets the generic layout. `QueryMemoryInfo` (same file): TotK's heap is total − used − 1080 MB (`0x43800000`, a TotK Switch 1 finding): first run 10.3 GB available, host heap 8,638 MB. TotK Switch 1 had a 3285 MiB pool (`0xCD500000`) and a 4 GiB heap cap plus extras (totk-pc-recomp `runtime/memory.c` `mem_init`, `resolution.c` `res_tex_heap_extra_bytes`); the Switch 2 HeapDef grows its heaps by about 5.4 GiB over 1.4.3 (TextureHeap +3.9 GiB, VirtualAddressMemory +1.0 GiB, Graphics, Actor, GameTerrain, Physics, the new Porter heap) | **leave**: 9809 MB holds it. A `memory_mb` set low for OoT would starve TotK: say so in the log |
| H3 | `host/nvn_native.c` `devinfo[]` (`[0]=231`, `[1]=40`) | API 231.40 because OoT (SDK 22.2.8) skips its graphics setup below minor 40 | TotK main checks at `0x80c3059c`: `nvnDeviceGetInteger(API_MAJOR) == 231` and `API_MINOR >= 30` (`b.lt`): 231.40 passes | **leave**. The other ids come from OoT's driver; TotK's older NVN 2 is a prefix of the enum (longshot-coverage.md: check object layouts) |
| H4 | `host/shadow_slot.h` `hos_shadow_slot_side`, `nvn_native.c` `shadow_slot_layout` (from `nvnTextureBuilderGetStorageSize` / `...Alignment`) | every 2D, one-level, NVN format `0x34`, square texture 385–1920 px answers the storage of the next multiple of 384 (`shadow_bucket`, default 384) | ungated: any such TotK target gets more storage than its layout, and the first-fit order of TotK's render-target heap changes; TotK not checked for aliasing over that storage | **gate**: step 0 unless OoT (keep `shadow_bucket` as an override) |
| H5 | `host/scene_format.h` `hos_scene_format`, `nvn_native.c` `made_desc` | 2D one-level `COMPRESSIBLE`-only R11G11B10F targets made as RGBX16F while `hos_scene_rgba16f` (`nn_vi.c`: `hos_scene_rgba16f_wanted && hdr_native`) | `wanted` is set by the hdr system mod (`game/mods/hdr/src/lib.rs` → `game_core::render::want_scene_rgba16f`), which has no sites and runs on TotK. With HDR Native + PsychoV35, TotK's R11G11B10F targets change format and size (OoT's own comment: under its Vanilla tone map the same storage is aliased as RGB9E5 through R32UI views) | **gate**: `made_desc`'s `on` false unless OoT, or unless the site `render.sceneFormat` is placed |
| H6 | `host/hos_thread.c` `GetSystemTick` HLE → `game_clock_read_lr` / `game_clock_read` (`game/crates/game-core/src/video.rs` `CLOCK_READ_LR = layout::video::GRAPHICS_MODULE_CLOCK_READ_RETURN = 0x8348c770`) | when the tick's caller returns to OoT's graphics-module clock read, `x19` becomes the graphics module; `game_presented` (`nn_vi.c`) then writes the module's limiter and nominal rate every present | `0x8348c770` is in TotK main's .rodata (`0x82cbc000`–`0x836c37b4`): never a return address, so `video::presented` stays inert. Safe by luck | **gate**: `game_clock_read_lr` returns 0 unless OoT |
| H7 | `host/nn_applet.c` `hos_rt_pool_size` (OoT's 0x13100000 render-target pool, scaled) | called from the site `output.rtPool` | inert (no site) | **leave** |
| H8 | `host/nn_hid.c` `oc_track`, `oc_pad_word`, `game_note_wait*` (ocarina), `hos_sprint_input`, `game_walk_read`/`game_walk_stick`, `game_flight_shortcut_ready` | OoT's ocarina note controls, Sprint, Walk, the flight shortcut | the note wait is set by ocarina sites (0: inert); Sprint runs while the sprint-walk mod runs (it starts on TotK) and may change the buttons word; Walk scales the movement keys (generic) | **leave** here; hold the mod (section 3, the mods table) |
| H9 | `host/hos_main.c` widescreen block → `game_wide_picture` (`longshot-game/src/sysmods.rs`, `sysmod_widescreen`) | on a screen not 16:9 (the Aspect ratio row is on by default) sets `hos_wide_out`, `hos_wide_scene`, `hos_aspect_ratio`, read by the widescreen sites, `nn_applet.c` (pool size) and the present (`gpu/vk/vk_replay.cpp`, `vk_present_rect.h` `present_rect`) | TotK has no widescreen sites: it draws 16:9 and the present stretches it to the monitor's shape | **gate** (rendering): `game_wide_picture` returns 0 unless the widescreen sites are placed (`game_sites::placed`) |
| H10 | `host/prompts.c` `own_sizes`, `game_table`; `FONT_ROMFS`, `TEXTURES_ROMFS`, `LAYOUTS_ROMFS` | serves the resource size table with the prompts font's entry raised | TotK's tables (`System/Resource/ResourceSizeTable.Product.143.Nin_{NX_NVN,Ounce_NVN2}.rsizetable.zs`) have no entry for OoT's font, and no `prompts/` was built: "the game's own size table" | **leave** (inert); `game_prompts_pool` (`nvn_native.c` pool init) is inert without a base |
| H11 | `host/hos_thread.c` `serial_name` (`MainThread`, `Presentation Thread`), the `OptimizeChange` priority, `thread_locations` (`thread.*` named locations) | sead thread names; OoT's background thread lowered; the thread wrapper's affinity | sead names are TotK's too; locations 0: inert | **leave** |
| H12 | `game/README.md`'s list: camera speed (`nn_vi.c`), ocarina (`nn_hid.c`), widescreen sizes (`hos_main.c`) | host-side parts of game settings | camera speed applies at a site (inert); the others are H8, H9 | as above |
| H13 | not OoT, but boot (progress.md, longshot-coverage.md) | | `nn::ro` stubs answer 0 (TotK called `nn::ro::ProtectRelro`; `LoadModule` "succeeds" with nothing loaded), `MountRom(const char*, int, void*, size_t)` and `MountAddOnContent` missing, `oe::SetGraphicsTargetFrameRate`, `oe::GetPreviousProgramIndex`, `account::PopOpenUsers` | **generalize** in the host: `nn::ro` that fails `LoadModule` so the game runs without Zelda Notes |

## 3. Game side (game/): what runs with no site placed

`game_init` (`game/crates/longshot-game/src/lib.rs`), once before the guest's first instruction:

| Step | What | TotK |
|---|---|---|
| `game_core::engine::install`, `install_native_engine` | handlers into site slots | inert: the lifted code calls no slot |
| `game_sites::vslot::install(locations)` | writes a host-call thunk into each vtable slot a `vslot.*` location names | locations empty: nothing written |
| `Loader::scan` | finds and starts the mods | **all 21 native system mods start** (progress.md): `api/src/loader/mod.rs` `native_not_here` holds a mod back only when `placed_in_build(site) == Some(false)`; a build no table names gives `None` |
| `game_language::publish`, `settings_now::open`, `runtime::choose_saves`, `switches::apply` | languages, options file, save profile, ExeFS switches | generic |
| `runtime::arm_title_skip` → `api/src/title_skip.rs` | the title skip | `game_core::title::this_build()` (`layout::title::BUILD`) false: refused |
| `runtime::content_stage`, `publish_layers` (`content::restbl::HostSizes`), `textures::start` | mods' files, RESTBL merge, texture packs | only with mods; the formats (`Pack/Actor/*.pack.zs`, `Mals`, RESTBL) are TotK's too |
| `game_sites::phase::add(Acquire, runtime::frame)` | the mods' runtime each frame | runs every frame |

Gating already in the game side: `game_sites::placed(name)` (false for a build with no table), named locations (0, so
`mem::read` gives `None`), and `host_sys::info::build_id() == layout::*::BUILD` in `anim.rs`, `attach.rs`,
`fixes/ocb_hold.rs`, `pose.rs`, `queries.rs`, `spawn.rs`, `title.rs`. The `fixes/` (heap retry, high fps, box light,
texture compaction, barrier) are all site callbacks.

Absolute OoT addresses in `game/crates/game-core/src/layout/` that are not named locations (reached from site callbacks
or the control bridge only; reads, not writes, outside sites):

| Constant | OoT address | In TotK | Reached from |
|---|---|---|---|
| `video::GRAPHICS_MODULE_CLOCK_READ_RETURN` | `0x8348c770` | main .rodata | the host's `GetSystemTick` (H6) |
| `state_tap::CAMERAS_SLOT`, `debug::CAMERA_HOLDER`, `camera::CAMERA_MGR_HOLDER` | `0x84ca6bc0` | sdk .bss | `state_tap::camera_yaw` (control bridge), `debug::gameplay_view`, `camera::lens::main_camera_view` (lens site) |
| `camera::lens` `EVENT_MGR_HOLDER` (test), `menus::ITEM_DB_SLOT` | `0x84c9e090`, `0x84c9e0d0` | sdk .bss | tests; the Key Items page (site) |
| `title::CAPTIONS_HOLDER`, `BLACKBOARD_HOLDER` | `0x84e98e38`, `0x84ea42a8` | past the image | title skip (build-gated) |
| `travel::LINK_RELEASED` (written) | `0x84994b20` | sdk .rodata | travel site callback |
| vtables (`session::PLAYER_VTABLE`, `menus::*_VTABLE`, `fixes` vtables, `debug::*`, `state_tap::VIEW_VTABLE`) | `0x84b..`–`0x84c..` | sdk | compared, never written |
| LRs (`session::SAVE_QUEUE_CALLER` `0x80bc7764`, `fixes::heap::CPU_SECOND_LR`, `FILL_DEFAULT_PLACE`) | main text | TotK main text | site callbacks |

The native system mods (`game/mods/*`) on TotK:

| Mod | Why it matters | Change |
|---|---|---|
| camera-centering, shadows, sprint-walk, text, voice-language, widescreen | list sites in their manifest; start today (`native_not_here` gives `None`). sprint-walk's `input` runs on every controller read (H8) | **gate**: in `native_not_here`, treat `placed_in_build(s) != Some(true)` as not here (a build no table names holds every mod that lists a site) |
| scene | watches OoT's world-lighting program `1a7482c0ec9991ea` with `gfx.programs`; never drawn in TotK, so after 4 presents `world_drawn()` is `Some(false)`: the output effects' `worldDrawn` is false all the time, and the widescreen menu sides would show | **gate**: do not watch on a non-OoT build (`world_drawn` `None` reads as drawn) |
| hdr | calls `want_scene_rgba16f` (H5) | **gate** that call, or H5 |
| grass | scales constants of 4 OoT program keys | no key matches: **leave** |
| prompts | patches OoT's `Common.bntx` / `.blarc` by their base files | no base: **leave** |
| cheats | the player's cheat file is named by build id (`E0F3CCFAF50065AE.txt` for OoT) | TotK's own file name: **leave** |
| heart-containers, damage, skip-title, area-names, fov, controller-speaker, discord (JS) | use the state, camera and audio-route APIs | locations 0, sites unplaced, OoT archive names never match: inert, **leave** |
| graphics, upscaling-settings, renderer-settings, host-settings, memory-settings, thread-settings, interface, controls, audio, menu, mods-tab, developer, gameplay, fps-counter, crt, colour-vision, mod-inspector | settings and renderer rows | **leave**: the Insert menu needs them |

## 4. Rendering (gpu/)

The renderer names no guest address (searched `gpu/vk`, `gpu/render`). Its OoT knowledge is program keys (hashes of
the shaders), which TotK's shaders never equal, so each special case is inert:

| File, place | OoT key | What it does | TotK |
|---|---|---|---|
| `vk_draw.cpp` `gameplay_network` and the temporal chain (`vk_temporal.cpp`, `vk_dlss.cpp`, `vk_fsr4.cpp`, `vk_xess.cpp`) | `fd029a317a9a4b94`, `9dc98871eb7fc101` | DLSS / FSR / XeSS / DLAA / the Upscaler's Off replace OoT's upscale network dispatch; the jitter comes from the sites `jitter.view*` | never engages: TotK draws with its own upscaling and AA. A TotK upscaler needs TotK's own network or resolve pass found, and its jitter (sites) |
| `vk_shader.cpp` `kDekuWebVertexCode` | `b449bcdb69b36a8a` | NVIDIA inlining for the Deku Tree web | inert |
| `vk_draw.cpp` pipeline build | `5fa56485a6b07619` | AMD optimizer off for a cloth pipeline | inert |
| `vk_draw.cpp` the default skip list | `53509044401d78d2` | skips a BC4 noise-volume pass without views | inert |
| `vk_draw.cpp` the Quadro pass split | `dc5db6b9f2ab0da3` | ends the pass before the Deku Tree BC4 draw | inert |
| `vk_draw.cpp` `exposure_note` | `73320e720a317817` | an exposure log | inert |
| `vk_shader.cpp` noperspective outputs written times w (OoT's Royal Family Tomb water on AMD) | none: every program | a generic rewrite | applies to TotK: **leave**, watch for interpolation bugs |
| `host/shadow_slot.h`, `host/scene_format.h` | none | H4, H5 | **gate** |
| `longshot_shaders.bin`, the shipped pipeline lists | | B16, B17 | **generalize**, **gate** |

## 5. The changes, smallest first, in the order they bite

1. Builder: B16 (census skips `.Nin_NX_NVN.`) before any shader preparation; B14, B15, B17 skipped for a non-OoT
   build (`checks::OOT_BUILD`), so the finish is quiet. B10: `site_table::load` returns `None` when no core row names
   the build.
2. Host: `hos_game_is_oot()` (and `hos_game_is_totk()`) in `host/hos_main.c` beside `hos_game_is_mkw`; behind it H4
   (shadow bucket step 0 otherwise), H5 (`made_desc` `on`). H13 (`nn::ro`, `MountRom`, `MountAddOnContent`) is the
   real boot work and not an OoT assumption.
3. Game side: `native_not_here` holds every mod with a site when the build is in no table (section 3); `game_clock_read_lr`
   0, the scene mod's watch and the hdr mod's `want_scene_rgba16f` off, and `game_wide_picture` 0, each on a
   non-OoT build (`host_sys::info::build_id()`), or on the placement of the site they serve. With these the game side
   is inert on TotK apart from the settings and the Insert menu.
