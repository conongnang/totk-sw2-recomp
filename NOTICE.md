# Notices

TotK NS2E is free software under the [GNU General Public License, version 3 or later](LICENSE) (GPL-3.0-or-later). It
combines code under several licences; every part keeps its own notice, and the GPL covers the whole.

    TotK NS2E:    Copyright (C) 2026 the TotK NS2E contributors
    Longshot:     Copyright (C) 2026 the Longshot contributors
    Hookshot:     Copyright (C) 2026 NotRexed and the Hookshot contributors
    TotK Recomp:  Copyright (c) 2026 Valiantsin Dzerakh (MIT, LICENSE-MIT)

## Where the code comes from

| Origin | Licence | What | Notice |
|---|---|---|---|
| [Longshot](https://git.magicbean.dev/MagicBeanDev/Longshot) at `b4d56f52644993466a894bd75e60d69ed0f0bf73` (a continuation of Hookshot; its lineage is mkw-recomp and TOTKPort's a64-kit) | GPL-3.0-or-later | Everything this repository does not list otherwise: the builder (`builder/`), the host (`host/`), the renderer (`gpu/`), the game side (`game/`), the scripts and the docs under `docs/dev`, `docs/modding` | [LICENSE](LICENSE); Longshot's README in [docs/upstream/longshot-README.md](docs/upstream/longshot-README.md); [host/NOTICE.TOTKPort.md](host/NOTICE.TOTKPort.md) |
| Third-party code Longshot carries (Eden and suyu's shader recompiler, Sirit, the Vulkan Memory Allocator, SDL, Opus, stb_truetype, zstd, shaderc with glslang and SPIRV-Tools, fonts, Kenney's input prompts and others) | each its own (GPL-compatible) | `third_party/`, `gpu/vk/eden`, `gpu/vk/sirit`, `gpu/vk/texdecode` and the folders the provenance files name | `host/PROVENANCE.md`, `gpu/PROVENANCE.md`, `gpu/vk/texdecode/PROVENANCE.md`, `third_party/*/PROVENANCE.md` and the licence texts beside each part |
| [TotK Recomp](https://github.com/valentderah/totk-pc-recomp), the Switch 1 port of the same game | MIT | Findings about the game, and the files listed below | [LICENSE-MIT](LICENSE-MIT); each file keeps its copyright line |
| This project | GPL-3.0-or-later | The TotK port: `docs/totk/`, `docs/user/`, `host/totk_*.c`, the TotK changes throughout the tree (the git history says which), the logo (`assets/longshot*.png`, `assets/longshot*.ico`: the teal "S2") | [LICENSE](LICENSE) |

Files ported from or written after TotK Recomp (github.com/valentderah/totk-pc-recomp; MIT, Copyright (c) 2026
Valiantsin Dzerakh), with what they come from. Where TotK Recomp's file was itself adapted from MacNativeGames (MIT,
Copyright (c) 2026 MacNativeGames contributors) or Ryujinx (MIT), the file here says so too. `host/PROVENANCE.md` has
the details and what changed.

| File here | From TotK Recomp | How |
|---|---|---|
| `docs/totk/findings.md` | `docs/switch2-edition.md` | findings carried over |
| `game/crates/cheat-code/src/convert.rs`, `builder/crates/lift/src/whole/cheats.rs` | `tools/cheats.py` | the idea of cheats compiled in beside the game's code and which cheat shapes are taken, written anew; the copyright line in `cheat-code/src/lib.rs` |
| `host/audio_effects.c`, `host/audio_effects.h` | `runtime/audio_effects.c`, the limiter, biquad and buffer mixer of `runtime/audio_mixer.c` | ported; the MIT text in `audio_effects.c` |
| `host/totk_frame.c` | `runtime/frame_rate.c`, patch sets `realtime` and `bounce` | its method, written anew |
| `host/playtime.c`, `host/playtime.h` | `runtime/playtime.c` | after it; the MIT text in `playtime.c` |
| `host/swkbd_answer.h` | `runtime/swkbd.c` | ported; the MIT text in the header |
| `host/swkbd_window.c`, `host/swkbd_field.h` | `runtime/swkbd_win.c`, `runtime/swkbd_sdl.c` | after them, written anew; the copyright line in `swkbd_window.c` |
| `host/totk_camera.c` | `runtime/mouse_direct.c`, patch set `mouse_direct`; `runtime/freecam.c`, patch set `freecam` | adapted; the copyright line in its header |
| `host/totk_menu.c` | `runtime/menu_cursor.c`, the wheel and clicks of `runtime/input.c` (`dec303ba`), the former itself from [Weeping of the Empire](https://github.com/daniel-madrid-07/weeping-of-the-empire) `engine/runtime/totk_menu_cursor.cpp` (`df0586cd`; MIT, Copyright (c) 2026 daniel-madrid-07) | adapted; both copyright lines and the MIT text in its header |
| `host/totk_triggers.c` | `runtime/totk_trigger.c` and `input_player_verbs` of `runtime/input.c`, which are not in TotK Recomp itself but in [RenHDrum](https://github.com/trzz1214/RenHDrum)'s patch for it (`integrations/recomp-c/reference/totk-reference.patch`, `v0.7.1`, MIT as TotK Recomp) | the verbs' meanings and the read; written anew; the copyright line in its header |
| `host/totk_display.c` | `runtime/resolution.c`, patch sets `output`, `scene`, `aspect`, `fov`, `mapview` | its method, written anew |
| `host/totk_layout.c` | `tools/ultrawide_layout.py` | a C port |
| `host/totk_dynres.c` | `runtime/resolution.c` `res_dynres_live`, patch set `fixres` | its method, written anew; the copyright line in its header |
| `host/totk_heap.c` | `runtime/resolution.c` (`res_heap_extra_kib`, `res_heapdef_build`, its BYML reader) | the reader copied, the growth after it; the copyright line in its header |
| `host/totk_frame.c` (`hos_site_totk_audio_drain`) | patch set `audiodrain` (`recomp/patches-v143.txt`) | the Switch 1 finding, found again in the Switch 2 build |
| `host/totk_frame.c` (`hos_site_totk_shutter`) | patch set `shutter` (`recomp/patches-v143.txt`, its fit 1 + 0.065 (1 - r)^2) | the Switch 1 finding and fit, the site found again in the Switch 2 build and scaled from its 60 fps tuning |
| `host/totk_frame.c` (`hos_site_totk_spur_chime`) | patch set `spurchime` (`recomp/patches-v143.txt`, 5c93f14, 0e74e83) | the Switch 1 finding and its rule, the site found again in the Switch 2 build; the copyright line in its comment |
| `host/nn_vi.c` (`refresh_locked_period`) | `runtime/frame_rate.c` (42adf57, dbab5db; the 1 % for any cap there after [SavageWindRecomp](https://github.com/Revivedx/SavageWindRecomp) 2c5b7c1, MIT, Copyright (c) 2026 Revivedx and the Savage Wind Recomp contributors, Copyright (c) 2026 Peiikai) | the rule ported; the copyright lines in its comment |
| `host/key_taps.h` | `runtime/input_sdl.c`, `runtime/input.c` (ea8dfad0, 11b87d04) | the fault and the idea, written anew for Windows' key state; the copyright line in its header |
| `gpu/vk/end_discards.h` | `runtime/vk_pipeline.c` `spirv_demote` (c8b88f7) | its rule (a discard is demoted only where something that needs its neighbours follows), written anew over the control flow; the copyright line in the header |
| `gpu/vk/null_attach.h`, `gpu/vk/vk_draw.cpp` (`null_view`) | `runtime/vk_exec.c` (`null_attach_view`), `runtime/vk_caps.c` (f278e91a, b5b9cc2b, ac694d74) | the finding about AMD's compiler and the method, written anew for this renderer; the copyright line in the header |
| `gpu/vk/self_read.h` (`depth_first`), `gpu/vk/vk_draw.cpp` (`draw_depth_first`, `depth_first_state`) | `runtime/vk_exec_draw.c` `depth_first`, `runtime/vk_pipeline.c` `vk_pipeline_depth_first` (07058f9e, by La2o) | the finding and the method (such a draw recorded twice, its depth first), written anew over this renderer's dynamic states; the copyright line in the header |
| `gpu/vk/self_read.h` (`drops_draws`) | `runtime/vk_caps.c` `anv_preempt_bug` (baf831da) | the drivers it names; the copyright line in the header |
| `gpu/vk/fsr4_memory.h` | `runtime/vk_ffx.c` (06f29fe7), itself from [SavageWindRecomp](https://github.com/Revivedx/SavageWindRecomp) `cbe2bbac` (MIT, Copyright (c) 2026 Revivedx and the Savage Wind Recomp contributors, Copyright (c) 2026 Peiikai) | the method, written for this renderer; the copyright lines in the header |
| `gpu/vk/vk_recorder.h` (`store_fence`, `publish_run`, the fence in `post_part`) | `runtime/vk_rec.c` `publish_tail`, `rec_submit` (d276e191) | the finding and its fix, written for this recorder; the copyright line in `store_fence`'s comment |
| `gpu/vk/no_stutter.h` (`one_shot`, `icon_parts`), `gpu/vk/vk_draw.cpp` (`targets_one_shot`, `targets_note_icon`), the replayed capture in `tests/test_no_stutter.py` | `runtime/vk_exec.c`, `tests/icon_capture_check.py` (6d70bcc, 5634209c) | the rule ported; the copyright line in its comment |
| `host/totk_quality.c`, `host/totk_quality.h` | `runtime/resolution.c` (`shadow_init`, `res_shadow_range`, `res_grass_range`, `shadow_kib`, `res_grass_heap_extra_kib`; the grass's own reach: 3a44f29b, 254c87a7, 131d914b), patch sets `shadow`, `cascade`, `grass`, `lightning`, `steady` (`recomp/patches-v143.txt`) | the Switch 1 findings found again in the Switch 2 build, the method written anew; the copyright line in its header |
| `host/totk_distance.c`, `host/totk_distance.h` | `runtime/draw_distance.c` (00f2d1d4) | the method, the kinds of actor (there after TromptZ's TotK Draw Distance Patcher) and the limits, the table's reader after it; the copyright line in its header |
| `gpu/vk/upscaler_exposure.h` | `runtime/vk_dlaa.c` `dlss_fixed_exposure` (efb8962, fd08b5c) | the setting's idea and its measurement, written anew for DLSS, FSR 4 and XeSS; the copyright line in its header |
| `gpu/vk/totk_motion_spirv.h`, `gpu/vk/totk_motion.h`, `gpu/vk/vk_totk_motion.cpp`, `gpu/vk/shaders/totk_motion.frag` | `runtime/vk_exec_draw.c` (`vk_mvobj_*`, `mo_similar`, the bank list; b20e0fa3's surface check) | the method (the solid draws made again with a vertex shader that computes the position twice), written anew over SPIR-V; `mo_similar`'s rule ported; the copyright lines in the files |
| `game/mods/hdr/src/renodx_totk.rs`, `game/mods/hdr/src/renodx_totk_reference.rs` | `runtime/shaders/hdr_tonemap.frag`, itself from [RenoDX](https://github.com/clshortfuse/renodx) `43c067b7` `src/games/totk` (MIT, Copyright (c) 2025 Carlos Lopez Jr.; the mod by souperman9, its tone map by Musa) | RenoDX's tone map for this game, from RenoDX's own sources with TotK Recomp's port as the guide; RenoDX's notice in `game/mods/hdr/LICENSE-renodx.md` |
| `host/totk_guards.c` | `runtime/ov_ability.c`, patch sets `optref`, `ability`, `report` and `destruct` (958defb9) (`recomp/patches-v143.txt`; `report` after Weeping of the Empire, MIT) | the Switch 1 findings found again in the Switch 2 build, the checks written anew; the copyright line in its header |
| `builder/crates/build-assets/src/prompts/totk.rs` (which images, letters and panes show a button; the diamond of a pad with A at the bottom), `host/prompts_totk.c` (the size table raised by what a font archive grows) | `tools/make_romfs_patches.py`, `tools/button_icons.py` (the latter adapted from MacNativeGames, MIT) | written anew in Rust and C; the copyright lines in `totk.rs` |
| `host/totk_prompts_live.c` | the live button prompts of 12eac022 (there after pull requests of IamSwan and dx09271, and Weeping of the Empire, MIT) | the method (the font's codes, the glyph cache's reset, the panes moved), found again in the Switch 2 build and written anew; the copyright line in its header |
| `host/save_backup.h` | `runtime/fs_host.c` `rotate_backup`, `backup_name`, `backup_cmp`, `backup_names` (c5b16d34, e95813af, f0de1586) | the backups' names, order and rotation after it, the copying written anew; the copyright line in its header |
| `host/nn_fs.c` (`save_work_beside`, `save_work_leftovers`) | `runtime/fs_host.c` `work_clear` (8adbbbfe), itself from [mkw-recomp](https://github.com/adriadam10/mkw-recomp) `runtime/sdk/fs/fs_host.c` (`a6859ab3`; MIT, Copyright (c) 2026 Adrià) | the rule (a work copy that cannot go is left, the run's own made beside it), written anew for this save |
| `gpu/vk/frame_cpus.h`, `host/hos_thread.c` (`game_cpus`), the recorder's start hook in `gpu/vk/vk_replay.cpp` | `runtime/platform/win32.c` `plat_perf_core_setup`, `runtime/perf.c` `perf_core_thread` (3a26046c) | the rule (which threads, from how many P-cores), written anew over affinity masks; the copyright line in the header |
| `host/restbl.c`, `host/restbl.h` | `runtime/restbl.c` | after it; the notice in `restbl.h` |
| `game/mods/cheats/src/lib.rs` | `runtime/cheats.c` | the VM, the opcodes' lengths and the file's parse |
| `game/crates/content/src/restbl.rs` | `runtime/restbl.c` (`type_factor`, `restbl_pack_raise`) | the size table's estimates |
| `gpu/vk/vram_headroom.h`, `gpu/vk/vk_vma.cpp` (the memory headroom) | `runtime/vk_headroom.c` (commit d1149e5) | its method, written anew for Longshot's pools; the copyright line in the header |
| `host/hos_zstd.c` (TotK's whole-buffer decode: the callers left to the game's decoder, `HOS_ZSTD_CHECK`) | `runtime/ov_zstd.c`, patch set `zstd` (`recomp/patches-v143.txt`) | the Switch 1 findings found again in the Switch 2 build, written anew |
| `builder/crates/game-files/src/patches.rs` | `tools/exefs_patches.py` | the ExeFS patches' parse |
| `game/sites/sites.toml` (the `totk.*` rules' comments name the sets: `realtime`, `bounce`, `climb`, `shutter`, `fade`, `aspect`, `fov`, `mapview`, `shadow`, `cascade`, `grass`, `lightning`) | the patch sets of the same names | the Switch 1 findings, found again in the Switch 2 build |
| `gpu/vk/vk_draw.cpp` (`sampler_make`) | `runtime/vk_texture.c` `make_sampler` (`5dcac1998`) | the Anisotropic filtering row raises only samplers that repeat on U and V |

The Cheats tab (`game/crates/cheat-code/src/builtin.rs`): what each cheat changes in the game was found by the makers of the
1.4.3 cheats collected by Skyla Kikari in [MyNXCheats](https://github.com/Arch9SK7/MyNXCheats); no cheat file is in this
repository. The Clear fog setting (`host/totk_fog.c`) follows the idea and the preset names of TromptZ's
[TotK Clarity Patcher](https://github.com/TromptZ/Zelda-Tears-of-the-Kingdom-Clarity-Patcher), written anew; none of its code is
here.

## What the Linux release adds

The release's AppImage starts with the AppImage project's runtime
([type2-runtime](https://github.com/AppImage/type2-runtime) `20251108`, MIT, Copyright (c) 2004-23 Simon Peter and the AppImage
contributors), a static program with [squashfuse](https://github.com/vasi/squashfuse) (BSD-2-Clause),
[libfuse](https://github.com/libfuse/libfuse) (LGPL-2.1), zlib, zstd and musl in it. It is downloaded when a release is made
(`scripts/release_github.py`) and is not in this repository; its source is at the links.

In it are three libraries of Ubuntu 22.04, unchanged, for a window on X11: [libxkbcommon](https://github.com/xkbcommon/libxkbcommon)
and libxkbcommon-x11 1.4.0 (MIT) and [libxcb](https://gitlab.freedesktop.org/xorg/lib/libxcb)'s libxcb-xkb 1.14 (MIT). They are downloaded
the same way; their licences are beside them (`licences.txt`), in the AppImage and in the game's folder (`TotK NS2E libs`).

## What this repository does not contain

No game files and nothing made from them: no executables, RomFS files, lifted or decompiled code, images, shaders,
textures, sounds, movies, saves, keys or screenshots of the game. Everyone builds the game from their own legally
obtained copy, on their own PC, and what the build makes stays there. `.gitignore` keeps the build's folders (`work/`,
`build/`, `gen/`, `image/`) out of git. The documentation holds facts about the game's code and files (names, counts,
offsets, sizes) needed to make it run, and nothing of the game itself.

The MagicBeanDev and Longshot artwork (`assets/branding/`) is not in this repository: the logo files are the project's
own.

## Trademarks

This is an unofficial fan project, not affiliated with or endorsed by Nintendo, MagicBeanDev or the TotK Recomp
project. The Legend of Zelda, Tears of the Kingdom, Ocarina of Time and Nintendo Switch are trademarks of Nintendo.
Longshot is the name of MagicBeanDev's project; this fork keeps some of its internal names (`longshot-builder`,
`longshot-game`, the `LONGSHOT_*` switches) so that its code still merges, and is not Longshot.
