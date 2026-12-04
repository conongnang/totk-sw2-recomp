# fix/qa: gameplay QA from the test save

Play the way a player meets the game, from the test save's slots, and fix what breaks. Runs `qa-1` to `qa-8`, all from
`profile-totk` with the pristine test save put back first (`-Pristine`), `HOS_INPUT_FRAME_CLOCK=1`, 1280x720
screenshots, 180 s each at most. How to reach each slot: [branch-world.md](branch-world.md); the scripts are in the
runs table below. The build: main at `3b1731df` plus this branch (`667 HLE, 22 NVN functions routed, 51 OS-facing
imports stubbed`).

## The finding that matters most: the Blood Moon movie soft-locks the game (fix/movies)

**Loading the Lookout Landing slot from the title, or loading any save from the System menu in play, ends on a black
screen with the loading spinner in the lower left, for good** (runs qa-2, qa-5, qa-7; the game keeps presenting at
30 fps, interval 2, no fatal). The test save has a Blood Moon due: TotK plays it at that load, as the pre-rendered
movie `Event/Movie/DmT_SY_BloodyMoon_PreRender.webm` (qa-7, `HOS_FS_TRACE=1 HOS_VIDEO_LOG=1`: `MediaExtractorWorker`
opens it, then the VP9 decoder is made, 1920x1080, codec mode 1, its submission-ready event handed out, eight
1-image NV12 pools of 0x2f8000 bytes made, and the player's acquires 1 to 8 all say "nothing decoded (idle: its sync
not reached)"). **No `Submit*DecoderInputBuffer` call ever comes**, as in progress.md's next step 2 (the memory
movie): the same bug, now met in ordinary play. Every Blood Moon (about once a week of game time, and at a load when
one is due) will hang the game until movies play. Owner: fix/movies (`host/nn_video.c`, `host/nn_os_sync.c`): the
adapter thread's wait on the holder at adapter+0x330 (subsdk0 `DecoderAdapterImpl`, its count at +0x528) never adds
an input buffer. Quickest repro: qa-7's script (Lookout Landing slot, about 3,100 presents to the black screen), or
the Kakariko slot then PLUS, R ten times, DOWN, A (Load), A, UP, A (qa-5).

When each Blood Moon came (for fix/bloodmoon, which looks into how often they come; not investigated here):

| Run | What came just before | When |
|---|---|---|
| qa-2 | Lookout Landing slot (in-game 1:00 PM) loaded from the title, no input after the load's A | the world drawn at about 3,000 presents (the "Lookout Landing Skyview Tower" banner), black with the spinner from about 3,100 |
| qa-7 | the same | the same; the movie file opened then |
| qa-5 | Kakariko slot (in-game 7:05 PM) loaded from the title with no Blood Moon, about 50 s of play and menus, a manual save, then System > Load of that new save | right at that load (about 6,200 presents) |

No Blood Moon in qa-1 (Depths, 10:15 to 10:40 PM), qa-3 (Kakariko played from 7:05 to 8:50 PM), qa-4 (Kakariko, a save,
the Load list opened and cancelled), qa-6 (the shrine, 3 min) or qa-8 (Hyrule Field). No teleport was made in any run.

Not tried: whether B, PLUS or A skip the movie (qa-2 pressed PLUS, A, B, A at the black screen, and qa-7 B, PLUS, A:
nothing changed; a Blood Moon cannot be skipped on the console either).

## Coverage

| Feature | State | Run, what showed it |
|---|---|---|
| Load each slot from the title | works, but Lookout Landing hangs at the Blood Moon (above) | qa-1 Depths, qa-3/4/5 Kakariko, qa-6 shrine, qa-8 Hyrule Field |
| Ability wheel (hold L) | works: eight abilities drawn with icons, names, Select / Back | qa-3 frame 3960 |
| Ascend | the aiming view opens (camera up, Cancel B); in the Depths it showed a dark red patch overhead that I could not judge | qa-1 frame 4560 |
| Ultrahand | the view opens: orange tint, crosshair, grabbable goods (fruit on a stall) highlighted yellow, "A Grab"; a grab was not made (nothing under the crosshair) | qa-3 frames 5670-6930 |
| Fuse | the arrow-fuse strip works (hold d-pad UP while aiming: "Select a material to attach", the materials with counts, sort, Zonai Charge selected); the Fuse view opens (Cancel B), no object near to fuse | qa-8 frames 4140, 5220 |
| Recall | the wheel selects it and its view opens (crosshair, Cancel B) for under a second; nothing to rewind near, and the console's desaturated look was not caught in a frame | qa-8 frame 4680 |
| Autobuild | selected; Link raises his hand, but no blueprint menu was seen in the next 1.5 s (unsure: the save may have no blueprints) | qa-8 frames 5760, 5850 |
| Fire (a fused arrow) and burning grass | works: the arrow's hit lights the grass, flames drawn | qa-8 frame 4410 |
| Throwing (hold R) | the throw aim works: reticle, "Select material to throw" | qa-8 frame 6165 |
| Weather | overcast evening in Hyrule Field and Kakariko; no rain fell in any run | qa-3, qa-8 |
| Bow and aiming camera | works: over-the-shoulder aim, reticle, arrow count 999 -> 998 after a shot, "Select material to attach" | qa-1 frames 4800, 5520 |
| Melee swings, jump, sprint | works (no enemy met) | qa-1, qa-6 |
| Climbing, running, stairs | works | qa-6 (shrine, 3 min of input) |
| Night | works: the Kakariko sky from 7 PM dusk to 8:50 PM night, overcast, sky islands silhouetted | qa-3 frames 7110-10260 |
| Sky islands from the ground | drawn | qa-3 frame 7290 |
| Inventory | works: Materials tab, item icons and counts, description, effects panel | qa-1 frame 6000 |
| Map, surface and Depths, zoom | works: zoom in shows the Depths' revealed area, gloom, pins, "Hyrule Field Chasm" label | qa-1 frames 5040, 5280 |
| The Depths map's black "C" | likely right: zoomed in, the same dark brown shapes appear near the chasm and scale with the map like terrain (structure footprints), not like icons | qa-1 frames 5040, 5280 |
| Hyrule Compendium | works (the save has 0/92 creatures) | qa-5 frame 4560 |
| System menu, manual save | works: "Save progress?" with the new thumbnail; 4 files published; the Load list shows the new slot first with its thumbnail and date | qa-4 frames 4620, 5100; qa-5 |
| Load from the System menu | hangs at the Blood Moon movie (above) | qa-5 |
| Software keyboard (horse names) | fixed in code, not reached (no stable) | commit below |
| Audio in the Depths | the I3DL2 reverb and Aux run on mixes 4-7; no delay, standard reverb, biquad filter or buffer mixer is added; level -37 to -38 dBFS, 0 clipped | qa-1 |
| Audio in a shrine | the same: only the light limiter at boot (added, removed after 9 frames); -36 dBFS, peaks -15 dBFS, 0 clipped | qa-6 |
| Stability, 3 min of input | no fatal, no `unimplemented import`, no guest fault in any run; 60 fps at interval 1 (35 of 35 five-second lines in qa-6); 0 draws skipped; host private memory flat at 6,664 MB from the shrine's load to the end | qa-6 |
| Purah Pad camera | not reached: d-pad UP in the world did nothing visible (qa-5); the camera is the wheel's upper-right entry | - |
| Cooking, paraglider, swimming, rain, enemies, bomb flowers, elemental effects | not reached (see qa-8 and "Left") | - |

## Runs

| Run | Slot, switches | Script after the slot is loaded (frame-clock seconds) |
|---|---|---|
| qa-1 | Depths (`32..36:DOWN/300,38:A,41:A`), `HOS_AUDIO_TRACE=1 HOS_AUDIO_LEVEL=1` | `70:LUP/3000,74:L,77:B,79:ZR/2500,83:MINUS,86:RUP/800,88:RDOWN/800,90:B,92:UP,95:B,97:PLUS,99:R,100.5:R,102:B,104:X,105:Y,106:Y` |
| qa-2 | Lookout Landing (three DOWNs), `HOS_INPUT_LIVE` | `66:L/2500`; the Blood Moon came first |
| qa-3 | Kakariko (`32:DOWN/300,35:A,38:A`), `HOS_INPUT_LIVE` | `64:L/4000` (the wheel), then live `L+RRIGHT/1500` (Ultrahand), `L`, `A`, `RUP/700` |
| qa-4 | Kakariko | `66:PLUS`, R ten times 0.6 s apart from 67, `74:A,76:UP,77:A` (save), `82:DOWN,83.5:A` (Load list), `87:A,90:A` (cancelled: "Load save data?" starts on Cancel) |
| qa-5 | Kakariko | `66:UP,69:B,71:MINUS,73:R,75:R,77:B`, PLUS and R ten times from 81, `88:A,90:UP,91:A` (save), `95:DOWN,96.5:A,100:A,102:UP,103:A` (load: the Blood Moon), combat presses after |
| qa-6 | the shrine (`22:A,26:A,30:A`), audio trace and level | every 8 s from 50 to 170: `LUP/2500`, `Y`, `RLEFT/800`, `X`, `SPRINT+LDOWN/1500` |
| qa-7 | Lookout Landing, `HOS_FS_TRACE=1 HOS_VIDEO_LOG=1`, 110 s | `75:B,78:PLUS,80:A` |
| qa-8 | Hyrule Field by the road (two DOWNs) | `66:ZR/7000,67.5:UP/2500,68.5:RRIGHT/300,69.5:RRIGHT/300` (a fused arrow), `75:L+RLEFT/1500,77.5:L,81:B` (Recall), `84:L+RDOWN/1500,86.5:L,90:B` (Fuse), `93:L+RDOWN+RRIGHT/1500,95.5:L,99:B` (Autobuild), `102:R/1500` (throw), `106:L+RUP+RRIGHT/1500,108.5:L,112:B` (camera), `115:X,116:Y,117:Y` |

The ability wheel (hold L, pick with the right stick): up Ascend, upper right Camera, right Ultrahand, lower right
Autobuild, down Fuse, lower left amiibo, left Recall, upper left the map's compass. A press through `HOS_INPUT_LIVE`
lands up to 15 s after the line is written in a busy scene.

## Left, and where to look

- **Movies** (fix/movies): the Blood Moon above. Until movies play, a player meets a hang at every Blood Moon; the
  test save's next load from the System menu, and its Lookout Landing slot, are quick repros.
- **Ultrahand grab, move, rotate and attach** with a real target (the pick read back from the GPU): the view and the
  highlight were seen, a grab was not. A slot by loose objects (Lookout Landing's planks, once the Blood Moon plays)
  or `HOS_INPUT_LIVE` steering at the Kakariko stall's goods would do it.
- **Enemies, bomb flowers, ice and shock, the paraglider, swimming, rain, cooking** were not reached: no slot is next
  to them and steering there by script is slow. Lookout Landing's Skyview Tower launches Link into the sky (the
  paraglider) once the Blood Moon no longer hangs.
- **Shadows at noon**: every surface slot was at dusk or night (Kakariko 7 PM, Hyrule Field 6:25 PM, Depths).
- **The software keyboard**: the fix is in code but not reached in a run; it wants a stable with an unregistered horse.
- **d-pad UP in the world** did nothing visible in qa-5 (what it does in TotK was not checked);
  the camera works from the wheel's entry.
- The interval-2 hitch (next-steps.md 1.1) showed only on the Blood Moon's black screen here (30 fps, "interval 2");
  play held interval 1 throughout.

## In other agents' areas

- fix/movies: the Blood Moon movie hang (above), with the qa-7 trace.
- fix/input: nothing found; scripted input and `HOS_INPUT_LIVE` both worked. `nn::hid::GetKeyboardState` and
  `GetMouseStates` are still unimplemented-import stubs in the build (no call logged in these runs).
- fix/hostfeat: `nn::nfp::AttachActivateEvent` and `AttachDeactivateEvent` are still stubs (amiibo; not called here).

## Commits

- `737311db` `nn::swkbd::ShowKeyboard` is a host function (`host/nn_swkbd.c`, the answer's logic in
  `host/swkbd_answer.h` from TotK Recomp's `runtime/swkbd.c`, MIT, notice kept, a paragraph in `host/PROVENANCE.md`),
  and `MakePreset`, `GetRequiredWorkBufferSize`, `GetRequiredStringBufferSize` stay lifted (`build-driver` `hle.rs`
  `KEEP_LIFTED`). Before, all four were the builder's "unimplemented import" stubs (x0 = 0, nothing written): the
  keyboard's config was never filled, its work and string buffers were allocated with 0 bytes, and ShowKeyboard
  reported success with the game's string buffer as it was. TotK calls it in one place, naming a horse at a stable
  (UserName preset, at most 9 characters). The answer: `HOS_SWKBD_ANSWER` (new switch; `<cancel>` cancels), else the
  game's initial text, else "Horse", the disabled keys dropped and cut to the length asked, confirmed at once; one log
  line `swkbd: ShowKeyboard ...`. The ShowKeyboardArg's offsets were checked against TotK's own sdk module
  (`MakePreset` at sdk `0x842dea10` clears 0x518 bytes of config; `SetInitialText` at `0x842df280` writes the length
  at +0x3c4 and the offset at +0x3c0 into the work buffer at +0x518), the same as TotK Recomp's SDK 20.5 layout. The
  build now says `667 HLE, 22 NVN functions routed, 51 OS-facing imports stubbed`. Test: `tests/test_swkbd_answer.py`
  (game-free; both compilers). **Not reached in a run**: no slot is at a stable with an unregistered horse. A text
  window for the player (TotK Recomp's `swkbd_win.c`) is left for later.
