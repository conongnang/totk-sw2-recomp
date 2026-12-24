# Branch fix/vanish18: Link's lower half gone after putting on trousers (issue 18)

The report (2026-12-23, v0.4.2, RX 7900 XTX, Windows 11): "Link's lower half disappeared when I put on trousers. It
corrected itself when I took them off and put them on again later." Written 2026-12-24 from reading the code, the
reporter's log and older runs' logs. **The game was not run and the cause is not found.** The branch adds a log that says
what is left out and whether it ran later; it changes nothing that is drawn.

## The lead: work left out while its pipeline compiles

**It does not explain the trousers, as far as can be read.**

- All 40 left-out lines in the reporter's log are the movie upscale networks and one program run with them, at the start
  of a 1920x1080 movie (0.3 to 4.1 s a compile). They run every video frame and recover. The message stopped at 40, so
  later dispatches could have been hidden; no compute program new in play and no slow compute compile comes after them.
- About 100 of the session's 967 left-out draws and dispatches fall outside the two movies. What they were is not in the
  log. This is what the lead has left.
- The log is 27 minutes of a new game at a 60 fps cap (the 240 fps stretches are the port's own menu). The moment of the
  trousers cannot be told in it.
- The SPIR-V of 90 of the 142 or so compute programs known here was read. Only the movie's write images. The others write
  storage buffers only: particle emitters' streams, and light, exposure and luminance buffers made every frame. None
  skins a mesh, converts a model or bakes a texture. About 49 noted keys have no readable code: not covered.
- A lost dispatch costs particles a step, and those born in it what is set at birth (the next section works one out). That
  is the only once-only loss seen among dispatches, so their 50 ms cap was left as it is.

## Program af003b33804cbdbf, left out in the maintainer's play

`play-profile-play.err` lines 50070-50076 (about present 133,320): six dispatches left out, no movie, a 57.7 ms submit with
53.0 ms in dispatches. It is one of the 90 programs read (its SPIR-V, from main's cache). The names below are read from
the arithmetic; the game gives none. **It steps GPU particles, and it does not write a texture or a model.**

- **Writes**: four storage buffers, 16 bytes a particle. Position (its fourth word, the lifetime, is put back as it was),
  velocity, the last movement, and one light value. No image, no global memory.
- **Reads**: those same buffers, emitter constants, a 3D noise texture, a depth texture with its neighbours (collision),
  a shadow map array, two more textures.
- **Repeated?** It is a step from the old state to the new one, for each particle whose age is within its lifetime, so it
  has to run every frame the emitter lives. The lost steps are not made up: each uses its own frame's time step. One thing
  is done once: at an age of 0.001 or less the light value is set outright, later it moves 5 % a frame towards its target.
- **Six frames lost**: that emitter's particles stand still for about 42 ms at 141 fps, then go on from there, a little
  short of where they would be, as their age still runs. Those born meanwhile start with the light value left in their
  slot, wrong by half after 14 frames and by 5 % after 58 (0.4 s). No missing texture, clothing or model.
- **Not known**: the log has no frame numbers, so six dispatches may be six frames of one emitter or fewer frames of
  several; and it does not say that the program ran afterwards (this branch's lines would). Which effect it was is not
  known either. The particles' birth position is not written here; what writes it was not looked for.

So it is not the cause of the open "textures go missing" item. What the player does feel is the 53 ms hitch.

## Every path that drops work, and whether it recovers

| Path | Recovers |
|---|---|
| Dispatch, pipeline compiling (`vk_draw.cpp` `dispatch`) | Only if the game dispatches it again. The dispatch that starts the build waits 50 ms, later ones do not wait |
| Dispatch, program still translating | Waited for |
| Draw, pipeline compiling (`no_stutter.h` `decide`) | Left out only when a target holds an earlier frame's picture, and not when it writes memory, is read back or is an item's icon |
| **The gap in that rule** | A picture drawn once into a colour target (or array layer) last drawn some frames ago is taken for one a later frame repeats. By reading only: not seen to happen in TotK |
| Mesh fallback's draw | As a dispatch. Not used on the reporter's GPU |
| Compute pipeline or program that failed once (`q.failed`) | Never in that session |
| Graphics pipeline that failed once (entry ready, pipeline null) | Never in that session |
| Masked clear without its pipeline (`clear_pipeline`) | Tried again |
| Copies `vk_xfer.cpp` refuses | Not tried again; each has a warning. The cases were listed, not checked one by one |

Failures count as "skipped" in the statistics. The reporter's log has "(0 skipped)" on every line, 0 failed programs and
no "not made" line, so none of those paths ran in that session. The retry was therefore not added.

## Other explanations

- **Ruled out by the log**: failed programs, pipelines and modules; unbound storage buffers; the mesh fallback; refused
  imports; bindings served from guest memory for want of a mirror.
- **Fades that stop above 63 fps** (TotK Recomp's issues 10 and 37): the port floors them (`totk.fadeFloor`), and the
  play was at 60.
- **A texture over storage render targets took, marked uploaded without an upload** (`texture_touch`, the `owned` block):
  `RX_VK_VERIFY_WRITES=1` runs of 2026-12-23 said "EMPTY TEXTURE" 26 times for 260x260 terrain normal tiles. No "NOT
  UPLOADED" line came with them, so their memory was all zero when first sampled, and a later write is uploaded at the
  next touch. The check does not wait 120 frames as the stale one does, so it can report a tile between its write and its
  next draw. Not shown to be a fault. Compressed textures, which clothes are expected to use, are exempt from that block.
- **Not ruled out: faults fixed on main after v0.4.2.** A texture whose image or view failed stayed the dummy (a8bcb49a1),
  old views and images used after an image was made again (11788a634, faf6ba0e5), a released texture showing the old
  picture (5a276044b), a storage buffer slot not searched (1801f4830). "Right again when put on later" fits a wrong
  texture or binding kept until the next load, but nothing in the log ties the report to one of them.
- **Not ruled out**: vertex or index buffers read before the game's write reached them, the culling readback, occlusion
  counts, and the game's own loading of the model. The log has no line that would show these.

## What changed

`gpu/vk/left_out.h`, wired in `vk_draw.cpp` (`RX_VK_LOG_LEFT_OUT=0`: off):

- `vk: left out: dispatch of <program> at frame N, its pipeline is still compiling: grid ..., writes 3 storage buffers, 0 images`
- `vk: left out: draw into older targets of <program> ... into #id WxH NVN f layer l level v (last drawn at N)`: the gap above.
- `vk: left out: ... runs at frame N: it was left out K times, frames A to B`.
- `vk: left out so far (play|close): ...` with the program census, when it changed: counts, and what has **not run since**.

Each program or pipeline has one pair of lines each time it is left out and then runs. The kinds have separate limits (64 dispatches, 4
networks, 64 draws into older targets, 8 fallback draws), so a movie cannot use up the rest. Draws into targets drawn the
frame before are only counted. A texture's frames are the whole texture's: a layer drawn once beside layers drawn every
frame is counted as an ordinary draw.

Tests: `tests/test_left_out.py` (new; failed before the wiring), `tests/test_draw_side_effects.py` (stand-ins added).

## Run on 2026-12-24: not seen

`hand18-live` (caches as they are) and `v18-cold` (the recipe below, empty caches): PLUS, L four times to the armour page, then the Archaic Warm
Greaves, Soldier's Greaves, Trousers of Awakening, Snowquill Trousers and Charged Trousers put on in turn, a picture each half
second. The legs are there in every one, and in the world after it. With the caches empty, 16 pipelines' draws were left out for a moment between the menu
opening and the first change, and all ran after; at the other four changes nothing was. No dispatch was left out in the menu.
Left out while the save loaded and not drawn since: 61 pipelines, one of them (a5c30c9599dd0225) into a 192x192 target last drawn 9
frames before, the gap in `decide`. Nothing was seen missing for it.

## Run recipe

From main, after merge and build. The shots folder must exist for the live input file. The driver cache folder is new, so
cold, for this run alone (branch-precache.md); delete it afterwards.

```powershell
$r = 'D:\git\totk-sw2-recomp'; $n = 'v18-cold'
New-Item -ItemType Directory -Force "$r\work\shots-$n" | Out-Null
$c = "$env:LOCALAPPDATA\Packages\totkns2e.game\AC\AMD\VkCache-$n"; New-Item -ItemType Directory -Force $c | Out-Null
& "$r\scripts\totk_run.ps1" -Name $n -Profile profile-totk -Pristine -Shots -ShotEvery 60 -Seconds 240 -FastUntil 1250 -Env @{
  HOS_INPUT_SCRIPT = '21:A,23.5:A,25.5:A,27.5:A,29.5:A,75:PLUS'
  HOS_INPUT_LIVE = "$r\work\shots-$n\live.txt"
  AMD_VK_PIPELINE_CACHE_PATH = $c
  RX_VK_PCACHE_LOAD = '0'; RX_VK_NO_PROGRAM_CACHE = '1'; RX_VK_VERIFY_WRITES = '1' }
```

- The desktop app's shell redirects `%LOCALAPPDATA%` (progress.md): give the container's real path there.
- Steer by the newest `vk_*.png`, appending presses to `live.txt`: R to the armour page, the D-pad to a pair of trousers, A,
  A. Shoot, take them off, put them on again, then B and look at Link in the world. The page's place, the trousers' slot
  and whether this save has any are not known. The bug may need several pairs: each new material is a new pipeline.
- Again as `v18-warm` without the last three caches' lines, to compare.
- A run at the reporter's version against main would show whether a fix since then covers it.

In `work\run-v18-cold.err`, `grep "left out"`: a dispatch or a "draw into older targets" near the change of clothes that
is still under "not run since" at the close is the lead come back. Legs gone with none of those lines, and with
`MISSED WRITE`, `STALE TEXTURE` or `NOT UPLOADED` instead, is a memory fault. Legs gone with neither points at the game's
loading or culling. `(N skipped)` above 0 is a failure path.

## Left

- The cause. A log of a session where it happens, with this build, or the run above.
- The gap in `decide`: if a "draw into older targets" line is ever not followed by its "runs" line, have such draws take the
  quick pipeline as an icon's do. Waiting for every old target would hold the first frame after each menu and load.
- Retrying a compute or graphics pipeline that failed once, for a device short of memory: no log shows one yet.
