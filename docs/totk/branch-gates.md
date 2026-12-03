# Branch fix/gates: Longshot's Ocarina of Time assumptions gated off for TotK

What this branch changed, how it was checked, what the runs showed and what is left. It follows
[notes-oot-assumptions.md](notes-oot-assumptions.md) (the row numbers B10, H4 ... are that page's). The merge agent
folds the findings into [progress.md](progress.md).

## The changes

| Row | Where | Now |
|---|---|---|
| B10 | `game/crates/site-table/src/tables.rs` `load` | `None` as soon as the core has sites and none names the build: a build no core row names is not searched by signature, so OoT's short signatures can never place a hook in TotK's code. A mod's site with no entry for a build the core names is still found by its signature. |
| mods | `game/crates/api/src/loader/mod.rs` `native_not_here` | In a build the tables do not name, a native system mod is held when its manifest lists a site or its own `sites.toml` defines one (camera-centering, text and voice-language own an engine site their manifests do not list). The reason: "not available for your game version: its hook sites are written for another game build, and this build places none". In a build the tables name, the manifest's list decides as before. |
| H4 | `host/nvn_native.c` `shadow_slot_layout` | The shadow bucket's Auto is 384 in OoT (`hos_game_is_oot()`), 0 elsewhere; the `shadow_bucket` setting still sets a step. |
| H5 | `host/nvn_native.c` `made_desc`; `game/crates/game-core/src/render.rs` `want_scene_rgba16f` | `HOS_SCENE_RGBA16F` defaults to on in OoT alone (`=1` turns it on elsewhere). The hdr mod's wish for an RGBA16F scene reaches the host only where `render.sceneFormat` is placed, so `hos_scene_rgba16f` (which the renderer also reads, `MkwVkHost.scene_rgba16f`) stays 0 in TotK. |
| H6 | `game/crates/game-core/src/video.rs` `clock_read_lr`, `longshot-game/src/input.rs` `game_clock_read_lr` | OoT's clock-read return address (`0x8348c770`, TotK main's .rodata) only in OoT's build (`layout::video::BUILD`); 0 elsewhere, so no `GetSystemTick` caller matches. |
| H9 | `game/crates/longshot-game/src/sysmods.rs` `game_wide_picture` | 0 (the game's own 16:9 picture, shown whole) where `wide.outSize` is not placed; it logs `boot: widescreen: this game build places no widescreen site ...` on a screen that is not 16:9. |
| scene | `game/mods/scene/src/lib.rs` | Watches OoT's world-lighting program `1a7482c0ec9991ea` only in OoT's build (`watches_in`); elsewhere it logs "the world is not watched" and `world_drawn()` stays `None` (drawn). |
| LensEyePass | `gpu/vk/vk_shader.cpp` `translate`, `lens_eye_game` | Runs in OoT, or when the build is not known (a preparation without the game module, as before); never in TotK. The renderer learns the build from the new `MkwVkHost.game_build` (API version 89, `host/rx_backend.c` `host_game_build`). |
| B14, B15, B17 | `builder/crates/build-driver/src/build.rs` `make_assets`, `oot_assets` | The texts, button prompts, shipped pipeline lists and the seed pipeline list are made only for OoT's build; for another the finish logs one line and takes their earlier outputs out of the finish's folder. The TotK finish has no warning now (before: "Not made: the other controllers' button prompts" at every build). |
| B16 | `builder/crates/build-assets/src/census.rs` `archives` | No file named `.Nin_NX_NVN.` is read (recipe `census 2`). |

## Checks

- `cargo test --release` of `sites`, `site-table`, `build-assets`, `build-driver`, `api`, `game-core`, `longshot-game`,
  `sysmod-scene`, `sysmod-hdr`, `sysmod-widescreen`: every unit and integration test passes, the new ones included
  (`a_build_no_core_site_names_is_not_searched_by_signature`, the loader's three held/not held cases,
  `the_clock_read_is_looked_for_in_its_own_build_alone`, `a_build_with_no_widescreen_sites_keeps_its_own_picture`,
  `the_world_program_is_watched_in_its_own_build_alone`, the hdr mod's TotK case,
  `the_switch_1_s_archives_are_not_read`, `another_game_s_build_makes_none_of_ocarina_of_time_s_texts`). The tests
  that ran OoT's paths set OoT's build id and pass unchanged. Two failures are older than this branch: `sites`'
  `repository.rs` `every_site_has_one_owner_and_the_sites_are_the_ones_before_the_split` (`event.skip` is in
  `game/sites/sites.toml` but not in `tests/site_owners.txt`), and the `api` doctest step, which fails with no
  doctest output on this PC (as `cfg`'s does, progress.md).
- Python: `tests/test_scene_format_rgba16f.py`, `test_shadow_slot.py`, `test_lens_eye_pass.py`,
  `test_program_hooks.py`, `test_widescreen_shapes.py`, `test_hos_ab_table.py` pass (with `tools/llvm-mingw/bin` first
  on PATH; several other tests of the tree want `gcc`/`g++` and do not run here).

## The runs (2026-12-03, RX 9070 XT, 3840x2160 screen)

- **Build with shader preparation** (`work\build-prep.log`, fresh work folder, shared object store): 2 min 25 s. The
  finish: `the shader list: 23941 programs from 27984 stages` (main's: 23,943 from 27,986), `the texts reworded for a
  PC, the button prompts and the shipped pipeline lists are Ocarina of Time's: not made for this game`, no warning
  but the preparation's own. The preparation: `prepared 23941 shader programs (43441 new, 707 failed, 1570 compute
  pipelines ...) in 48.7 s`.
- **Run `gates-new`** (no save, 120 s): 6,600 presents at 60 fps, no fatal; "Tears of the Kingdom" at 600, the
  opening cutscene (Zelda under the castle) at 2,400, the first gameplay (Link on the stairs, Move / Controls / Camera)
  at 6,300. Held: shadows, sprint-walk, widescreen (camera-centering and voice-language were added to the rule after
  this run). `system/scene: scene: the world is not watched: no world program is known for this game build`.
- **Run `gates-title`** (`profile-m1`, the opening's save, 90 s, the final code): 5,160 presents at 60 fps, no fatal;
  the title (Continue, New Game, Options, amiibo, ZELDA NOTES Setting) at 1,500. The log's `[warn] mods: system/<id>:
  not loaded: not available for your game version: its hook sites are written for another game build, and this build
  places none` for camera-centering, shadows, sprint-walk, voice-language and widescreen; the other 29 system mods
  start.
- **Run `gates-wide`** (`HOS_ASPECT=2.3704`, a 21:9 screen asked, 40 s): `boot: widescreen: this game build places no
  widescreen site (wide.outSize): its own 16:9 picture on the 2.3704 screen, whole`; the window stays 1280x720 and
  the output 16:9 (before, the host took a 21:9 picture and the present stretched TotK's 16:9 to it); 2,280 presents
  at 60 fps.

## The 707 failed programs are TotK's own NVN 2 stages, not Switch 1 ones

The census never took a stage from the Switch 1 archives: of the 1,608 `.Nin_NX_NVN.` files its reader found nothing
but two programs whose one stage has a control section and no code (the two the list lost). Dropping them did not
change the preparation's 707 failures. Each failing stage was traced to its archive
(a census of each archive on its own, the stages keyed as the renderer keys them, `code_key`: FNV-1a of the control
section then the code): all 275 failing stages the preparation names are in `.Nin_Ounce_NVN2.` archives:
`Shader/material.Product.140.product` (74), `cave_quadmesh` (21), `tree` (11), `cave` (10), `cave_variations` (3)
bfsha, and many `Effect/*.esetb.byml` (wooden boxes, rafts, wagons: `static`, `Kibako*`, `AsbObj_*`, `DgnObj_*`).
They are stages Eden's Ampere-to-Maxwell lowering (`LowerToMaxwell`) does not take:

| Stage | What `vk: NVN2 program ... does not lower` says | Stages |
|---|---|---|
| vertex | unsupported native opcode, native op `0x310` | 183 |
| fragment | native uniform vote mode, op `0x886` | 34 |
| vertex | unsupported native opcode, op `0x21a` | 21 |
| vertex | native constant LEA carry mode, op `0xa11` | 21 |
| fragment | native program has no unconditional EXIT | 14 |
| fragment | unsupported native opcode, op `0x310` | 2 |

This is renderer work (the lowering in `gpu/vk/eden/shader_recompiler/frontend/ampere/`), not the census. None of them
was drawn in the runs (the frame lines count `programs (0 failed)` up to the opening's gameplay); the material, cave and
tree shader variations and the effects above may come later.

## Side effects seen

- The build with preparation copied the program cache into the builder's shader store under the real
  `%LOCALAPPDATA%\Longshot\shaders` (`spirv.pack.programs-fbec5445a3fc26ae`, 101 MB, and `spirv.zidx`), beside the
  shared object store; no user folder or save was touched (runs used `work\profile-*` and `work\user`).

## Left

- The 707 programs above: the lowering's missing ops (`0x310`, `0x886` vote, `0x21a`, `0xa11` LEA with a constant carry)
  and the fragment stages without an unconditional EXIT.
- `system/text` is a script mod (`runtime = "js"`) that owns `text.letterStep`: `native_not_here` does not see it, it
  starts in TotK and its hook requests are refused by the hooks service. Holding script system mods by their own sites
  would go in `api::loader::system` the same way.
- The hdr mod's PsychoV35 curve hook searches every program for its fit's constants: no gate (no match expected).
- `build-driver/src/shaders.rs` (the early preparation) still places the seed pipeline list when the tools have one;
  this checkout has none (`longshot_pipelines_seed.bin` is a release file).
- `sites`' `site_owners.txt` lacks `event.skip` (an older failure of `repository.rs`).
