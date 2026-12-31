# HDR (`system/hdr`)

A system mod, always on (the player may switch it off): HDR10 out on an HDR display, and RenoDX's PsychoV35 tone map for the game's own
HDR (#2434; it was the renderer's Tone mapper row and its `scene_tonemap_pass.h` and `psychov35.h`).

## Settings and keys

Its `mod.toml` declares the HDR section's rows with their keys in `longshot_options.ini` as players' files hold them
(`tests/test_menu_ini_keys.py`'s FROZEN): `hdr`, `hdr_paper_white`, `hdr_peak_brightness`, `hdr_contrast` and
`hdr_tone_mapper`; and TotK's own `hdr_totk_tone_mapper` (Vanilla, RenoDX, the default; shown in TotK alone). The first four are the renderer's values (`"abi"`: the settings snapshot): the HDR10 swapchain, the
paper white and peak the game is told, the Expanded picture's grade. The menu system mod draws the rows in the HDR section,
with the HDR row's hint of why HDR stays SDR.

## What it does

With HDR on Native, an HDR display (the renderer's `hdr`) and the tone mapper on PsychoV35:

- a curve patch (`gfx.programs.patchCurve`, `gfx.curve`): the game's scene mapping programs, found by their Narkowicz
  fit's five constants and the luminance weights of its channels, take PsychoV35 (`src/psychov35.rs`, built as a list
  of float operations with `api::services::curve::CurveBuilder`) in place of the fit; the renderer knows neither;
- the scene buffer in RGBA16F (`game_core::render::want_scene_rgba16f`, the hook site `render.sceneFormat`), for the curve's
  highlights past 1. The host takes it with Native HDR alone, and the upscalers take that scene.

Vanilla, Expanded, Off or an SDR display keep the game's fit and its R11G11B10F scene. Stopping the mod releases the
patch and takes the RGBA16F scene back.

## RenoDX in Tears of the Kingdom

With HDR on Native, an HDR display and TotK's tone mapper on RenoDX (`src/renodx_totk.rs`), in TotK's build alone, three
curve patches:

- the tone map of the game's HDR output takes RenoDX's for this game, from the same light the game's own curve takes.
  Everything the game draws after it (the HUD, the text, the menus, the HDR10 encoding) stays, at the paper white. The
  program is found by its constants; the SDR output's, the same up to there, does not read the peak's word and is left;
- the game's two sharpening scalers (AMD's CAS), which cut the picture at 3.5 and 4 times the paper white, are limited at
  the display's peak instead.

The game draws for 700 nits and 3.5 times the paper white at most; the patches carry the peak past it, so a peak or
paper white moved in the menu makes them again, half a second after the slider rests. `HOS_VI_HDR_REPORT=1` (the game told HDR10 on an SDR display, for
frame dumps) counts as an HDR display here.

## Tests

`cargo test -p sysmod-hdr`: the manifest and its keys, the plan for each setting, the scene asked for reaching the host,
and the curve against RenoDX's own path (`src/reference.rs`, a port of its HLSL in f64, 3000 colours and more). RenoDX's tone map for TotK the same way against `src/renodx_totk_reference.rs`, and its rules: mid
grey, the peak, no NaN.

## Licence

GPL-3.0-or-later; `src/psychov35.rs`, `src/reference.rs`, `src/renodx_totk.rs` and `src/renodx_totk_reference.rs` are MIT (RenoDX, `LICENSE-renodx.md`).
