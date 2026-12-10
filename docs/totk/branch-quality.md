# fix/quality: five quality gaps from TotK Recomp, ported or checked

The task (2026-12-10): `docs/totk/recomp-audit.md` ranks 10, 11, 15, 16 and 17. Port TotK Recomp's load-dependent
quality set (`steady`, P001) and its optional DLSS fixed exposure (R039/S21); look first at three that may not apply to
the Switch 2 build (puddle flicker R035/S18, grass cut at 200 % H050, CJK shared fonts H015) and port only what shows wrong.
The PC has an AMD RX 9070 XT: DLSS cannot run here.

## Summary

| Rank | Gap | Result |
|---|---|---|
| 16 | Load-dependent quality (P001) | **Ported**: `totk.lodSteady` site and the Graphics > Detail row **Steady detail** (`HOS_TOTK_LOD_STEADY`), off by default as in TotK Recomp |
| 17 | DLSS / FSR 4 / XeSS auto exposure on TotK's pre-bloom input (R039, S21) | **Ported** as an option: the Upscaler rows' **Fixed upscaler exposure** (`upscaler_fixed_exposure`), off by default as in TotK Recomp; not run (no NVIDIA GPU; FSR 4 is not in this PC's build, and FSR 4 / XeSS do not take TotK's pre-bloom input in SDR at all, below) |
| 15 | Puddle / water flicker (R035, S18) | **Not checked**: no water reached by scripted input from the test saves (Lookout Landing has none in reach; Kakariko's pond missed in five scouting runs); nothing ported |
| 10 | Grass cut at Grass distance 200 % (H050) | **Not needed (by sight)**: cut grass stays cut at 200 % as at 100 %; this fork reads GPU results back on the game's own invalidates, with no size limit like TotK Recomp's 64 KiB; the cut sound per swing needs an ear |
| 11 | CJK shared fonts (H015) | **Not needed**: zh-Hans and ko runs draw the title, the HUD and the inventory text right, ellipses and punctuation on the line; the game uses its own RomFS fonts (`Font/Font_CNzh`, `Font_KRko`, `Font_TWzh` `.Nin_Ounce_NVN2.bfarc.zs`) |

## 1. Steady detail (rank 16, P001)

TotK Recomp's `steady` (`recomp/patches-v143.txt:22`, 1.4.3 main+0x586954: `cmp w10, #8` -> `mov w10, #9; cmp w10, #8`).
The Switch 2 counterpart is the graphics settings setup **`f_806dbc00`** (1.4.3 main+0x5868c4), found by the 1.4.3 words
`39418169 aa0803eb 39063009 39419509` at 1.4.3 main+0x58693c, once in the Switch 2 image at 0x806dbc78. The shape is
the same as 1.4.3's with a `pacibsp` and the two `strb` moved before the compare:

- `+0x68 ldr w10, [x10, #0x38]` (the level); the three getters' slow paths (`tbz` at +0x64, +0x74, +0x88 to
  0x806dc2c0, 0x806dbf24, 0x806dbf74) rejoin at +0x68, +0x78 and +0x8c, all before the compare;
- `+0x90 strb w9, [x0, #0x18d]`, `+0x94 cmp w10, #8`, `+0x98 b.gt 0x806dc6bc` (the epilogue: `ldp`/`retab`, no read of
  w10); a level of 8 or under falls into the list walk that lowers the detail under load. No branch lands on +0x94 or
  +0x98.

The site `totk.lodSteady` is a data rule, `after` the `strb` at +0x90, `floor_u32` on `w10` by the value
`totk.lodSteady` (`hos_totk_lod_steady`: 9 with the row on, 0 off, the game's). The lift places it
(`gen/edits.txt`: `806dbc00 ... site: totk.lodSteady`). Host: `host/totk_quality.c` reads the row at the start
(`HOS_SETTING_START(totk_lod_steady, 0)`) beside the other quality sets, sets nothing in another game or when the site is
not placed, and logs `totk: detail held at its top level, not lowered under load (Steady detail)`.

Setting: `game/mods/graphics/mod.toml` `totk_lod_steady` (toggle, default off, restart, TotK only, Graphics > Detail after
Grass distance, switch `HOS_TOTK_LOD_STEADY`), translated in the 13 languages; `schema-gen` run; the switch table's
`SETTING` row; `tests/test_menu_ini_keys.py` holds its key.

## 2. Fixed upscaler exposure (rank 17, R039, S21)

TotK Recomp first took DLSS's AutoExposure away (fd08b5c: in the Depths a flat fogged patch read 30.09-30.79 of 255
frame to frame with it, 30.4-30.7 without) and then made it a setting, `dlss_fixed_exposure`, off by default (efb8962).
Here the same as a row on the Upscaler page, **Fixed upscaler exposure** (`upscaler_fixed_exposure`, renderer, live,
shown with DLSS, DLAA, FSR 4, FSR 4 Native AA, XeSS and XeSS Native AA, TotK only, off by default):

- `gpu/vk/upscaler_exposure.h` (new, plain): `fixed(hdr, pre_bloom, row)`: true only for a feature made for HDR colour,
  fed TotK's linear light before its bloom (`temporal_hdr_input()`), with the row on. The game's native HDR after its tone
  map keeps the vendor's exposure.
- `vk_dlss.cpp`: `NVSDK_NGX_DLSS_Feature_Flags_AutoExposure` only when not fixed (no exposure texture is given, so DLSS
  takes 1, as in TotK Recomp); the fixed state is part of what makes the feature again (`feature_fixed`, logged "its
  exposure fixed at 1 (the Fixed upscaler exposure row)") and of the refusal's key.
- `vk_fsr4.cpp`: `FFX_UPSCALE_ENABLE_AUTO_EXPOSURE` only when not fixed (no exposure resource on Windows: AMD's default
  of 1); a context of the other state is made again.
- `vk_xess.cpp`: `XESS_INIT_FLAG_ENABLE_AUTOEXPOSURE` only when not fixed (XeSS's exposure multiplier, 1 by default).

**What FSR 4 does on AMD here.** FSR 4 is not in this PC's builds (`totk_build.ps1` builds without `--upscaler`; FSR 4
needs `--upscaler fsr4`, which fetches AMD's DLLs: not done), so the row cannot be tried on it. From the code: FSR 4 and
XeSS make their HDR context only for the game's native HDR picture (`present_native_pq`), unlike DLSS, which also takes
`temporal_hdr_input()`. Since fix/taa every engine runs before TotK's bloom (`totk_taa.h` `pre_bloom_mode`), where the
chain refuses an engine not made for HDR colour (`vk_temporal.cpp`: "its feature is not made for HDR colour"). So in SDR
FSR 4 and XeSS do not run on TotK at all (the chain falls back); with the native HDR picture they run, with their own
exposure unless the row is on. That is a gap of its own (below, "Left").

## 3. Puddle and water flicker (rank 15, R035, S18)

The plan was a still camera over a pond with TAA off and on (`RX_VK_FSR=1`, branch-taa.md), shots every 10 frames,
and the per-region mean over frames (`flicker.py` in the session's scratch folder: a pure-Python PNG reader, a grid of
mean luma, the largest frame-to-frame jumps; on the grass runs' still frames it reads 1-6 levels of 255 of jump, wind
and Link's idle). No water was in view in any run:

- Lookout Landing (the Continue): no water within reach of the tower.
- Kakariko Village (the third slot of the save list: `21:A,23.5:A,25.5:B,28:DOWN/300,31:DOWN/300,34:A,36.5:A`, 7 PM):
  the minimap shows the pond beside the start, but five scripted walks (`q-kak`..`q-kak4`, `q-water-off`) went past
  it (the rock wall, the house, the road north); the camera's pans showed no water surface.

So nothing is ported. The way to check it: stand Link at a pond by hand, save, and run that slot with the camera
still, TAA off and on, with `flicker.py` over the water's cells; port TotK Recomp's volume-mask depth bias
(cc84958: LEQUAL/GEQUAL draws matched by their blend/depth signature, a bias toward the viewer) only if they flicker.

## 4. Grass cut at Grass distance 200 % (rank 10, H050)

TotK Recomp's bug (86470f4, its #1653): with the cut map grown past 128 x 128 (192 x 192 at 150 %), the map was over its
renderer's 64 KiB fence write-back limit, so the CPU kept reading the map from before the first cut and every swing over
cut grass played the cut sound and particles again. Runs here (the test save, Lookout Landing, Link walked off the
tower's platform into the tall grass by the stairs, six sword swings at one spot 1.5 s apart, shots every 15 frames):

- `q-g200b` (`HOS_TOTK_GRASS_RANGE=200`: `grass map 125 m, textures 512x512 and 256x256`): the first swing cuts the
  grass in front (shot 2715 against 2685: stubs and flowers where the blades were), the later ones swing over stubs, and
  the patch is still cut at the end (3390). After one later swing (3075) a few leaf specks fly near the stairs; at 100 %
  the same frame has none, but 4 specks in one frame of 15 cannot tell a cut burst from the wind's leaves.
- `q-g100b` (the game's 128 x 128): the same otherwise, frame for frame (shot 2985 alike).
- This fork has no size limit of that kind: GPU results the CPU reads go back on the game's own invalidates ("readback
  pages", `vk_memory.cpp`), whatever their size. Run `q-g200rb4` (`RX_VK_LOG_READBACK_RANGES=2`, the largest first)
  logged the ranges the CPU reads during the swings: the largest is 0x20200 bytes, read about 550 times in each logged interval, then
  0x5ac0, 0x2000, 0x14c0; no range of the grown cut map's size (256 x 256) is read. So either the game reads the cut
  map from the CPU in smaller pieces or not at all here; nothing in it depends on a size limit.

So nothing to port. Not judged: the sound per swing (runs are muted); a hand check by ear at 200 %.

## 5. Chinese and Korean shared fonts (rank 11, H015)

`host/nn_applet.c` still answers `nn::pl` with a loaded, empty font. TotK Recomp's fix (41eb234, f0011b8) hands the
firmware's shared fonts decoded; its symptom was Chinese text with the wrong metrics and the ellipsis off the line. Runs
`q-zh` (`HOS_LANGUAGE=zh-Hans`) and `q-ko` (`HOS_LANGUAGE=ko`): the title menu (继续游戏, 从头开始, 选项, amiibo设置,
ZELDA NOTES设置), the logo, the HUD's effect name and the inventory pages (names, descriptions, the button bar) draw in the
right glyphs with even metrics and punctuation on the line, in both languages. The Switch 2 RomFS has its own CJK font
archives (`Font/Font_CNzh`, `Font_KRko`, `Font_TWzh`), which the game draws with. Nothing to port; fonts from a firmware
dump would be needed for it anyway.

## Tests

- `tests/test_totk_quality.py`: the `totk.lodSteady` row (form, rule, value, register, its instruction at +0x90 the
  `strb`), its value symbol, the owner row; the level 9 with the row on and 0 by default, unplaced or in another game.
- `tests/test_upscaler_exposure.py` (new): the rule's table compiled; the three engines leave out their own exposure only
  when fixed and make the feature or context again on a change; the row off by default, TotK only, its key saved.
- Fixtures that follow: `tests/dlss_feature_size_test.cpp`, `tests/test_dlss_native_transition.py`,
  `tests/test_hdr_encode.py`; `tests/test_menu_ini_keys.py`, `tests/test_i18n_complete.py`, `test_switch_table.py`
  (its other failures, `HOS_TOTK_GUARDS*` and `HOS_TOTK_HAND_SCALE*`, are main's), `cargo test -p sites`.

## Runs

All from `-Pristine` saves, `-FastUntil 1250` (Kakariko 2100), shots at 1280x720 unless said, never committed.

| Run | Switches | What it showed |
|---|---|---|
| `q-g200` | `HOS_TOTK_GRASS_RANGE=200` | the tower's platform and the path; swings on the path (no grass); 60 fps |
| `q-g100` | `HOS_TOTK_LOD_STEADY=1` | `totk: detail held at its top level, not lowered under load (Steady detail)`; 60 fps held, no fatal |
| `q-g200b`, `q-g100b` | 200 % / 100 %, into the grass, six swings | above, section 4 |
| `q-g200rb`, `q-g200rb2` | 200 %, `RX_VK_LOG_READ_TEXELS=1`, `RX_VK_LOG_READBACK_RANGES=2` | both ended at the title (16 s, 19 s) with an access violation in `amdvlk64.dll+0x12e7a8`; the runs without those diagnostics never did |
| `q-g200rb3` | 200 %, `RX_VK_LOG_READBACK_RANGES=2` | ended 2 s after the start: an access violation in `GeneralFormatAsync_` (a guest write to 0x40) |
| `q-g200rb4` | the same again | ran through: the readback ranges above |
| `q-zh`, `q-ko` | `HOS_LANGUAGE=zh-Hans` / `ko`, the inventory opened | section 5 |
| `q-load`, `q-kak`..`q-kak4`, `q-water-off`, `q-water-fsr` | the save list, the Kakariko slot, walks and pans | the slot list (third: Kakariko Village, 7 PM); no water in view (section 3) |

## Left

- **FSR 4 and XeSS refuse TotK's pre-bloom input in SDR**: their `prepare` makes an HDR context only for
  `present_native_pq`; DLSS also for `temporal_hdr_input()`. Making them HDR there too (as DLSS) is likely what fix/taa
  meant; it needs a build with `--upscaler fsr4` (AMD's DLLs) to run on this PC.
- Fixed upscaler exposure is unrun: DLSS needs an NVIDIA GPU, FSR 4 an FSR 4 build. A hand check in the Depths with the
  row on and off (distant fogged blocks steady or flashing).
- Steady detail shows nothing at Lookout Landing at 60 fps (the lowering happens under load): a hand check in a busy
  place (a fight, Hyrule Field at speed) for detail that drops and comes back.
- The cut grass's sound per swing at 200 %, by ear.
- Puddle and water flicker: unchecked (section 3); needs a save beside a pond.
- Three of 15 runs ended early at the start or the title, all with diagnostic logging on (`q-g200rb`, `-rb2`:
  `amdvlk64.dll+0x12e7a8`, with `RX_VK_LOG_READ_TEXELS=1`; `-rb3`: a guest null write in `GeneralFormatAsync_` 2 s in);
  the same run again (`-rb4`) and the 12 others ran through. Neither crash is near this branch's code (the steady rule is
  off in them, the exposure row has no engine to act on); worth a look if they come back on main.
