# fix/ls-upscale: Longshot's upscaler speed-ups that TotK reaches

Branch `fix/ls-upscale` (worktree `D:\git\totk-sw2-wt\ls-upscale`, from `21a8422`), 2026-12-27. Twelve Longshot commits made
since `34e2fa549` were read against what TotK runs. Nothing here was run in the game or on a GPU: no picture was compared
and no time was measured.

## What TotK runs

- With an Upscaler chosen (FSR 3.1 is the AMD one), the temporal chain draws at the effects point, before the particles, on
  linear HDR light (`draw_engine` with `pre`), as anti-aliasing at the scene's size; `RX_VK_TOTK_UPSCALE=1` makes it a real
  upscale. The game has no TAAU network and is told none can be made (`host/nvn_dlss_hdr.c`).
- `upscaling = "lanczos"` is the window's scaling filter (`opts.upscale`), after everything else. **None of these commits
  touches it**: a player on it with the Upscaler off gets no speed from this branch.

## Taken

| Longshot | Here | Switch (default on) |
|---|---|---|
| `54b289102` | FSR 3.1's accumulate pass at half precision with the approximate Lanczos, where the GPU has `shaderFloat16` and `shaderInt16`; made in FP32 if its pipeline fails | `RX_VK_FSR3_ACCUM_FP16` |
| `667d917ce` | `prepare_inputs` reads the depth once a group (a 10x10 shared tile); `prepare_reactivity` without mask reads where there is no mask; `spd_mips` cleared only on a step down in size. The changes to AMD's headers are patches in `recipes.toml`, on a copy: `third_party/fidelityfx-sdk` is as AMD ships it | `RX_VK_FSR3_SEC_FAST` |
| `d4d698d78`, in TotK's form | FSR 3.1's last pass writes the scene itself, one pass over the whole picture less (`output_into_target`, `fuse_out`). Upstream does this at the network's place, with a squared variant of the pass (`accumulate_square`): TotK's light is linear there, so the stock pass is right and that variant is not here. Not with DLSS 5's pass or `RX_VK_TOTK_TAA_DEBUG=alternate`, which need the chain's own image | `RX_VK_FSR3_DIRECT_OUT` (ours) |
| `320a5fa25` | The scene's depth and colour kept for the upscaler, the mask and frame generation are refused only when they themselves went, not when any texture did (`texture_saved_stands`). TotK streams textures all the time, and a refused frame has no upscaler. This fork's `give_camera` takes the depth's id for it: upstream's patch alone would have refused every made frame here | `RX_VK_SCENE_EXACT_STALE` (ours) |
| `7f5cd0fb4`, its timers | `RX_VK_PASS_TIMING=1` names `dlss_prep`, `totk_motion`, `reactive_mask` and `dlss_out` beside `fsr3 <pass>` | (none new) |

## Left out

| Longshot | Why |
|---|---|
| `1402f5ef8` faster game upscaler on AMD Windows | It is for matrix networks on RDNA 3 and 4 only. TotK has no gameplay network, and an RX 6800 is RDNA 2. The one network in TotK's files is the movies' (`Lib/Rouleau`, notes-renderer-plan.md); whether a movie dispatches it was not checked in a run. `RX_VK_MMA_WMMA16_FAST=1` is here already to try it on RDNA 3 or 4 |
| `38da98b15`, `dbab5fa6a`, `b14892ed8` VRS | This fork has no Variable Rate Shading: no mask, row or switch |
| `7f5cd0fb4`, the rest | Turf and mesh capture passes: not in this fork |
| `256cc14c4` hair, `3aa5374c0` 300 bones | Ocarina's skinned draws, found by its vertex layout: `temporal_note_skinned_draw` returns at once for TotK, whose motion is `vk_totk_motion.cpp` and has no bone limit of that kind (it keeps whole blocks, up to 64 KB each). The other bone limit is ray tracing's, whose rows are hidden in TotK |
| `a49332bb0` a history view not made | Only when the driver fails to make an image view, in a mod's `blendHistory` (the Shadows mod's is off and names a program of Ocarina's) and in the stand-in for a network. No path of TotK's own was found to either |

## Checked, without the game

- The stock FSR passes compile to the same bytes with and without the new patches (30 of 30); all 168 shaders compile, the
  same bytes twice. `spirv-val` is not on this PC: the modules are not validated.
- New: `tests/test_fsr3_direct_out.py`, `tests/test_upscaler_saved_textures.py`. Upstream's checks for the two FSR commits are
  in `test_fsr3_drs_resize.py`, `test_fsr3_release_frees.py` and `test_fsr3_shader_options.py`. Each fails without its change.
- Upstream's comparison of the FP16 and FP32 pictures needs a GPU and was not run.
- The renderer files changed compile with the real build's flags, without NGX: `dlss_nr_running` in the NGX build of
  `vk_dlss.cpp` was not compiled. Linux was not built.
- `test_fsr3_math.py`, `test_movie_upscale_policy.py` and `test_upscale_independent.py` fail in `run_all.py` on this PC because
  there is no `g++`; each passes with `--cxx clang++`.

## What to look for in a run

Upscaler on FSR 3.1, with `RX_VK_PASS_TIMING=1`, a still view at Lookout Landing:

1. `vk: fsr3: its passes are ready (with subgroup operations, accumulate fp16, fast secondary passes)`, and no line that a
   pipeline failed.
2. The time of `fsr3 ...`, and `dlss_out` gone from the list. Then the same with each FSR switch at 0, one at a time.
3. The picture the same with each switch at 0 and 1: a lamp and the sun (bright light), grass and Link while the camera
   turns (ghosts), thin things far away (flicker). Half precision may change the last bits, not what is seen.
4. While riding fast or after a warp (textures come and go): fewer `the scene depth may be gone` and `the scene's target may
   be gone` lines than with `RX_VK_SCENE_EXACT_STALE=0`. A wrong depth, a smear or a flash there is the risk of that change.
5. Frame generation still makes frames.

## Where a merge can meet it

`draw_engine` and the guards in `vk_temporal.cpp`; `PassId`, `prepare` and `upscale` in `vk_fsr3.cpp`; `give_camera`'s
signature; `texture_saved_stands` beside `texture_still_resolved` in `vk_texture.cpp`; `recipes.toml` and `gen-shaders`' `jobs`.
A later merge of Longshot brings `accumulate_square` and its own form of `fuse_out`: keep the linear case for `pre`.
