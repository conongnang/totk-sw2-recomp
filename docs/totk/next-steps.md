# Next steps

What is left to make TotK NS2E play as well as TotK Recomp plays the Switch 1 game, and what to bring from TotK Recomp
and from Longshot. `progress.md` holds the state, the findings and the run recipes; each merged branch's page
(`branch-<name>.md`) has its addresses and leads. Rewritten 2026-12-04, after the parallel rounds of that day.

TotK Recomp is MIT: its code may be copied in, keeping its copyright line (`Copyright (c) 2026 Valiantsin Dzerakh`) and
adding a paragraph to `host/PROVENANCE.md` and a row to `NOTICE.md`. Its 1.4.3 addresses are Switch 1 `main+offset`:
each site is found again in the Switch 2 main (build `6fc84352`, the same engine built by a newer compiler for Armv8.3)
by the code's shape and constants, then added as a `totk.<word>` site (`docs/dev/reference/hooks.md`, "Another game's
build"). `work\branch-tools\host-dis\dis.sh` and `longshot-builder dev disasm` disassemble the laid-out image.

## Done (2026-12-03 and 2026-12-04)

The open world, the Depths and the maps draw right; every shader program translates; keyboard and mouse (the direct
mouse camera), controller layout by letters; audio effects; movies with their sound; saves, quick save and quick load,
play time; the real-time frame step (up to 240 fps at real speed) with the fixes above 60 (climbing, fades, equipment
cooldown, trampolines); ultrawide, 32:9, the output resolution and Render resolution, the HUD and menus laid out for
the screen; sun shadows; HDR10's path; the panic Blood Moon at every load (host memory accounting); RomFS mods with the Switch 2
size table, ExeFS patches; shader and pipeline preparation (the confined game's driver cache, the pipeline tour);
TotK NS2E's own folders, names and logo, nothing sent to Longshot's servers; a GitHub release workflow for
`TotK-NS2E-Setup-<version>-windows-x64.exe`. The user decided: no launcher (the setup program is enough).

## 1. Picture

1. **Shadows' quality** (fix/shadows drew them again, `branch-shadows.md`): cascade sizes and soft shadows not looked
   at; the five-value compare packing (coordinates in Ra, LOD and reference in Rb) is taken from one program, a compare
   with a LOD and offsets not seen; a depth twin is copied whole each time its texture is written.
2. **A temporal upscaler or DLAA for TotK** (`branch-dlss.md`): TotK calls none of NVN's DLSS procs and draws 1440p
   with no motion vectors or temporal pass. Needs the scene found from its pass shapes, motion vectors from camera
   reprojection plus a per-object pass, a jitter site, and Longshot's chain given a TotK entry. Frame generation runs
   on the renderer's colour-only interpolation until then (`branch-realtime2.md`). Multi-day.
3. **Dynamic resolution** (`branch-display.md`): the Switch 2 controller (TotK Recomp's `fixres`) is not found, so the
   game may still step its 3D down; a Render resolution change applies at the next start; some post-process targets
   stay 2560x1440 at a 4K picture.
4. **Quality patch sets** (TotK Recomp's `cascade`, `grass` worth porting; `shadow`'s site not found; `steady`, `fade`
   checked in `branch-display.md`), and the lightning set (more distant bolts above 60: its constant at `0x82e22428`).
5. **The title's 210-270 ms hitch** is texture uploads (373 MB, 179 textures, 138 ms creating textures at first bind,
   `branch-prepare2.md`).
6. **HDR**: an HDR10 picture has not been seen (this PC's display has HDR off); TotK caps its peak at 700 nits (frame
   object +0x212), a site if players want more.

## 2. Play

1. **A controller in a run**: buttons, sticks, rumble, gyro aiming, Ultrahand rotation were reviewed in code only.
2. **Quick load presses blind** (`branch-quicksave.md`): from a dialogue or an open menu its presses land elsewhere;
   TotK Recomp reads the UI panes (`PlayerStatus_00`, `LoadingFade_00`). No on-screen message; the menu shows for
   about 15 s.
3. **The mouse camera's rest** (`branch-camera.md`): Ultrahand's held-object input and shake, the orbit's distance fix,
   direct degrees for the scope, horse, lock-on, climbing, surfing and dialogue cameras; `camera_speed.c`.
4. **The above-60 fixes left** (`branch-realtime2.md`): the charged-spear hit list (not found), climbing to the same
   height at 60 and 120 (not shown), a trampoline (not reached), TotK Recomp's `shutter` set.
5. **Zelda Notes** (`libPorterDll`, loaded with `nn::ro`): `host/totk_porter.c` answers that it is unavailable.
6. **Gameplay not yet reached in a run** (`branch-qa.md`): Ultrahand on a real target, enemies, bomb flowers, ice and
   shock, the paraglider, swimming, rain, cooking, a stable's horse naming (`host/nn_swkbd.c`), a scheduled Blood Moon.
7. The Insert menu closing by itself: after the Xbox / PC default, see whether it still happens (the log names each
   close's cause).

## 3. Release

1. **The first GitHub release**: Actions enabled with `contents: write`, then a tag `v0.1.0` on `public`; check the page
   and the files, and play-test the download (`branch-ci.md`). The release is unsigned.
2. **Version and update channel**: the version line shows Longshot's tag between releases; this fork needs its own tags.
   An opt-in GitHub-releases update check, a checksum-verified download, signing (`branch-rename.md`).
3. **Leftover Longshot words** (`branch-rename.md`): the Discord mod's default text and app id, two help texts naming
   the Longshot Launcher, `Longshot.exe mod ...` in modder messages, `.forgejo/`, the guide screenshots with
   `tests/test_guide_screenshots.py`.
4. **Save import inside the program** instead of `scripts\totk_saves.py`.
5. **NVIDIA**: the preparation's driver cache path (`__GL_SHADER_DISK_CACHE_PATH`) and DLSS's route are unchecked (no
   NVIDIA GPU here).

## 4. Development

- Runs: main's `scripts\totk_run.ps1` (two games at once, early stops, `-FastUntil`), the fast Continue recipe in
  `progress.md`; `scripts\totk_pipeline_tour.ps1` after a big renderer change.
- Checks that fail on this PC for reasons of its own (`progress.md`, "Checks on this PC"): fix what can be fixed
  (`test_parity_gates`' temporary folder, `test_i18n_complete`'s preset names).
- Old pipeline state lists keep code keys from before fix/prepare2's key fix; dropping records the census cannot find
  is possible.
