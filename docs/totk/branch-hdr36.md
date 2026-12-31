# Branch fix/hdr36: RenoDX's tone map with Native HDR (issue 36)

Written 2026-12-31. A player asks for the HDR look of RenoDX's TotK mod, which the Switch 1 port (TotK Recomp) has.
The HDR page has it now as **HDR tone mapper: Vanilla / RenoDX**, shown in TotK alone while HDR is Native. RenoDX is the
default since v0.8.0 (Vanilla before). With Vanilla, with Expanded and with HDR off, which stays the default of HDR itself, the renderer is asked for
nothing and draws what it drew.

All of it was checked by numbers first, on a display with Windows' HDR off. **Then the maintainer looked at it on an LG TV in HDR (2026-12-31)**, the
highlights on the surface and a fire in the Depths, and found RenoDX the better one; a fire alone changes little.

## How TotK makes its picture

| Program (fragment, key) | What it does |
|---|---|
| `b54d1315c967e5ca` | SDR's tone map, the Switch 1 one: the bloom (at most 10,000) and the scene added, `1 - e^-x` by channel and by luminance mixed by the luminance squared, then a grade of the saturation (`c3[0]`, `c3[1]`) |
| `241f460d73d81b8c` | the same in the HDR output, then what comes out above `c3[5]` (0.6) is lifted towards `c3[4]`, the peak over the paper white |
| `ab5a27abbe1ac6a4` | FXAA, no limit |
| `3970ec707e5e4bec` | AMD's CAS: works on the picture times 1/3.5 and limits it to 0..1, so it cuts at 3.5 paper whites |
| then the HUD | drawn in linear light, 1.0 the paper white |
| `a9e50756ecddb271`, `cd7e8b1c74085cd8` | the HDR10 window: to BT.2020, times the paper white, PQ |
| `0b253e8847fa6d00`, `7b89c640699a1a29` | the same with CAS in it (window and picture of different sizes), cut at 4 paper whites |

Uniforms read in the game (`RX_VK_DUMP_ARGS`, whose lines give the fragment stage's buffers now): `c3 = [0.99 0.18 0.5 0
3.5 0.6 0.5 0.2]` at 1000 / 200 nits. **The game draws for the lowest of the display's peak, 700 nits and 3.5 times the
paper white** (main `0x8062f158`: `+0x212 = min(mode[516], mode[512] * paper white)`, then `0x803b53f0` takes the lower
of it and the peak). So Vanilla ends at 700 nits at a paper white of 200, and at 350 nits at 100.

## Native's path is the base, not SDR's

Only the curve inside the HDR tone map is exchanged. It takes the same light as SDR's; the HUD, the text and the menus stay
at the paper white; the game's own menus and movies in HDR stay; the encoding is BT.2020 PQ already, which RenoDX's gamut
needs; and the contrast row acts on it as on Native (`hdr_encode.comp`). From the SDR path all of that would have to be
made again, over a picture that has lost everything above 1.

## What was made

- The renderer's curve hook (`GAME_HOOK_CURVE`, made for PsychoV35) learned two shapes and one operation, none of them
  naming a game: an exponential tone map, a limit to 0..1 scaled back, and a word of the program's own uniform buffer. A
  program that does not read that word itself is refused: SDR's tone map holds the same constants and does not read the
  peak, so it is left alone. `MKWVK_API_VERSION` is 102.
- `game/mods/hdr/src/renodx_totk.rs`: RenoDX's formula (43c067b7, `src/games/totk`), at its defaults, as a curve. Its purity
  search is solved instead of stepped. The three differences from RenoDX are at the head of the file.
- Three patches: the tone map, and the two CAS limits raised to the display's peak. The peak and the paper white are in the
  patches; a slider moved makes them again half a second after it rests, and the programs are translated again then.
- Gated on TotK's build id. BotW and other builds see neither the row nor the patches.
- `HOS_VI_HDR_REPORT=1` counts as an HDR display for the mod, so the path can be dumped on an SDR display.

## Checks

**Against RenoDX.** `cargo test -p sysmod-hdr`: 4,000 colours against a line-by-line f64 port of its slang, within 0.2%; mid
grey; greys rising and never past the peak; no NaN or negative value from NaN, infinite and negative inputs; the peak at
six pairs of sliders. `tests/test_curve_pass.py`: the shapes on made-up programs, and those refused.

**In the game**, `HOS_VI_HDR_REPORT=1`, 2560x1440 picture, 3840x2160 window. Each row takes the dumped light, computes the
three curves offline from the same texels and compares the drawn picture (R11G11B10F: one step is up to 3.1%).

| Run (dump) | Scene | Worst difference from RenoDX's | Brightest (paper whites, BT.2020) | Vanilla's there |
|---|---|---|---|---|
| `hdr-reno3` (3300) | Lookout Landing, day | 3.0% | 4.76 of 5 | 3.50 |
| `hdr-reno-sky2` (3300) | Ukouh Shrine, bright sky | 3.0% | 3.53 of 5 | 2.40 |
| `hdr-reno-cave2` (3300) | Hebra South Summit Cave | 2.3% | 0.61 of 5 | 0.52 |
| `hdr-reno-title` (1000) | the title | 2.3% | 2.97 of 5 | 1.42 |
| `hdr-reno-p4000c` (3300) | Lookout Landing, peak 4000, paper white 100 | 3.0% | 3.96 of 40 (the texels sampled held no light above 5) | 2.19 |
| `hdr-reno-p400` (3300) | Lookout Landing, peak 400, paper white 400 | 3.0% | 0.99 of 1 | 1.00 |

- No NaN and no negative value in any of them.
- Mid grey (scene light 0.17 to 0.19): 0.1638 in SDR and Native, 0.1654 with RenoDX (+1%); within 1.5% in every scene.
- Shadows are darker than the game's, by RenoDX's 2.2 gamma: light 0.02 comes out at 0.0156 instead of 0.0198; the cave's
  median texel is 11% off SDR's.
- Hue against the SDR picture's: median 0.3 to 1.5 degrees, 95% within 6.
- The window's PQ, read back: Vanilla's brightest 697 nits, RenoDX's 972 at a peak of 1000. The inventory's white (Vanilla)
  199 nits at a paper white of 200.
- Peak 4000 with a paper white of 100 first ended at 2,000 nits (the 3.5 above was not known). The
  curve and its test know it now: `hdr-reno-p4000b`'s window goes to 3,068 nits, and its tone map to 32 of 40 paper whites.
- At 400 / 400 the window has pixels of 750 nits, above the peak. They are the HUD's added glow, drawn after the tone map:
  Vanilla has the same 750 (`hdr-native-p400`), and the tone map and scaler of RenoDX end at 1.0 there.
- **The menu** (`hdr-menu6`, keys by script, `HOS_VI_HDR_REPORT=1`): the row shows under HDR contrast; RenoDX chosen, the peak
  moved to 1300 and Vanilla chosen again each reached the renderer without a restart (3, 3 and 0 curves). The row's text was
  seen in English only.

**Everything else unchanged.**

- All 44,219 programs of the prepared cache translate to the same SPIR-V as in main's build of 2026-12-29
  (`game-before`), byte for byte.
- HDR off and Expanded with RenoDX chosen: no hook reaches the renderer (`hdr-off-after`, `hdr-exp-reno`), and SDR's drawn
  tone map is SDR's formula.
- Not done: a presented frame of HDR off compared byte for byte between the two builds. Two runs' frames differ by their
  animation, so the programs were compared instead.

## Left

- **Seen on one HDR screen so far.** Where to look: the sun, lamps and the sky (bright, not flat, still coloured); caves and night
  (dark, not lost); fire and the title's green glow (no change of hue); the HUD and the text (as bright as with Vanilla);
  a slider dragged with RenoDX on (the look follows after half a second; a hitch or a flash there).
- **Vanilla's own limit is not touched.** It could be lifted for plain Native too (the frame object's `+0x212`), but the
  game's expansion was tuned for 3.5 and pushes everything above 0.6 up with the peak. A separate decision.
- The swapchain's HDR metadata (`vkSetHdrMetadataEXT`) is still not set: a display that maps by it guesses the peak.
- The in-game scale of the paper white (`+0x21c`, a value of the display mode) was 1 in every run.
- The translator's stamp changed, so players' shaders are prepared again at the update. As the programs are the same, a line in
  `gpu/vk/shader_stamp_same.txt` at the release would spare them that, if nothing else in the translator changed since.
- `cargo test -p api`'s doctest step fails with no output here, as progress.md says it did before.
