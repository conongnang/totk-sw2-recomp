# Branch fix/filters19: the post-processing filters do nothing (issue 19)

Written 2026-12-24 from code and an older frame dump, before any run. **Run the same day**: Depth View, Vivid and HDR Vibrance change
the 3D picture and leave the HUD; the pause menu's background is not filtered twice; Depth View with FSR 3.1 and 2x frame
generation is right; CRT and Colour vision draw. Left: Native HDR.

## The cause

ReShade's presets were recorded in one place, `finish_upscale_picture` (`gpu/vk/vk_draw.cpp`), which only Ocarina of
Time's gameplay upscale network reaches (a compute dispatch, by its program key). TotK has no such dispatch, so all 25
presets and User did nothing, and nothing was logged. By reading only: no run with a preset picked exists.

## The rows

| Row | In TotK before | Now |
|---|---|---|
| ReShade preset, User preset file, Rescan | never recorded, no log line | recorded after TotK's FXAA draw, before its HUD |
| ... HDR Vibrance | the same, and it was for Native HDR only | draws in SDR and HDR (`LongshotColorSpace=Any`) |
| ... Depth View, Depth Haze | the same | the scene's depth should reach them (`vk_temporal.cpp` `temporal_note_scene_draw` takes TotK's camera): by reading |
| CRT filter, scanlines | drawn at the present, for any game; left out in Native HDR, which its row says | the same, and logged when it starts |
| Colour vision | drawn at the present, SDR and HDR | the same, and logged when it starts |
| Anti-aliasing | nothing (it leaves out an Ocarina of Time program) | hidden in TotK |
| Upscaler: Off (no upscaling), MAKO Scaler | the same picture as Game's own | not offered in TotK |
| Sharpness, DLAA before the bloom | hidden already | the same |
| Clear fog, Anisotropic filtering, Window scaling filter | not tied to a program of Ocarina of Time's | not changed |

If the reporter's filter was CRT or Colour vision, **this branch has not found why it did nothing**: by reading, both work.

## Where the preset is drawn

- `gpu/vk/totk_picture.h`: after the FXAA draw, program `3970ec707e5e4bec`: one colour target, level and layer 0, 640x360 or
  more. It writes the B10G11R11 picture, and the HUD draws into the same target after it.
- **The game leaves FXAA out of some frames** (after 0.5.1, issue 19: "the filter is off at a field of view of 120"). At
  Lookout Landing it never draws it at 115 and 120, and at the usual field of view not in the first 800 frames or so after the
  load. The picture is then the target of the draw before it, the bloom's composite `b54d1315c967e5ca`, and the HUD goes on
  that; with FXAA, a copy (`ab5a27abbe1ac6a4`) comes between. So the composite's target waits for the preset
  (`totk_picture::Waiting`): FXAA takes the wait's place, and any other draw into that picture or from it (the HUD's first, or the
  window's copy) has the preset recorded before it. Once a frame either way.
- `vk_draw.cpp` `ReshadeGuard`, at the end of `draw()`, gated on TotK's build. It is declared before the history and
  effects guards, so it ends after them. A draw left out (its pipeline not ready) gets nothing; the engine's upscale in the
  draw's place (`RX_VK_TOTK_UPSCALE=1`) does.
- The preset comes before the present, so frame generation, the window filter, windowed or fullscreen don't skip it: by
  reading.

## The log

- `vk: ReShade: recording N pass(es) at WxH before the HUD (SDR|linear HDR[, gameplay depth])`: once a prepared preset.
- `vk: ReShade: a preset is picked but not drawn in the last 600 presents: <reason>`, then `... is drawn again`.
- `vk: screen effects: system/crt's output effect ... is drawn: ...` (and `system/colour-vision`): once an effect.

## Left

- Mods' own `gfx.effect` screen effects (before and after the upscale) wait for the same network and still do nothing.
- Sharpness could be drawn at the same place as the presets.
- A preset may be drawn twice on a paused or inventory background, if TotK keeps the finished picture and puts it through
  the FXAA draw again. Not known: look at the pause menu in a run.

## The runs

World up at about 2,400 to 4,200 presents. One run a line of `LONGSHOT_SET`:

    & D:\git\totk-sw2-recomp\scripts\totk_run.ps1 -Name filters-depth -Root <checkout> -Seconds 120 -Profile profile-totk `
      -Pristine -Shots -ShotEvery 300 -FastUntil 1250 -Env @{
        HOS_INPUT_SCRIPT='21:A,23.5:A,25.5:A,27.5:A,29.5:A'
        LONGSHOT_SET='system/graphics:reshade_preset=system/reshade-presets:depth-view' }

| `LONGSHOT_SET` | Look for |
|---|---|
| `system/graphics:reshade_preset=system/reshade-presets:depth-view` | the 3D grey by depth, the HUD in colour; the `recording` line with `gameplay depth` |
| `system/graphics:reshade_preset=system/reshade-presets:yemaowuxin-vivid` | stronger colour against a run without it, no flicker, the pause menu's background not stronger still |
| `system/graphics:reshade_preset=system/reshade-presets:hdr-vibrance` | the `recording` line says SDR; the change is slight |
| `system/crt:crt_filter=2` | scanlines; its log line |
| `system/colour-vision:colour_vision=1` | changed reds and greens; its log line |

**CRT and Colour vision are not in a windowed run's screenshots** unless `RX_VK_SHOT_FX=1` is in `-Env` too: they are taken
before the output effects. ReShade is inside the game's frame and shows in any. Then depth-view once more with an upscaler,
with frame generation, and with Native HDR.
