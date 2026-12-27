# fix/ls-fixes: Longshot's fixes of `34e2fa549..150ebe84b` (2026-12-27)

All 138 commits of that range were gone through, and those that could matter were checked against this fork's code. The game was
not started and no whole game was built on this branch. Longshot is GPL-3.0-or-later, as this repository.

## Taken

| Longshot | What a player gets | Here | This branch's commit |
|---|---|---|---|
| `163d50a93` | A compute dispatch recorded while render enable is off runs, as on the console: the switch holds back draws and clears only. The log counts them | `gpu/vk/vk_replay.cpp`; `RX_VK_DISPATCH_RENDER_OFF=0` as before | `475aab1` |
| `ad8d45f9e` | The log holds none of the game's memory after a crash: players attach it to public issues | `host/mkw_glue.c`; `HOS_CRASH_MEMORY=1` writes it as before | `a92a5c2` |
| `4eb125595` | Arc A-series: no lost GPU from the loop that adds floats, with driver 101.9175 or newer | `gpu/vk/device_policy.h` | `ed0f983` |
| `3944f9d4a`, in part | Q goes all the way round the menu's tabs, from the power button too, as E does | `game/crates/ui` | `0639b0e` |
| `8054ed7e3`, `824ffd6e5`, in part | A mod's page left open in the Mods tab takes no input from another tab; the wheel over it scrolls the menu | `game/crates/ui` | `ae6e7b8` |
| `a3b5eafcc` | A mod switched off stops its cheats, at once and at the next start | `game/crates/api`, `game/mods/cheats` | `cbe5c04` |
| `a0c8dcc3e` | A GameCube controller SDL reads itself keeps its A, B, X and Y; its prompts are the Switch's | `build-core/src/pads.rs`, `host/pad_sdl.c`, `host/prompts_face.c` | `381de71` |
| `7cbb0d4bc`, in part | A dump folder moved away after its build no longer asks for a rebuild at each start (not a .nup: its files are read in place) | `build-driver/src/play.rs` | `d542f91` |
| `ba2e3306a` | Unpacked tools damaged on the PC are named when a compile fails, and unpacked again by the next build | `build-driver` | `8d76498` |
| `7632cff31`, its crash crate alone | Save diagnostics' ZIP opens in every unzipper (each record was two bytes too long); reports say what failed, the exit code and the log's memory lines | `builder/crates/crash` | `d32d3e6` |
| `a233ea402` | Linux: a launcher's first frame waits until the window is shown (Wayland ended the connection) | `host/posix/display_sdl.c` | `f6a1efd` |
| `c90a5677c` | Linux: a memory pool of several dma-bufs is bound on the queue family that can (RADV before Mesa 25.1) | `gpu/vk/dma_buf_queue.h`, `vk_main.cpp`, `vk_memory.cpp` | `551cf61` |
| `aa1e3c0e8` | Linux: the check for the renderer's missing symbols reads the file, not `nm`'s words (openSUSE: 345 false ones, no build) | `build-compile/src/link.rs` | `a33dbc2` |
| `659d978cb` | A test alone: two writes in one tick | `build-driver/src/folder.rs` | `acd3e9f` |

Left out of those in part:
- `3944f9d4a`: the queue of tabs asked for and not shown yet. It belongs to a wheel queue this menu lacks.
- `8054ed7e3`: the focus that waits for a page to come back, built on the page turns this menu lacks.
- `7cbb0d4bc`: what concerns a note and two commands this builder does not have.
- `7632cff31`: the rest, about 3,000 lines in 90 files (the GPU's work trail, fault places, the load watch, the audio levels).
  Longshot has an unexplained stop of the picture on one of its three Steam Deck starts. Worth its own branch.
- Taken besides: how far a view scrolls is looked up in its own root (`scroll_extent`), not by a number another mod can have.

New switches: `HOS_CRASH_MEMORY` (off), `RX_VK_DISPATCH_RENDER_OFF` (on).

## Already here

| Longshot | Here |
|---|---|
| `8072e496e` clearing an event loses no signal | `event_clear` in `host/nn_os_sync.c` is that store already |
| `d12d0c849` `nvnCommandBufferReportValue` | done another way: `host/nvn_native.c`, `gpu/vk/vk_replay.cpp` ([branch-world.md](branch-world.md)) |

## Left out: would fit, with the reason

| Longshot | Why |
|---|---|
| `b187d4e0c`, `8550e29ec` (the lifter) | Both build on `d4e63b2e8` (before this range, not here), and `8550e29ec` repairs a crash that one brought. All three concern a code mod that jumps into the middle of a function; Longshot says its game alone has no such jump. No such mod is known for this game. To take them: `d4e63b2e8` and `b187d4e0c` apply as they are, `8550e29ec` has 5 conflicts; then a whole rebuild and a run |
| `630f0e96e` `nvnSyncWait` says FAILED for a sync never fenced | The game waits at 5 places, each with no time limit, and drops the answer |
| `7c3663633` a view with a border scrolls to its end | 16 conflicts in the menu's core. Of the built-in pages only the Mod inspector's details have such a border (2 px): they stop 4 px short |
| `e0c580fe6` Page Up and Page Down | 19 conflicts in the menu's core, which is much older here |
| `f8394ad3e`, `4ce12f7cf` | Repairs of page turns and of lists read in parts, which this menu does not have |
| `f66f8bc46` a mod waiting for a permission is held whole | 1,500 lines over the loader, many conflicts. A branch of its own if wanted |
| `7c39efd72` `mod allow --yes` grants only what is named | For a launcher that calls it; this fork has none |
| `496bca74d` the start waits up to 1.5 s for a controller | Its change is half in Ocarina of Time's action ring. **The wait is here too** (`first_pad` in `host/prompts.c`, once, with prompts on Auto and no controller): a small gain for keyboard players, not measured |
| `502731d7d` RenHDrum 0.8.1 | Here is 0.7.1; 0.8.0 halves the DualSense speaker's scale and `host/pad_speaker.c` must follow. Needs the controller |
| `31c83a227` a stored Rust library is of its key's sources | For several checkouts that share one store, found by reading; 10 conflicts |
| `f609359be` a checkout that cannot hold its shaders | A clearer message for builds from source, 540 lines |
| `b6075a754` warn of the shader rebuild on Variable Rate Shading | The row is not here (the speed branch's, if it brings it) |
| `f6d2705b4` bounds on a mod's content files | 1,160 lines, 22 conflicts; for damaged or hostile mod files |
| `0bbae6347`, `30f0395f0`, `36a0e2409`, `3e5449a84`, `f6818e4dd` | The mod tool for mod authors: `mod run`, `add --plan`, `mod check` |
| `0c82509ef` | Longshot's issue forms and a title's "Game: " |
| `98cafcf83`, `9a8eeda4b` | Developer tools: `re.py`'s index, a warning of low disk space in the job queue |
| `78fcf0d59` emoji in mods' texts | A feature, with a font of its own |

## Not for TotK

- **The picture's shape.** `d76840338` (ultrawide): it sizes Ocarina of Time's frame sites. Here `host/totk_display.c` puts the
  widened picture into the game's canvas itself. `cd9e74638` and `7f4e99c7c` (below 16:9): Ocarina of Time's menus and their
  mouse; here `host/totk_layout.c`, and `host/totk_menu.c`, which goes through each screen's own draw transform.
  `2855e904a`: its lists scrolled under a moving mouse; its code is not used here.
- **Prompts:** `20e43792f`, `45ac152bf`, `eb00c5d66`, `f7555f5fc`, `c3bbb8382`, `5d3148915`: its hints, action prompt and song
  sheets. Here `host/prompts_totk.c`.
- **Its own fixes, cheats, progress and settings:** `551bf9882`, `453aa7c55`, `703cd0598`, `b73d70727`, `d76f13c07`, `875957678`,
  `730be8b71`, `55d444dc7`, `18b1ca35d`, `1fe7341a4`, `711b79979`, `8570da63b`, `6bd72cc0f`, `200174c7c`.
- **Content and the mod API for its actors, maps and talks:** `153d77e5e`, `50bec0048`, `5c553b34b`, `30d179cd4`, `cbfc608d6`,
  `49f1d8664`, `b29de386e`, `85be39d9d`, `fd190b7e0`, `822b1a211`, `e45abcc94`, `76edeeab3`, `478938b8e`, `953322abb`, `a965a2971`,
  `b862f65d7`, `79fa2aea0`, `5b0958bd0`, `8af565947`, `55d6ecfa1`, `4062f988a`, `e17eb7de1`, `150ebe84b`.
- **Headsets:** `9f0b8cdef`, `aa53bfcee`, `491ad1a0b`, `4b3c8670c`.
- **Website, documents and CI:** `d9cfd2a79`, `79fb28a81`, `e6364073e`, `211d26005`, `28b6c65ed`, `eb6e84fb8`, `2acfb1d7f`, `706d953ab`,
  `2273f124d`, `87729e121`, `65346d4fc`.
- **Tests of what is not here, or of its own test frame:** `342321de1`, `a64b58cc1`, `b90807ede`, `b9a0c5e4f`, `dc2702bbf`,
  `c600fe0ec`, `446235719`, `2a70366e2`, `580e05e30`, `f91fb2c63`, `1f8a333a0`, `eaaeea666`, `26870b16c`, `10ee70d57`, `47385682f`,
  `eab2a027d`.
- **A change of names alone:** `e1df9b660` (frame generation's makers).

## On other branches

Stalls: `98f6c3fdf`, `36be0a4ca`, `3bf77c86d`, `9477b8340`, `5c4a74c53`. The helper thread: `d44ed8e69`. FSR 3, Variable Rate
Shading and the game's upscaler: `1402f5ef8`, `38da98b15`, `dbab5fa6a`, `667d917ce`, `54b289102`, `d4d698d78`, `b14892ed8`,
`7f5cd0fb4`. Upscalers' inputs: `256cc14c4`, `3aa5374c0`, `320a5fa25`, `a49332bb0`.

## Checked, without the game

Seen to fail with the fix taken out: the tests of the dispatches, the crash log, the mod's page and the wheel, the cheats,
the moved dump, the damaged tools, the ZIP, the first frame and the dma-bufs. Not tried that way: Arc's drivers, Q's way
round, the GameCube controller, the crash report's new lines.

| What | Test | Result |
|---|---|---|
| Dispatches with render enable off | `tests/test_dispatch_render_off.py` | passes |
| The crash log | `tests/test_crash_lines.py`, `test_crash_record.py` | pass |
| Arc's float add | `tests/test_device_policy.py`; `test_native_float_atomic_add.py` | the first passes; the runner skips the second here (no `spirv-val`), its table of drivers alone passes |
| The menu | `cargo test -p game-ui`: 249 | pass |
| The menu's script | `cargo test -p modtool the_menu_passes_its_tests` | passes (394 s, with other builds running) |
| Cheats | `cargo test -p sysmod-cheats`: 54; `-p api --lib cheats`: 2 | pass |
| The GameCube controller | `cargo test -p build-core pads`: 20; `tests/test_prompt_auto_face.py` | pass |
| The builder | `cargo test -p build-driver`: `play::` 26, `sources::` 30, `folder::` 24, `--test driver` 15 | pass |
| Crash reports | `cargo test -p crash`: 43 | pass |
| Linux's first frame, dma-bufs | `tests/test_first_frame_reveal.py`, `test_import_sparse_queue.py`, `test_import_buffer_binding.py` | pass, on Windows with stand-ins |
| The missing symbols | `cargo test -p build-compile` | passes, but the test of this change runs on Linux only: **not run** |

`host/mkw_glue.c`, `pad_sdl.c`, `prompts_face.c`, `gpu/vk/vk_main.cpp`, `vk_memory.cpp` and `vk_replay.cpp` compile with the build's own
flags, no warning (syntax only). `cargo check --workspace --all-targets` passes. `test_pads_after_menu`, `test_sdl_pad_diagnostics` and `test_steam_pads` were skipped: no
`gcc` here.

## Not checked

- Anything in the game. How often TotK dispatches with render enable off, if ever, is not known: the log line says.
- Everything for Linux on Linux; an Arc card; a GameCube controller.

## What to look for in a run

- The log's `vk: N compute dispatches recorded with render enable off in 120 presents`. If it is there, compare the picture and the GPU
  time with `RX_VK_DISPATCH_RENDER_OFF=0`: those dispatches did nothing before. If it never comes, nothing changed.
- The Insert menu: Q from the power button goes to the last tab; with a mod's page open in the Mods tab the wheel over it scrolls,
  and after a change of tab nothing of that page can be pressed.
- A mod with a `cheats` folder: switched off in the Mods tab its cheats stop at once; on again they go on.
- With `HOS_CRASH_TEST=5`: no `CRASH: [` row in the log, and the ZIP of Save diagnostics opens.
