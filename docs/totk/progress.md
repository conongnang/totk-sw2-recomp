# Progress

The current state of the TotK Switch 2 port, newest first within each part. Update it with every milestone and every
finding a later agent needs.

## Milestones

| # | Milestone | State |
|---|---|---|
| M0 | Fork set up: Longshot `b4d56f52`, toolchain, the stock builder builds from source | done (2026-12-03) |
| M1 | The builder reads TotK's .nup, lays out its image, lifts, compiles and links a game folder | done (2026-12-03): a first build in 3 min 6 s |
| M2 | The game boots: leaves `nnMain`'s start, mounts the RomFS, reaches its first NVN calls | done (2026-12-03): with the jump-table fix it runs 150 s at 60 fps with no fatal (run `m2a`) |
| M3 | First frames presented: the boot logo / title screen drawn | done (2026-12-03): the boot texts, the title screen (Continue, New Game, Options, amiibo, ZELDA NOTES Setting) and, with no save, the opening cutscene and its first gameplay; since fix/textures every file texture draws right (run `v-title`, `v-open`) |
| M4 | Gameplay: a save loads and the world renders | done (2026-12-03; the open world since fix/world, 2026-12-04): Continue loads `slot_05` (Yamiyo Shrine); the other slots load Kakariko, Hyrule Field, Lookout Landing and the Central Hyrule Depths, all drawn right (fix/world runs world-1 to world-4); since fix/shaders every shader program translates (0 failed, 0 skipped draws) |
| M5 | Playable: controller and keyboard input, audio, saves | mostly: the keyboard moves Link and the mouse turns the camera (fix/input, runs input-2 to input-4), a controller's face buttons go by their letters by default (Xbox / PC); TotK's audio effects run (fix/audio); a manual save writes `slot_01` (run `h9`); the memory movies play with their sound and hand control back at their end (fix/movies, runs movies-5, -6, -10); no controller checked in a run |
| M6 | TotK features: unlocked frame rate and resolution, the PC's settings | partly: the real-time frame step (fix/realtime): 119-120 fps at a cap of 120, game speed 1.000 (runs realtime-2, `main-v3-cont`); HDR10 reaches the present (fix/dlss); ultrawide, resolution and the mouse camera at work (fix/display, fix/camera) |

## Now

- **v0.8.1, and main checked on Linux** (2027-01-02): everything since v0.8.0, with issues 40, 41 and 42. On the Linux PC (RX 9070 XT) at `06ede90`: `tests/run_all.py` 1058 passed, 21 skipped; Lookout
  Landing with and without buffer mirrors at 60 fps, 0 skipped draws, the picture right. Uncapped against `fa416ab`, two runs each in turn: 175 -> 185 frames a second on 4 cores, 133 -> 139
  on 2. `malloc_trim`'s new rule ran there once, 27 ms. **Not seen**: a session of 20 minutes, and a window Wayland gives no image back for (minimized in a virtual KWin, the images kept coming).
- **Main has GitHub's 22 commits of 2027-01-01** (issues 40 and 41, the DualSense, Linux; written on the Linux PC), and builds and runs on Windows with them: run
  `resync-0101`, Lookout Landing, 60 fps, 0 skipped draws, the picture right. Not checked here: what those commits changed for a DualSense.
- **Very weak PCs: faster with the same picture** (2027-01-01 and -02, the maintainer's direction: bug fixes and speed for them first, and no graphics lowered by
  Auto or a preset). Five branches, all merged, released in v0.8.1, none of it run on a real weak PC:
  - **Less processor time a frame** ([branch-lowcpu.md](branch-lowcpu.md)): big command recordings handed over in place, a submission cut where the game ends a pass, no needless spins and helper
    threads on few cores.
  - **Slower the longer it is played (issue 42): found and fixed** ([branch-slow42.md](branch-slow42.md)). Every tenth frame put all textures since the start in order, 32 ms on the reporter's
    PC after 20 minutes. Now 0.6 ms here with 14,700 textures, 3.4 before. **Next**: an answer on the issue once the fix is on GitHub, then the reporter's own run.
  - **A full 2 GB card** ([branch-lowvram.md](branch-lowvram.md)): the sun's shadow map stays in video memory, and textures pushed out come back: 165 frames a second where it was 123,
    on this PC's card playing a small one. 3 and 4 GB were enough already at 720p.
  - **Integrated GPUs** ([branch-lowgpu.md](branch-lowgpu.md)): the render thread there too, so Link no longer jumps back and forth on slow frames, 92 to 117 frames a second on 4
    cores. TotK writes its objects' places over while a slow GPU still reads them: those are copied as submitted now. Fragment shaders at 64 lanes on the Steam Deck. **Next**: a run on a real one, Intel first.
  - **Eight small faults** from Longshot's and TotK Recomp's newer fixes ([branch-lowbugs.md](branch-lowbugs.md)), 16:10 screens and a quick save cut off by closing among them.
  - **Everything together against main `081c1f21e`** (Lookout Landing, 1280x720, a minute each, `end2` and `end4`): on 2 cores 118.6 -> 121.4 frames a second, 86.8 -> 94.7 at the slowest 1 %, 29.7 -> 27.8 ms of
    processor time a frame; on 4 cores 149.7 -> 154.8, 114.6 -> 119.2 and 29.1 -> 27.7. Run in motion too, in four places. A fault that only the sum showed was mended: the GPU got its work too late,
    and frames took 7.5 ms in place of 6.4 for seconds on end (branch-lowcpu.md, "The parts were too long").
  - To measure: `scripts/totk_lowend.ps1` (few cores, small memory), `RX_VK_TEST_SLOW_GPU`, `RX_VK_TEST_INTEGRATED`, `RX_VK_TEST_VRAM_REFUSE`. **Left**: the replay thread is the limit at 2 cores, with a flat profile.
- **Longshot and TotK Recomp read again** (2027-01-01, to Longshot `f322a623b` and TotK Recomp `934ff4c1`): [upstream-2027-01-01.md](upstream-2027-01-01.md), ranked, with what
  came of it. Nothing for issues 21 and 33.
- **Issue 41, the Steam Deck at 24 fps with judder: three faults fixed, not yet run on a Deck** (2027-01-01, [branch-deck41.md](branch-deck41.md)). The Render
  resolution did nothing up to 2560x1440, on any card, and the Deck's CPU and GPU took turns. On slow frames Link jumped a step
  back and forth against the camera without the render thread (30 to 48 times in 500 frames, none with it): Auto has it from 2 cores now. **Left**: the
  stamina wheel off for single slow frames; integrated GPUs without mirrors. The game's code is also built with TotK's own profile now, no longer Ocarina of Time's (about 12 %
  less CPU a frame on the game's threads). The renderer's profile is TotK's too, and Draw distance goes down to 70 and 50 %: on two
  cores 98.9 -> 113.2 fps at Lookout Landing, 119.8 with the distances at half. Then shorter spins on Linux and fewer stalls: about 7 % fewer cycles a frame, about
  3 % more frames on two cores. **Next**: the decals' one-draw passes, for a weak GPU; the reporter's log of a build with all of it.
- **The issues of 2026-12-30 and -31, one branch each, all merged on 2026-12-31 and released the same day in v0.8.0**, the last version of the year (each was answered; 34 to 39 are closed, 21 and 33 wait for their reporters' tests):
  - **35, Hero's Path without its line: fixed and seen** ([branch-path35.md](branch-path35.md)). The path is an NVN quad strip, which had no topology and was left out on every card. It is a triangle strip now.
  - **37, the camera names nothing: fixed and seen** ([branch-photo37.md](branch-photo37.md)). The subject's box on the screen, read back from the GPU, was lost every second frame: its texture shares a
    4 KB page with a buffer the CPU writes. Very likely issue 31's second report as well, where "no fault of ours found" was the verdict; not checked with that reporter. The scene to check it: `work\issues-1231\i37\horse.ps1`.
  - **34, mods of the first Switch: done and seen** with the Polish translation ([branch-mods34.md](branch-mods34.md)); the setup options have **Add a mod...**, whose file dialog nobody has clicked through yet.
  - **36, RenoDX's tone map: done, Native's default since v0.8.0** ([branch-hdr36.md](branch-hdr36.md)), checked by numbers, then seen by the maintainer on an LG TV in HDR, who found it better than Vanilla and made it the default (HDR itself stays off). A real HDR10 surface at 4K: Vanilla's brightest 705 nits, RenoDX's 975 at a peak of 1000 (`work\issues-1231\hdr.ps1`).
  - **39, a DualSense's triggers for the bow and the shield: done, off by default** ([branch-haptics39.md](branch-haptics39.md)). The maintainer felt them on a DualSense; its voice coils don't play at all, so it needs Vibration on Basic, where the triggers work too now. The rest of the list: `work\issues-1231\TEST-dualsense.md`.
  - **38, motion from a DSU server: done, off by default** ([branch-dsu38.md](branch-dsu38.md)), tried with a test server alone.
  - **21, the dashes on an RX 7900 XTX: not fixed.** The 32-lane pin is ruled out by the reporter's run. Next, theirs: `RX_VK_NOOPT=1` ([branch-lines21.md](branch-lines21.md)). **33, a lost device at the start:
    cause unknown**, no log yet; a lost device's log now names the last work sent (`vk: last work:`).
- **A Flydigi Apex 6 Pro's own gyroscope, with SDL's driver** (2026-12-31, the maintainer's pad; the rest is in [branch-dsu38.md](branch-dsu38.md)). With Space Station's "Allow third-party apps to take over
  mappings" on, SDL 3.4.20 takes the pad and its gyroscope works in the game, and the pad's XInput side stops. But SDL's driver goes round in a loop there: at each status that says the pad is free it lets go of it
  and takes it again, which makes the pad say so once more. The pad then sent 257 status messages a second and no input at all. SDL mended it on 2026-12-29 (03d2d4224), after 3.4.22, so no release has it.
  With that change and the one for rumble (5bd067cf1) put into 3.4.20, the pad sends 480 to 500 readings a second; the shipped DLL, run between, none. **Shipped since 2026-12-31** (the maintainer's decision): tools.lock's `sdl` for
  Windows is that build, made by `builder/tools/windows-x64/sdl.ps1` with `third_party/sdl2/flydigi.patch`, on GitHub in the pre-release `build-tools`. The patch also knows the ZZZ edition's
  number, 153, which its owner gave in issue 38 and SDL doesn't know (an unknown number gets no gyroscope): not tried on one. The maintainer has tested the regular Apex 6 Pro and the Phantom Blade Zero edition (152): both work. Back to SDL's own DLL with its first release that has the changes. Our own limit on the rumble (`rumble_spaced`) is in either way.
  With the mended DLL the maintainer played with it: at once, no reading lost, but up and down swapped with left and right. That is the pad's firmware: SDL's issue 16596 measured it on this model
  (raising the front reads -Z, a turn to the left -X), and was told on 2026-11-03 that a firmware update mends it. So no axis is changed here: it would be wrong again after the update.
  Two programs that take the pad take it from each other: test runs leave it alone (`totk_run.ps1`).
  The maintainer has also played with a GameSir Cyclone 2, whose gyroscope works in its PlayStation mode (the log: "PS4 Controller", 054c:09cc), and an 8BitDo Ultimate 2, whose gyroscope works in Nintendo mode (057e:2009) and not in Xbox mode (2dc8:310b), as Windows gives an XInput pad none. All on the cable.
- **An Apex 6 on Linux lagged far behind: left to the kernel's driver there** (2027-01-01, not yet run with the pad). Linux uses the system's SDL3, which has none of the repairs above (3.4.22 here; the 3.4 branch has the
  rumble's, not the loop's). In the maintainer's session the one pad was open twice, as "Flydigi Apex 6", whose sensors stalled 11 times, and as "Generic X-Box pad", and the game merges all pads. A system SDL3 up to 3.5.2
  gets its Flydigi driver turned off once a 37d7:2502 is plugged in (`leave_an_apex_6`; `SDL_JOYSTICK_HIDAPI_FLYDIGI=1` keeps it): an Xbox pad, no gyroscope. SDL doesn't read its ignore list for Flydigi's. **Left**: a repaired libSDL3 in the Linux package, for the gyroscope.
- **Touchpad moves the mouse, off by default (Linux)** (2027-01-01, the maintainer's decision). The desktop takes a DualSense's
  touchpad for a mouse; the builder holds it while the game's window is in front (`build_core::pad_touch`). Checked on the cable:
  held from the start, given back as the window lost the front. Not tried: Bluetooth, a DualShock 4.
- **Issue 40, the touchpad opens the map, anywhere on it** (2027-01-01, the maintainer's decision). Its halves were Map and Pause: a click with no finger did nothing, and one right of the middle opened the inventory. Not tried with ApexSenseBridge.
- **Issues come in through forms, and a script reads their logs** (2026-12-30, on GitHub since then; the program's links come with the next release). `.github/ISSUE_TEMPLATE/`
  has four forms (crash, game problem, setup problem, idea), no issue without one, and the log is a file GitHub asks for. The crash window and the Insert menu's
  Bug report open their form filled in (`names.rs`, `bug_report.rs`; `tests/test_issue_forms.py` keeps both sides together): the crash window's
  issue had a line that asked for the report, and 12, 30 and 32 came in without it. The menu's link had Forgejo's field names, which GitHub passes over.
  `scripts/issue_triage.py` (`issue-triage.yml`) puts what the log says into one comment, asks for what is missing under `needs-info`, and labels by card,
  system and kind; `stale.yml` closes what stays `needs-info` for three weeks. GitHub takes the four forms, and a dry run of the script
  on issue 32 there asked for the log, the report and the card. **Not seen yet**: a real issue sent through a form, and what v0.7.1's and older crash windows get, whose link names no form (by GitHub's pages the list of forms: the player picks Crash and pastes). For an older issue: Actions > Issue triage >
  Run workflow, or `python -I scripts/issue_triage.py --issue N --dry-run` here.
- **The Linux release is made: an AppImage and a zip for RecompLauncher** (2026-12-29, v0.7.0, issue 24): [linux-release.md](linux-release.md). The game
  builds, sets up, updates and plays from both files on an RX 9070 XT. Issue 24's reporter plays it through RecompLauncher on
  Bazzite 45 (an RX 5700 XT, older than the cards we list; about 57 fps at 1080p from the Temple of Time toward Thunderhead Isles, 45 with FSR 3.1 at 100 %; closed). Not tried: a Steam Deck, NVIDIA or Intel cards on Linux. `tests/run_all.py` passes there (1041 passed, 21 skipped): the 48 that failed were faults of the checks, not the game's
  ([why](linux-release.md#the-48-checks)). **Next there**: the mouse in the game's own menus.
  **On X11 without libxkbcommon-x11 the setup opened no window** (v0.7.0 and v0.7.1; AppImage's catalog found it): the AppImage carries it now, a missing
  one is named, and the release opens the window before it publishes. Written 2026-12-30 and [not yet run on Linux](linux-release.md#the-catalogs-test-and-x11-without-libxkbcommon-x11).
- **Issue 31's camera report (the Compendium photo's aim off-center): not shown here** (2026-12-29, [branch-issues-0629.md](branch-issues-0629.md)). The detector, the
  ID picture and the photo are centred where measured; the game's own vote can miss a small object dead in the middle. Open: ultrawide photos are squeezed into 16:9.
- **Issue 29, low GPU use at high settings: the main cause found and fixed** (2026-12-29, [branch-issues-0629.md](branch-issues-0629.md)). The fix in
  v0.6.2 (below) was not it. TotK changes small uniform blocks 500 to 800 times a frame in heavy places, and nearly every draw then walked the
  whole list of pending changes on the render thread. They are found by address now (`gpu/vk/ub_index.h`, `RX_VK_UB_INDEX=0`: as before).
  Great Sky Island, flipped every 3 s in one run on an RX 9070 XT: **124.3 to 174.2 fps**, p99 10.1 to 6.7 ms. 151 million lookups compared
  with the old walk in the game, none differed. **The reporter confirms it on an RTX 5090: 50 to
  120 fps in their spot at the highest detail (v0.7.0; closed 2026-12-30).** Their card is at 60 %: the processor is still the limit there.
- **Object motion costs less and misses nothing at the opening jump's ledge** (2026-12-29, after v0.7.0,
  [branch-issues-0629.md](branch-issues-0629.md)). What stands still is known as it is noted, and 8,192 draws have room (4,096 before: 1,082 were left out).
  The upscaler's other work per draw is cut too: no camera copy read back from the card's memory, pushed again or asked for twice a frame. With FSR 3.1 there,
  **76.8 fps in v0.7.0 to 90.0** on an RX 9070 XT (118.6 with no upscaler); the release files of v0.7.0 and v0.7.1, run in turn: 72 and 83. A frame ahead of the GPU does not help there, and its switch has a hole (the same page).
  Next there: recording on several threads, a large change.
- **Issue 24, Linux: fixed and built.** The two files that did not compile, and a third fault behind them: the program did not link
  (`hos_mouse_hand_ns`). Both have a check.
- **Issue 31, a Blood Moon at every tower launch: not reproduced, no cause shown, nothing to fix yet** (2026-12-29,
  [branch-bloodmoon31.md](branch-bloodmoon31.md)). Launches at Lookout Landing with every distance raised have about 150 MB to spare. The log now says
  why each Blood Moon came and which settings were on. Closed 2026-12-30: the reporter can't try it again and sent no log; they were asked for an issue of
  its own for the camera.
- **Issue 30, a crash at the start: cause unknown**, as the issue holds no report. The crash window's link said the report was there when it was
  only on the clipboard. **Issue 32 is one more** (v0.7.1, `hos_fatal` at `longshot-game.exe+0x998ab68`: the game's own stop, whose reason is the log's
  `FATAL:` line), sent without report or log too. Both closed as `needs-info` on 2026-12-30; the script opens them again when the log comes.
- **Issue 21, squares on an RX 7900 XTX**: an RX 9070 XT does not show the fault either ([branch-floor21.md](branch-floor21.md)). **Still there in v0.7.0**
  (2026-12-29, their log and three screenshots, Hebra South Summit Cave): bluish or purplish lines; in v0.6.2 they were whiter and fainter. So the likely fix of v0.6.2
  is not enough. The only open issue. **A suspect since 2026-12-30** ([branch-ground21.md](branch-ground21.md)): every fragment stage is held to 32 lanes, a
  wave of 8x4 pixels, and the dashes are 8x4 and 16x4 pixels where a wave holds two triangles; 97 % of the fragment programs do not need it.
  `RX_VK_FRAGMENT_PIN=lanes` holds only those that do (off by default: nothing changes unless it is set). At the reporter's two places on an RX 9070 XT
  the picture is the same and the GPU no slower with it (4.9 and 4.9 ms, 3.8 and 3.5 ms at 4K). **Next**: the reporter's cave with
  `RX_VK_NO_SUBGROUP_PIN=1`, which v0.7.1 has already: asked of the reporter on the issue 2026-12-30, no answer yet. If the dashes go, they try
  `lanes` in a build that has it, and it becomes the default on RDNA 3; if they stay, the pin is ruled out.
- **Shadows on far mountains flickered while the camera moved: found and fixed** (2026-12-28; the user's report, the first save, plainest with
  the fog cleared; older builds have it too). TotK looks far shadows up at a half-size picture of the scene's distance, which one small
  program (`d1fe98c3afb7b576`) makes of the depth buffer. With the near plane at 0.1 m a step of that depth is 4 m at 2.6 km, where the cliffs
  are: their 11,477 pixels had 318 distances between them, and which one a pixel got changed with every move, and the shadow's edge with it.
  The game's own scene passes also write the distance as such (their eighth target, R32F). The program makes its picture of that one now, where the
  two agree (`gpu/vk/scene_distance.h`, `scene_distance_pass.h`; `RX_VK_SCENE_DISTANCE=0`: as before). And NVN's -1..1 depth range goes to the
  viewport as it is, where the vertex stages converted it and rounded far depths once more (`gpu/vk/depth_range.h`,
  `RX_VK_NATIVE_DEPTH=0`: as before). Rock pixels that blink (brighter, then darker again, by more than 5 of 255), of all rock in a frame, walking
  toward the cliffs at 1080p, fog "Crystal Clear", the first part turned on and off every 12 frames of the same walk, two walks each, 50 frames a cell:

  | | Distance from the depth | From the scene's own |
  |---|---|---|
  | The vertex stages convert the depth range (`fl-dn1`, `-dn2`) | 8.7 and 9.5 % | 1.1 and 1.1 % |
  | The viewport does (`fl-da1`, `-da2`) | 3.5 and 3.1 % | 0.6 and 0.5 % |

  The finished build beside the one before, the same walk at the same time (`fl-fin-new`, `-old`, 38 frames each): 0.5 % against 8.9 %.
  Checked with both parts on, against the build before: Lookout Landing, Hyrule Field at night, the castle, Akkala in the rain, a shrine and FSR 3.1 look
  the same but for the shadows, and the Depths look right; the timed walk (4K, two runs each) gives 111.6 and 114.5 fps, before 114.4 and 115.2. Only an RX 6800 was tried, and no cave.
  To the Depths from a save at Lookout Landing's Skyview Tower: `31:MINUS,33:DOWN,35:LDOWN/300,36:LDOWN/300,37:LDOWN/300,38:LDOWN/150,39:LRIGHT/115,41:A,43:A`
  travels to the Nisoij Lightroot, which that save has lit; the world is up 20 s later.
  Why the console does not show it was not looked into; its fog hides those cliffs more. **How to compare such things**: turn the change on and off within
  one walk. Two walks do not see the same picture, and a first version of the fix that changed the wrong programs looked like a gain that way.
- **Issue 25, movies black with their sound on AMD's RX 6000 and older: fixed and seen** (2026-12-28; [branch-movie25.md](branch-movie25.md)).
  TotK's movie library cleans and enlarges each frame with networks this port leaves out on those cards, and the two of them that write
  a picture had no stand-in. They have one now, a copy and a linear upscale. On the RX 6800 the memory "The Awakening" plays with its picture and
  its colours at a 1920x1080 and a 3840x2160 output (runs `i25-fix1080`, `i25-fix4k`), black before (`i25-1080b`, `i25-4kb`). The earlier runs with a
  picture were on an RX 9070 XT, which runs the networks. Not seen: a movie on an Intel card, which takes the same path.
- **Issue 26, the Unlimited amiibo cheat refused every amiibo: fixed and seen** (2026-12-28; pull request 27, by DB1277). Its place was a check
  of the clock; the one of "used today?" is `0x2019154`, a branch to the scan here where the Switch 1 game branches to the refusal, so it is
  made a branch always taken, not a NOP. The table for Switch 1 cheat files has the place too, and a file with the older place is refused
  (`game/crates/cheat-code`). With a made-up tag, in the game: the old cheat
  refuses the first scan of the day, the new one drops its items at every scan; with the cheat off the second is refused, as it should be.
  **After a change to the cheats or the lift, build with `scripts\totk_build.ps1 -Builder`**: without it an older builder program keeps the old
  places without a word (it did here once).
- **Pull request 28, a chosen NFC tag stays at the reader: merged** (2026-12-28). The rune gives items at every use, no Tap tag between. Added to
  it: the rows' help in 13 languages, another tag taken while the game holds one, and no tag at the reader at a start (the saved choice is a
  place in the list, which a new file shifts). Run in the game with two made-up tags: the first tag gives items, a second one chosen while the
  game waits is taken, Remove tag works, and after a restart the saved tag is there only once Tap tag is pressed (`nfc28-a3`, `nfc28-b3`).
- **Issue 29, dips to 50 fps with the GPU at 25 to 30 % (a 9800X3D and an RTX 5090, 4K DLAA, settings near their maximum): a first cause
  fixed in v0.6.2, not the main one (above)** (2026-12-28). It is not NVIDIA's alone: with an upscaler on (seen with FSR 3.1 at 100 %, its native
  AA), every draw that reads the scene camera's block had the whole block read and hashed byte by byte (2.3 KB, some 3,700 times a frame), to
  find the recording's copy with the frame's jitter in it (`vk_draw.cpp` `uniform_range`). DLSS, DLAA, FSR 4 and XeSS take the same path; none of
  them was run here. The copy now stands while nothing it was read from has changed (`totk_taa.h` `CamCopy`; checked in the game: 7.5 million
  reuses, none differed from the block). Hyrule Field at night, RX 6800, i7-13700, 40 to 70 s of the route, one run each, alone on the PC:

  | Run | Mean fps | 1% low | Render thread in draws, ms a frame |
  |---|---|---|---|
  | 1080p at 100 %, no upscaler (`aa-1080-own`) | 117.3 | 46.2 | 3.36 |
  | FSR 3.1 native AA, before (`aa-1080-fsr`) | 89.6 | 36.5 | 6.61 |
  | FSR 3.1 native AA, after (`final1080-on`) | 103.5 | 46.2 | 4.93 |
  | 4K at 100 %, no upscaler (`aa-4k-own`) | 89.0 | 43.0 | 3.59 |
  | FSR 3.1 native AA, before (`aa-4k-fsr`) | 39.5 | 20.7 | 11.15 |
  | FSR 3.1 native AA, after (`final4k-on`) | 60.3 | 28.6 | 6.17 |

  The GPU's time a frame at 4K fell too, from about 18 to 13 ms (why was not looked into). It is not the limit there yet (13 of 16.6 ms).
  What is left of the difference, by turning one part off at a time: object motion some 0.75 ms (`RX_VK_TOTK_OBJ_MOTION=0`), the reactive mask
  nothing that can be seen, the rest spread thin (sampled: `samp4k-own`, `samp4k-fsr`). A fifth of the copies' uses still read the block again,
  after another block's update. The settings that give the CPU more work, same route, 4K output, no upscaler (`i29-*`; the mean repeats
  within some 2 %, the 1% low does not):

  | Setting | Mean | Against the first |
  |---|---|---|
  | as the test profile has them | 110.8 fps | |
  | Draw distance at its most (`totk_draw_distance=3`) | 99.2 | -10 % |
  | Shadow distance (`totk_shadow_range=400`) | 105.4 | -5 % |
  | Grass distance (`totk_grass_range=200`) | 106.5 | -4 % |
  | the three and Shadow resolution (`totk_shadow_resolution=4`) | 95.2 | -14 % |

  Next: the reporter's word on the next release, and their log if it still dips.
- **Frame drops while walking: two causes found, fixed and measured** (2026-12-27; [branch-atlas.md](branch-atlas.md); the user's
  report: heavy drops on this PC that Longshot and TotK Recomp do not have). RX 6800, i7-13700, 4K 144 Hz, the user's graphics
  settings, main `e811ebe`; a scripted run through Hyrule Field at night (the load list's second entry), 40 to 100 s of it, three
  rounds in turn, each run from the same pipeline cache, `-Exclusive`; agents' compiles and tests ran on the CPU beside them:

  | Runs | 1% low | Frames over 16.7 ms | Over 25 ms | Worst frame |
  |---|---|---|---|---|
  | as it is (`hf-now1` to `3`) | 54.5, 57.0, 54.9 fps | 35, 25, 29 | 3, 2, 5 | 48, 67, 60 ms |
  | the atlas fix off (`hf-notex1` to `3`) | 42.0, 47.8, 45.6 | 115, 60, 78 | 16, 10, 11 | 58, 63, 48 |
  | all of today's frame-time changes off (`hf-old1` to `3`) | 42.3, 47.8, 46.0 | 86, 59, 69 | 13, 9, 10 | 48, 49, 48 |

  "All off" is `RX_VK_TEXELS_PART`, `RX_VK_READ_TEXELS_NO_WAIT`, `RX_VK_TEXELS_NO_WAIT`, `RX_VK_LINK_BUDGET_MS`,
  `RX_VK_PACE_MAIN_WAIT` and `HOS_PCORE` at 0; it is near 0.6.1, not 0.6.1 itself. The mean is 114 to 115 fps against 109 to 113.

  1. **The terrain's roughness atlas (5120x5120 BC4, 17 MB) uploaded whole**, about 30 frames in a row as new ground came: the game
     writes a cell with WriteTexels and the port marked all of the texture. It marks what was written now (`RX_VK_TEXELS_PART=0`: as
     before). And ReadTexels of a texture the GPU never wrote does not wait for the render thread and the GPU
     (`RX_VK_READ_TEXELS_NO_WAIT=0`: as before). This is what the 1% low gained: with it alone off the numbers are those of all off.
  2. **Pipelines linked on the render thread.** New ground brings dozens of new pipelines at once, each linked inside its draw: up to
     76 ms of links in one frame. Now 3 ms a frame at most, the rest by a worker (`RX_VK_LINK_BUDGET_MS`, 0: as before; draws a later
     frame repeats are left out until then, any other waits). Here the most in a frame is 7 ms, not 30 to 32. It takes the single
     long frames away; the 1% low does not show it.

  **What is left, the next step**: one frame at about 63 s of this route takes 48 to 67 ms in every run, fixes or not. Some 63 textures
  (75 MB) come into sight in it, and the render thread makes and uploads all of them at once (26 to 33 ms of draws, 14 of texture
  lookups, 8 to 10 of uploads); a second later 28 to 35 more (31 to 34 MB). Spreading them over frames, or making them on a worker, is not done.
  A third of the other slow frames are pipelines and programs.

  **How to time it**: not on the Akkala Highlands save (the fifth entry). Enemies shoot at Link there, and a hit can leave him looking at
  the sky: 3 of 9 runs left the route, seen in their draws a frame (900, not 3,000), and one of them had given a gain that was not
  real. In Hyrule Field all nine runs' draws agree within 6 % in every 5 s.
- **Longshot and TotK Recomp read again** (2026-12-27, to Longshot `150ebe84b` and TotK Recomp `dfe9f1b6`; every commit has its row in the
  pages). In main, built and run, the picture right in Hyrule Field, Akkala and a shrine, no crash in some 45 runs:

  | Page | What came |
  |---|---|
  | [branch-ls-stalls.md](branch-ls-stalls.md) | WriteTexels without a wait for the GPU; the log names what the game's threads wait for; frame pacing at a held cap |
  | [branch-ls-upscale.md](branch-ls-upscale.md) | FSR 3.1's passes do less work (their time not measured) |
  | [branch-ls-fixes.md](branch-ls-fixes.md) | 14 smaller fixes: cheats of a mod switched off, crash logs without game memory, controllers, Linux |
  | [branch-ls-drawahead.md](branch-ls-drawahead.md) | a helper thread that prepares draws, **on from 6 physical cores** (`RX_VK_DRAW_AHEAD=0`: off): a frame takes 8.58 ms in place of 9.14 in Hyrule Field |
  | [branch-ls-menu.md](branch-ls-menu.md) | the Insert menu: one Controls page, a menu that opens again at once, the wheel over the tabs, search results that open at their row |
  | [branch-tr-host.md](branch-tr-host.md) | the frame's threads on a hybrid CPU's fast cores (`HOS_PCORE`), a save's stuck work copy, two crash guards |
  | [branch-tr-render.md](branch-tr-render.md) | whole-target clears as load ops, a refused recording stops the run |
- **The Insert menu, checked in the game** (2026-12-27, build `1f8ea28`, pictures of each step). The tabs, the one Controls page and a
  control's own page draw and go back right; the menu costs 0.03 to 0.04 ms a frame in the middle, 0.4 to 1.1 ms at the 99th percentile. Two mistakes found
  in the runs and mended: Esc soon after Insert often did nothing (Longshot `150ebe84b` has the same mistake: a Back told on a
  frame that a newer one replaced was lost, `game/crates/ui/src/thread.rs`), and "Right button" ran out of its box.
- **The controller's guide button and the menu**: it is the Controller menu button row's Home, on by default, and SDL's table for XInput
  pads has it. The user has it as missing. One gap found and closed: where the game reads XInput itself (SDL has no pad, or Windows' Xbox mode)
  it asked `XInputGetState`, which never tells of that button. **No press of a real controller has been seen**: none was plugged in.
  The log now says what opened the menu ("menu: opened (the controller's Home button)"), so one press tells.
- **The tests, run whole for the first time since the merges**: 69 failed, nine do now. Most only wanted `g++`, `gcc` or `cc`, which are launchers to the
  portable clang now (`work\portable\gxx`, first in PATH); seven followed code the merges had moved, mended; **eight fail for what
  this fork leaves out** of Longshot (its saves, state lists, guide pictures): `test_dev_ab`, `test_dev_game_tests`,
  `test_guide_screenshots`, `test_no_game_title`, `test_parity_gates`, `test_pipeline_state_sources`, `test_routes`,
  `test_ship_state_list`. `test_walk_key` fails for a new clang warning in its own code. On `21a8422`, before the merges, these nine fail too.
- **Issue 22, mods that add actors: fixed and shown** ([branch-rsdb22.md](branch-rsdb22.md)). The game's RSDB heap was full; it has 4 MiB more. With
  400 added actors the old size crashes as reported, the new one starts with 1,200.
- **Issue 21, squares on floors: not reproduced** ([branch-floor21.md](branch-floor21.md)). The likely cause was shown by a probe alone, not in the
  game on an RX 6800. It needs an RX 7000 card.
- **Models drawn from old memory: found and fixed** (2026-12-25; released in 0.6.1, 0.6.0 does not have it). The user's
  report: after some play a body is not drawn at all (a bokoblin, only its horn there), at random, with "0 skipped" in the log.
  **Cause**: the game decodes a model's meshes with its own code and makes the GPU pool over them afterwards. The lifted code
  marks a store only on a page that already is the GPU's (`host/mark_bitmap.c`), so those bytes were reported to nobody. The
  renderer copies guest memory into VRAM in pieces larger than a pool (4 MB imports, a sparse mirror's 64 KB blocks): where a
  neighbour's pool had the piece copied before, the GPU kept the old bytes, often zeros, until the game wrote the page again.
  Longshot has the same code.
  **Fix**: a page is reported written when it first becomes the GPU's (`hos_gpu_pages_set`; `HOS_POOL_MARK=0`: as before;
  `tests/test_pool_marks_pages.py`).
  **Shown by a new check**, `RX_VK_VERIFY_MIRRORS=1` (`gpu/vk/mirror_audit.h`, `tests/test_mirror_audit.py`): the VRAM copies are
  read back in turn and compared with the game's memory; `STALE MIRROR` lines name the page, the pool, and the draws that
  read it; `=2` puts such a page right after 6 s. The same input, two games side by side, the fix off and on:

  | Run | Fix off | Fix on |
  |---|---|---|
  | `pm1`, 110 s | 22 stale pages | 0 |
  | `pm2`, running about, 120 s | 77 stale pages in 11 pools; draws read 8 of them | 0 |
  | `pm3`, standing and turning, 100 s | 76 stale pages in 3 pools; draws read 54, all of one pool, as vertices and indices | 0 |

  Without the fix no stale page of these came right by itself. All four runs with the fix off and `=2` (`rep1-*`, `rep2-*`) had
  stale pages too (22 to 515); in `rep1-b` draws read a model's meshes from 12, 8 of them all zero in the GPU's copy.
  **Not shown**: the bokoblin itself was not reproduced (which model it hits depends on what lay in the neighbouring memory), and no picture
  shows a body coming back; a texture alone gone is not explained by this. The user's own play with the fix the same day (71,760
  presents, with `-Capture`) showed nothing missing, and the check found 0 stale pages in 90 million looks. `scripts\totk_play.cmd -Capture` has the check on now.
  **No cost** (runs `pace-*`, 1920x1080, a cap of 144, each alone on the GPU, off and on in turn, twice, standing and turning): 143.9 fps
  off, 143.9 and 144.0 on; the render thread's work 4.96 and 5.05 ms a frame off, 4.95 and 4.86 on; no submit over 25 ms
  in play either way. All checks: 983 passed, 55 skipped, 0 failed.
  Seen on the way, harmless: Restart in the Insert menu logs "system/menu faulted ... ran past the 50 ms of CPU", since the
  pipeline cache (525 MB) is saved inside the button's call; the game restarts all the same.
- **A wave of ten branches is merged and run** (2026-12-24; released in 0.6.0, 2026-12-25). Each page says what changed, how it was
  checked and what is left; what the runs showed is here. No run ended by itself or with a fault.
  - **The mouse in the game's own menus** ([branch-menumouse.md](branch-menumouse.md)): pointer, click and wheel on the title, the
    save lists, the inventory, System and Options; the map moves by the mouse. The right entry was hit at 16:9, 21:9 and 32:9.
    The inventory's tabs, and L and R beside them, can be clicked.
  - **Button pictures follow the device in use** ([branch-icons.md](branch-icons.md)), with no restart: seen in the prompt, the
    texts and the four-button picture. The user saw the menus flicker: every change of the pictures dropped all the game's
    glyphs, and a menu with the mouse's buttons makes one as it opens and closes, so all text was gone for two frames, three
    times. Each picture is a glyph of its own now. Frame by frame over 900 presents of menus opening and closing: 214 tiles
    blinked before, none now, and none over 1,200 presents of the inventory opened, two tabs clicked and closed.
  - **Naming a horse** ([branch-typing.md](branch-typing.md)): the text window over the game takes keys, mouse and controller
    (shown by `HOS_SWKBD_SHOW`; the stable itself was not reached).
  - **Object motion for the upscalers and the frame generation, the HUD left out of made frames**
    ([branch-motion.md](branch-motion.md)): on by default, Link sharp in made frames where he was smeared.
  - **Grass distance** moves the grass now, and **Draw distance** is new ([branch-view.md](branch-view.md)): 200 % grass seen
    further out, 150 % scenery run for 9 minutes.
  - **Our own code read for faults** ([branch-ownbugs.md](branch-ownbugs.md)): saves lost while closing, quick save and quick
    load. Saving while the window closes, F5 and F6 were run.
  - **Clear messages when memory runs out** ([branch-steadygpu.md](branch-steadygpu.md); run with `HOS_TEST_ALLOC_REFUSE=Rust`:
    the lines, FATAL, exit 3). `RX_VK_DISCARD_ENDS=1` ends 206 of 433 discards early with the picture right; its gain was not
    measured, so it stays off. AMD's blend probe asked nothing again on this card.
  - **The Insert menu and the guide** say only what TotK has ([branch-rows.md](branch-rows.md)).
  - **The setup** ([branch-setupui.md](branch-setupui.md)) and **the build's speed** ([branch-buildspeed.md](branch-buildspeed.md)):
    a first install by the real setup program, portable, with FSR 4 and shortcuts, took 4 min 56 s from the button to the
    finish window (0.5.2: 7 min 28 s on this PC; the compile 63 s, was 94). Bring a save, Repair, an update in place (25 s),
    Move, Remove and the build's details were run too; the setup's page has the list. The runs found, and this wave fixes,
    that unticking the new "Keep everything in this folder" did nothing, that Move said nothing for minutes, that the
    first guess of the time left was twice too long, and that the lower part of "What's new" stayed white. A real 0.5.2
    install updated in 59 s, its saves byte for byte the same.
  - **FSR 4** ran in the game the setup had built (RX 9070 XT, FSR 4.1.2, its FP8 model; run `fsr4`): sharp standing and
    walking, no fault.
  - **All checks** on the merged code: 980 Python and C++ checks (two failed on this evening's own changes and were fixed),
    `test_lifter.py` (458 s), 4,315 Rust tests, clippy and fmt clean. `main` itself was then built and run for 150 s: the save
    loaded, the inventory opened, two tabs clicked, closed; no fault.
  - **Not tried**: DLSS, XeSS and NVIDIA's frame generation (AMD card), Linux, a real controller, a horse named at a stable, a
    file dropped on the setup. Other screens' tabs and the button prompts take no click. **Off until measured**:
    `RX_VK_DISCARD_ENDS=1`, `RX_VK_LIBS_LATER=1` (could bring the first build to about 3 min by estimate).
- **The first group of upstream fixes is merged and run** (2026-12-24, main at `282d7cfb0`, released in 0.5.2; pages
  [branch-port-gpu.md](branch-port-gpu.md), [branch-port-saves.md](branch-port-saves.md),
  [branch-port-pace.md](branch-port-pace.md), [branch-port-menu.md](branch-port-menu.md),
  [branch-port-lifter.md](branch-port-lifter.md)). All checks: 967 passed, 55 skipped, 1 failed (`test_switch_table`, a
  missing row for `HOS_SAVE_BACKUPS`; added, passes alone). Seen in the game:
  - **Saves** (`port-saves`): a backup about 0.2 s after each save, the newest three kept, the newest the same as the save
    byte for byte; F6 refused while the quick save is read, working again after the load; the window closed soon after a
    save left that save's backup whole.
  - **Fast-forward** (`port-ff200`, `port-ff400`, `port-ff400c30`): 200 % at a cap of 120 ran at speed 2.000 (119 fps), 400 %
    at 72 at 4.000, 400 % at 30 at 2.000 (its step is 1/15 s at most); 1.000 again when let go. Use a cap under the display's
    rate: over it V-Sync Auto takes FIFO, and the background window then ran at 8 fps.
  - **The Insert menu** (`port-menu2` to `port-menu5`, `HOS_HEADLESS=1` with `RX_VK_SHOT_MENU=1` for pictures): all eight tabs
    and the Mods tab drawn, no fault, no slowdown. Cheats switched off there got its entry in `profile.json` and was not
    started at the next start.
  - **The renderer**: no lost device and no fault of its own in these runs; the movie upscale is prewarmed.
  - **Not seen in any run here**: a cap paced by the display's own rate (this PC's screen was at a whole 120 Hz), the lost-GPU
    and stale-texture faults, a save that fails half way, FSR 4 (no library), key taps from a real keyboard, Tap tag (no tag
    files), the four completed jump tables, Linux.
- **This PC's memory held wrong bytes** (2026-12-24). At 12:37 two starts ended with `romfs_index_bad: ... is damaged`. The
  file on the disk was right; Windows' cached copy had one wrong byte, and so had `longshot-game.exe` (1) and `image.bin`
  (3): five single bytes, each at +0x1c of its 64 bytes, their neighbours right. At 13:19 three starts crashed alike
  (`BootupBackgroundWorkThread`, a write to guest 0x20); the same start ran at 60 fps once Windows had dropped its cached
  copy of the .nup, so a wrong byte there is the likely cause (inferred: that byte was not seen). Every start after that
  was good, with the same program. A memory test of 1.7 TB, and 4 GB of known data held and read back 117 times while the
  games ran, found no change; Windows' crash of 2026-12-08 was 0x12B, a corrupted page. **The cause is not known**: the memory
  (6000, no error correction) or a stray write by a device or driver. Nothing wrong was found on the disk.
  `sh work/memcheck/preflight.sh` compares the build and the .nup's start-up files with the disk and makes Windows load
  them afresh: run it before a run, and after a failure that makes no sense.
- **Three reports after 0.5.1: fixed and run, released in 0.5.2** (2026-12-24; test save slots used: 3
  Kakariko, 4 Hyrule Field, 6 Whistling Hill Cave, Continue Lookout Landing):
  - **19, the filter off at a field of view of 120**: the game leaves its FXAA draw out of such frames, the only place a preset was
    drawn. The bloom's composite is the picture then, and has the preset before the next draw on it
    ([branch-filters19.md](branch-filters19.md)). Runs `flt120b` (120 %: colour strength about 54 all through, 35 before) and
    `flt100b` (100 %: about 50 as before, once a frame).
  - **19, Cross at the right and Circle at the bottom**: the four-button picture moved only when all four buttons were as on an
    Xbox pad. Each button goes to the side it is bound to now, in any order, with
    [SavageWindRecomp](https://github.com/Revivedx/SavageWindRecomp) as the reference ([branch-prompts19.md](branch-prompts19.md)).
    With PlayStation 5 icons the Grab prompt shows Cross at the bottom, Circle at the right, Square at the left and Triangle at
    the top in each of six arrangements: the Switch's, A/B swapped, X/Y swapped, both, A at the left, GameCube's (runs
    `swab-grab2`, `swab-grab3`, `face-xy2`, `face-both`, `face-left`, `face-gc2`).
    New on the Controls page: **A and B** and **X and Y**, each Keep or Swap; seen in the menu (`swab-menu3`: both changed there
    and saved). The buttons change at once, the game's pictures of them at the next start.
  - **20, FSR shakes standing still**: outside places with a depth prepass (Lookout Landing has one, where all earlier runs were)
    FSR took the deferred lighting's own depth for the scene's. Fixed: in Hyrule Field the picture's shift a frame went from 0.11 to
    0.006 px across ([branch-taa2.md](branch-taa2.md), runs `fhtr`, `nfield`, `nkak`, `ncave`, `nwalk`). **The ghost image the report
    names was not seen here**, with the old code or the new; the wrong depth is its likely cause.
  - All checks: 968 passed, 0 failed, 55 skipped. Not run: a real controller, FSR 4, DLSS.
  - Run notes: `LONGSHOT_SET` of a layout or a pad row does not bind buttons; put `layout_preset` and `pad_a`.. in the profile's
    `settings/settings.toml`. A folder built before needs `totk_build.ps1 -Builder` for the new `totk.bin` (version 3).
    Two runs at once with different controls write the same `cache/prompts/`, and one falls back to the game's own icons
    (`could not be written`, `face-gc`): run those one after another.
- **Issues 18 and 19: fixes built and run, released in 0.5.1** (2026-12-24, main after `31681aed9`; pages
  [branch-hand18.md](branch-hand18.md), [branch-vanish18.md](branch-vanish18.md), [branch-fov19.md](branch-fov19.md),
  [branch-prompts19.md](branch-prompts19.md), [branch-filters19.md](branch-filters19.md)).
  **Ultrahand does nothing (18)**: AMD's driver 26.12.1. Its LLPC compiler drops the fragment shader's output 1 when colour slot 0 is
  empty, so the object-ID picture stays blank and Ultrahand, Fuse, Ascend and Recall find no target. An empty slot gets a dummy
  attachment on that compiler now (`gpu/vk/null_attach.h`, `RX_VK_NULL_ATTACH`; TotK Recomp's fix). Run in the reporter's own shrine
  (`work\profile-ukouh`, runs `hand18-60`, `-off`, `-live`): a board turns green, is grabbed and lifted; the picture is the same with it
  off, and it costs nothing seen (GPU idle 4.24 and 4.28 ms a frame at 120 fps with it, 4.27 and 4.26 without). **Not proven on
  26.12.1**: this PC has 26.11.2, where Ultrahand worked before too. Without the fix: driver 26.11.2 and an empty
  `%LOCALAPPDATA%\AMD\VkCache`.
  **Trousers that make Link's legs vanish (18)**: **no cause found, not seen here**: five pairs put on in turn,
  the Archaic Warm Greaves among them, with the caches as they are (`hand18-live`) and with every shader, pipeline and driver cache empty
  (`v18-cold`): the legs are there each time. `vk: left out: ...` lines (new) in the reporter's next log are the lead. With the caches
  empty, 61 pipelines' draws were left out while the save loaded and not drawn since, one of them into a 192x192 target of an earlier
  frame (a5c30c9599dd0225): nothing was seen missing.
  **The reporter says both are fixed in 0.5.1** (2026-12-24, issue 18): Ultrahand (their driver was 26.12.1; whether they kept it they did not say) and the
  trousers, whose cause is still not known.
  **Field of view (19)**: its script threw at the start on a missing function. Now 100, 130, 140 and 150 % widen the picture as they say.
  **Button prompts (19)**: made from TotK's own font, images and messages. Xbox, PlayStation 4 and 5, keyboard and Switch
  seen in the save list, the inventory, the map and the action prompt, Xbox in 21:9 too. Not seen: a real controller. A layout
  preset set by `LONGSHOT_SET` does not bind its buttons, so the runs showed the Switch's order: the icons follow what is bound.
  **Filters (19)**: ReShade's presets were recorded only in Ocarina of Time's upscale. Depth View, Vivid and HDR Vibrance are drawn on the
  3D picture before the HUD, and the pause menu is not filtered twice; CRT and Colour vision work; Depth View with FSR 3.1 and
  2x frame generation too. Not run: Native HDR.
  **Tests**: `run_all.py` 962 passed, 55 skipped, 1 failed (`test_lifter`: one line's formatting, mended since).
  **The runs follow the screen's shape**: on a display that is not 16:9, set `system/graphics:ultrawide=0` (the game's 16:9) for
  runs to compare.
- **What TotK Recomp and Longshot have that this fork lacks**: [upstream-2026-12-24.md](upstream-2026-12-24.md), ranked, none taken yet
  but the dummy attachment.
- **The code read through by twelve reviewers, about 45 fixes, built and run, released in 0.5.1** (2026-12-23, after 0.5.0, main
  `0baf76180` and on; the commit messages say what each was). Found by reading, then checked the same evening:
  **Build**: whole, 587 s; 23,979 shader programs prepared, 0 failed; no pipeline not made. **Tests**: `run_all.py` 955 passed,
  55 skipped, 2 failed, both pass now: `test_vk_desc_span_fast` (its touch callback was out of date) and `test_lifter`
  (formatting; modtool's fps counter time budget, missed beside the build and passed on a quiet PC; then a flaky test of
  the menu's declarations, 8 failures in 100 runs, older than the review: the loader's tests moved the themes' generation
  beside it. The settings tests take the themes' lock now: 300 runs, 0 failures).
  **Game**, 60 fps cap: the tour's seven legs, a Depths run, the inventory and frame generation at 2x with FSR 3.1: no crash, no
  failed program, no skipped draw, pictures right; 60 fps in play (lowest reading 57.9); 28 to 57 only while the title or a save loads.
  Mean colours within 5 of 255 of 0.5.0's in nine pictures of three legs.
  **Not checked**: the missing textures (never seen in a run, before or after, so not shown fixed); a long play (the long
  walk, `rev-roam`, got stuck at a wall); whether the freed memory give-back ever ran (nothing logs it); FSR 4 and XeSS
  (no runtime in this build); the hidden menu rows by eye; NFC, rumble, quick load, a Commit after a killed run.
  **Not bugs**: fused weapons' icons are blank for up to about 3 s the first time the inventory opens (0.5.0 too), there at once
  after; the orange shield in the old save's Depths slot is a fused one. The tour's slot numbers are off by one with the
  Lookout Landing save (its depths leg loads Hyrule Field): for the Depths use the save before it.
  **Could be the missing textures** (none shown to be it): a view handed out of an image just made again; a texture rewritten through a
  storage image never read again; a failed upload over a cleared texture not retried; a failed image or view kept as the
  dummy until some texture went (now tried again after 1 to 256 frames); a sampler slot's version behind its generation.
  **Look at first, the riskiest**: freed memory over 4 GB given back to Windows (`host/hos_mem.c` `discard_pages`;
  `test_host_free_marks`, `test_region_free_unmaps`, `test_vcore_region_free`); a rewritten storage image read from guest memory again
  (garbage in the sky or terrain would be this); ten changes to the shader lowering and constant folding
  (`test_lower_iadd3_signs.py` and the other `test_lower_*`).
  **Others a player would see**: frame generation made no frames, and FSR 4 and XeSS never drew in SDR; a save's Commit refused for good
  after a killed run; quick load finds `slot.old`; NFC taps; rumble in the background pause; Auto tunes Render resolution
  once a run; the ray tracing rows and sixteen other rows that do nothing in TotK are hidden (`hideWhen = "game.totk"`).
  **Suspected, not changed**: (1) a pipeline, compute program, shader module or translation that fails once is skipped
  for the session (`graphics_pipeline`, `dispatch`'s `q.failed`, `vk_progcache.cpp`, `vk_shader.cpp`; `clear_pipeline` has the retry
  to copy): the user's play log of 2026-12-23 has none of its lines ("not made", "not translated"); (2) occlusion counts
  written after their fence (`vk_replay.cpp`, about 1040), the best lead for the crash while a save loads: try
  `RX_VK_OCC_DRY`; (3) write-backs into memory used again; (4) stores with no buffer bound are dropped without
  `RX_VK_FOLLOW_STORES=1`; (5) indexed indirect draws bind 4 bytes of the index buffer; (6) thread-local blocks never
  freed, `GpuWriteHistory` never pruned; (7) two games share one `totk_heap` temp file; (8) the compiled objects in the build
  cache are not checked by hash (the Rust libraries now are).
  **Half finished**: ray tracing in TotK, Sharpness, mods' effects and ReShade before the HUD, per-object motion, FSR 3.1's own frame
  generation (falls back to the built-in maker), text entry (horse names), texture packs for `.txtg`, AINB versions but 0x408, MSBT with ATR1,
  the release of unused programs, `from-source` and self-update (still Longshot's).
  **Not read, or in part**: most of `vk_rt_*`, the sandbox and `host/posix`, `net_engine.c`, `control.c`, the bntx and bfres
  parsers, modtool's install and network code, `vk_fsr3fi.cpp`, `emit_spirv_mesh`, the texture pack part of `vk_texture.cpp`,
  `texdecode/astc.cpp`, `gpu/vk/shaders`, the mods' script crates, Longshot's developer scripts.
- **0.5.0's changes checked on Windows** (2026-12-23, main 6cdf5920f, RX 9070 XT, 2560x1440, two games at once): the
  build 2 min 32 s with its 98 code cheats. `tests/run_all.py`: 952 passed, 1 failed (`test_drawn_page_map`: its fixture had no
  `drawn_cpu_note`; fixed after it, and it passes), 55 skipped. Six of the tour's seven legs (`w050-*`): 60 fps, no fatal. Right in the
  game: Clear fog's Crystal Clear, Moon jump and Infinite health, cut grass flying (`grass3`), the Depths ground after the surface
  (`surfdepths2`, 0 refused bindings), a memory at a cap of 144 held at 30 fps for its 110 s (`mem144`).
  Not checked: the Cheats tab drawn in the menu, the other cheats, the Blood Moon scene, #17's place.
  The tour's comments name the older save's slots: in the present test save slot 3 is Kakariko, 4 Hyrule Field, 5 the tower, 6
  Whistling Hill Cave, and none is in the Depths (`work\saves\totk-current-before-lookout-2026-12-04` has it as the last).
- **OPEN, perhaps fixed by the first entry of this list: textures go missing and things stop being drawn after some play**
  (told by the user 2026-12-23; at random, not reproduced). Nine runs with the user's settings (2.5 to 7 minutes: about Lookout Landing, and across Hyrule Field)
  show nothing missing in the shots looked at. **One fault found by reading and fixed**: the descriptor memo kept the old image's view of
  a texture whose image was made again while a draw looked at it (`tex_desc_touch_slow`; `tests/test_tex_desc_memo.py`).
  No run made an image again that way ("made BC3 again" stays 0), so it is not shown to be what the user sees.
  **Not the cause as far as tried**: VRAM compaction (`RX_VK_COMPACT_MB=1`: dozens of compactions in a run, no lookup
  mismatch in 165 million, the Vulkan validation layer silent on views, images freed and descriptors); a write the renderer
  was not told of (`RX_VK_VERIFY_WRITES=1`: only on pages where no texture is, origin not looked for); the pipeline and
  buffer lookups' checks (0 mismatches). The BC5 images validation names are known: the driver refuses STORAGE and makes them.
  **Next**: the user plays with `scripts\totk_play.cmd -Capture`. When something is gone: F9 (the frame, in
  `work\user\captures`), F8 (views resolved again), F8 again (textures uploaded again). Back after the first: a stale view;
  after the second: a stale or empty image; after neither: not a texture, look at the dumped frame's draws and buffers. The log is
  `work\play-<profile>.err`, the five before it `.1.err` to `.5.err`.
- **A crash at a start, once** (2026-12-23, run `roam-chk1`, 4 s in, another game running beside it): thread `MainThread`, a
  read of guest 0xa0 (a null object), guest lr 804d4914. Not looked into; the record is
  `work\game\diagnostics\bug-reports\pending\crash-20261223T113445Z.txt`. The same day a Rust library in the build's cache was
  found with 13 separate bytes turned to 0, and was right when built again. A memory test (14 GB, one minute) and a copy
  test on all cores found no error, so the PC's memory is a suspicion only.
- **OPEN: a crash while a save loads, once** (2026-12-23, run `w050-tower`, slot 4, 48 s in, no cheat on, another game loading
  beside it): thread `Resource Control`, access violation in `f_80367180` at guest 8036786c. It lets go of the last reference to a
  resource unit whose manager (`[unit+0x20]`) has no valid vtable any more, so the unit was freed or written over; by what is
  not known. **Not seen again**: 124 loads of 0.5.0 (28 single; 8 runs of 6 loads, two games at once; 8 more with each game
  held to 8 CPU threads) and 106 of 0.4.2, the same ways. So one crash in about 130 loads, and 0.4.2 is not cleared: at that rate 106
  loads show nothing about 4 times in 10. Read and found right: the host's mutexes (`nn_os_sync.c`), the lifted code at the
  crash, `dmb` (a full fence). The write-backs just before it went to other addresses than the objects known from its report.
  The shader cache was full in that run too. **Next time**: a crash's report on Windows now also has the host's registers and
  the guest memory they point to; at this place rdi is the handle (x20), r8 the unit (x21), r15 its manager (x27).

- **Cut grass flies off again** (2026-12-22; [branch-grasscut.md](branch-grasscut.md)): the grass cut maps, near and
  far, go into their memory after every frame, where the game reads whether a swing met grass. A scan found no other sure case (`RX_VK_LOG_DRAWN_CPU=1`). Not checked: the sound, fire, Windows.
- **A Cheats tab in the Insert (F1) menu, and cheat files that change code** (2026-12-22; [branch-cheats.md](branch-cheats.md)):
  46 rows, kept between starts, one adjustable row for each value (damage, dash, glider, moon jump, item count, time speed).
  The build compiles code cheats in behind flags the menu switches at once. A mod's Atmosphere cheat file works too, one made
  for 1.4.3 on the Switch 1 included: its addresses are brought over. About a dozen checked in the game, the rest not one by one.
  Clear fog (Graphics tab, after Sharpness) has three presets after TotK Clarity Patcher's, stronger, applied live where the game reads its palettes.
  Immune to gloom no longer leaves the hearts in the middle of the picture (2026-12-23).
  The memories and the Blood Moon scene play at their own speed under any cap (2026-12-23, #13 below).
  Two copies started from one game folder in the same instant can hang the second at its start: both write
  `cache/totk-heap`'s HeapDef, and the one that fails runs with the game's own heap sizes, too small at 4K
  (`HOS_TOTK_HEAP=0` hangs the same way). Start test runs a second apart.
- **The Depths ground black after a play on the surface, fixed** (2026-12-22; [branch-depthground.md](branch-depthground.md)):
  the terrain's bare vertex pointer had another argument read as its size, 259 MB, and was bound to nothing where its memory
  pool was smaller. The range now ends with its pool. In v0.4.1 too. Not checked: Windows, a long play by hand.
- **fix/ports: Longshot's and TotK Recomp's newer fixes, and faster game code** (2026-12-22;
  [branch-ports.md](branch-ports.md)). From Longshot (`f11da3bc8`..`6b341c9f`, by hand; a full merge has 222 conflicts):
  the recording read while it is freed ("corrupt recording at submit"), each submission's own binds, less memory pressure
  on AMD, and its lifter: 11 to 16 % less CPU time a frame in the opening, the program 549 to 386 MB. From TotK Recomp:
  whole item icons, caps on 59.94 Hz displays, one horse spur chime. **A hook now names every x19-x28 / v8-v15 register it
  reads in `args`**, or it reads a stale value. Checked on Windows for v0.4.2: the tour's seven legs, 120 fps, a player's build.
- **#17: "indirect jump to an address with no function at 0x803ab248"** in `MeshCodecDecompresionThread` (2026-12-23).
  The game's zstd copies through a local routine that ends in `br x19`, x19 one of two returns (`adr`: 803ab14c, 803ab248).
  Discovery read the instructions before the BR straight down and took the one `adr` it met as the only target, though a
  branch comes into the middle with the other (`builder/crates/cfg/src/table.rs`, `br_constant`). Now every `adr` of the
  register in the function is a target too, as for the other two exits. Of the game's 3,228 recovered jumps that one alone changed; the
  compiled function tests for 803ab248 at three exits, before at two. Test:
  `a_return_in_a_register_goes_to_every_place_it_was_set_to`. **The crash itself was not reproduced**: the unfixed build ran at
  eight spots round x 1317, z 2460 in the Depths (62 s each) without it. The exit needs a match over the end of the older buffer, its
  first part under 8 bytes, copied to a lower address: it depends on the data and on where the buffers lie.
  To start a run anywhere: Link's place is 3 floats at 0x533dc of a save copy's `progress.sav` (x, height, z; the
  Depths at height -400).
- **GitHub issues and PR 16** (2026-12-21). **PR 16** (@azeem51, `scripts/build_linux.sh`) merged: it built the game on a
  third PC (Ubuntu 24.04 container, 32 threads, RX 9070 XT) in 2 min once the downloads were there. With that container's Mesa
  25.2.8 the GPU was lost 41 s into the start (`VK_ERROR_DEVICE_LOST`, "guilty of a hard recovery"); with Mesa 26.3.2
  the opening ran to the first gameplay (runs hopen1, 150 s; hopen240, 120 s). The hang itself is not explained.
  **#14** (a first build stopped at the work folder's exefs with Windows' error 4395): the builder now removes a tree the
  standard library refuses for a reparse point by its paths, links not followed (`build_tools::remove::remove_dir_all`);
  the cause is read from Rust's source, not reproduced. **#15**: the release carries
  `TotK-NS2E-<v>-windows-x64-recomplauncher.zip` from v0.4.1 on.
  **#10**: `portable.txt` beside the program keeps the cache and the shader caches in its folder
  (`build_core::portable::standalone`); unit tests only, no moved folder played. **#13** (the first cutscene at about 5x
  speed): reproduced with a memory and fixed (2026-12-23). The game holds itself at 30 fps for such a scene (its
  present-interval controller's +0x58 byte set, interval 2) and goes a picture or a 1/30 s a frame; the real-time step's
  pacing ignored that, so memory 1 took about 22 s for its 110 at a cap of 144. While the game holds its rate, `host/nn_vi.c`
  (`totk_held_interval`, `held_period`) shows its frames no faster. At a cap of 144: memory 1 plays the same pictures at
  the same seconds as at a cap of 30, the Blood Moon scene takes about 16 s, and play is back at the cap after each. Not
  checked: the reporter's own scene (the opening kept its times at 60 and 240 before this), the sound by ear.
  **#12** (the driver fails at the start, RTX 4080, 621.40): needs its log.
- **v0.4.0: TotK Recomp's fixes, batches 2-8, merged** (2026-12-10; the gap list and every row's state:
  [recomp-audit.md](recomp-audit.md)). Each line's page: [branch-batch2.md](branch-batch2.md) (the command memory a
  call reports, the charged-spear hit list `totk.hitListEmpty`, the `RX_VK_CENSUS=1` counts: dual-source blending and
  alpha test not reached), [branch-renderstate.md](branch-renderstate.md) (depth read as data sampled nearest, lines at
  the game's width; points still 1 px), [branch-gameplay60.md](branch-gameplay60.md) (`totk.shutterSpeed`,
  `totk.orbitState`), [branch-quality.md](branch-quality.md) (Steady detail, Fixed upscaler exposure; grass at 200 %
  and CJK fonts need nothing), [branch-perf.md](branch-perf.md) (native zstd, the memory headroom thread),
  [branch-cameras.md](branch-cameras.md) (46 camera sites, the free camera), [branch-taa2.md](branch-taa2.md) (the
  engine before the particles, the reactive mask, the early depth), [branch-setupprep.md](branch-setupprep.md) (the
  setup fills the driver cache the unsandboxed game reads and leaves the marker: no pipeline build at the first start;
  a fresh list of 8,634 pipelines). Integrated on `fix/release040`: the pipeline notes' format raised to 2 (NvnState
  grew), `switches.def` rows for every new switch, the fixtures the merges broke. Checks on the merged build: run v1
  (FSR 3.1) and v2 (default), 175 s each, 60 fps, no fatal; a simulated fresh install (`playerR`, setup 486 s): start-up
  screen 1.2 s, no first-start warm, 48 of 48 driver samples, 39 pipelines compiled in a 200 s walk. **Hand checks
  left** (each page lists its own): Zora's Domain, a charged spear at 120 fps, Tenbez Shrine at 120, the orbit after
  aiming in open ground, the horse/lock-on/climbing/dialogue cameras, water flicker by a pond, NVIDIA's driver cache.
  **Still open**: per-object motion for TAA (R038), point size (needs a program variant), demote vs terminate, spin
  waits, the save commit, host-visible memory blocks, FSR 4 and XeSS refusing TotK's input in SDR.
- **main checked after the three picture merges, 2026-12-07** (4K windowed, the test save at Lookout Landing, two
  runs at once, RX 9070 XT). Defaults (run pic-a): the scene 3840x2160, the dynamic resolution held, the sun shadow map
  2048, 58.8-60 fps, GPU 9.7-10 ms a frame, no fatal. AMD FSR 3.1 (`RX_VK_FSR=1`) ran at **20-22 fps** at 4K and at
  2560x1440 alike (runs pic-b, pic-b1440), the GPU idle 32-37 ms a frame between a dozen recordings; with
  `RX_VK_TOTK_JITTER=0` 60 fps. The cause: the camera jitter made a copy of the camera block in the stream for every
  draw that read it, filling the streams. Fixed: one jittered copy a recording for each block, contents and jitter
  (vk_draw.cpp uniform_range, `RecordingRes::totk_cam`; test_totk_taa). After it: FSR 3.1 at 2560x1440 60.0 fps, GPU
  5.6 ms (pic-b1440v2); stage 3 (`RX_VK_TOTK_UPSCALE=1`, `HOS_TOTK_SCENE_PCT=67`) at 4K, 2576x1448 -> 3840x2160 every
  frame, 58.5 fps, GPU 7.8 ms, no artifacts seen, softer than native 4K (pic-c4kv2; `work/cmp-main/native-vs-stage3.png`). Stage 3 stays opt-in. The dump's wrong byte (above) read right again an hour later, the file unchanged: an
  intermittent fault of the F: SSD or the memory, not found.
- **Temporal AA for TotK, stages 1-2 of 4: merged** (fix/taa, 2026-12-07; [branch-taa.md](branch-taa.md)). The
  scene is the B10G11R11 light target with D32F depth, the camera the vertex stage's uniform binding 1 (the sead
  layout: view-projection 0x30, projection 0x70, size 0x120). With an engine in the Upscaler row (AMD FSR 3.1 here;
  `RX_VK_FSR=1`) it runs on linear light before the bloom's first pass `34bbf35340e7eb23`, camera-only motion, the
  jitter put into the GPU's copies of the camera block (no game site): smooth stair and awning edges, the HUD untouched,
  5.7 -> 6.9 ms GPU at 2560x1440 (RX 9070 XT), 60 fps held. Off with "Game's own" (the default) or
  `RX_VK_TOTK_TAA=0`. Stage 3 (upscaling at the FXAA scale draw `3970ec707e5e4bec`, `RX_VK_TOTK_UPSCALE=1`) is written
  and compiles but was never run; stage 4 (moving objects' motion) not done. **Not built on main yet: the dump on F:
  now reads one byte wrong** (the main NSO's offset 11,374,429, 0x60 read as 0x00, from disk and cache alike, the
  same builder that read it right at 18:50), so no build can be made until it is restored.
- **The 3D at 4K and the dynamic resolution held: merged** (fix/dynres, 2026-12-07;
  [branch-dynres.md](branch-dynres.md)). TotK's renderer (`f_806db348`) drew the scene at the smaller of the picture and
  a scene buffer that is 2560x1440 at any picture, so at 4K every G-buffer, light and tonemap pass was 2560x1440 and the
  FXAA draw (`3970ec707e5e4bec`) stretched it 1.5 times: the soft, stepped edges, and branch-display's "targets still
  2560x1440". The site `totk.sceneLimit` raises that limit to the Render resolution's share (`HOS_TOTK_SCENE_LIMIT=0`
  off): at 4K and 100 % every scene pass is 3840x2160, edges thin and smooth, 132 -> 118 fps uncapped (60 cap held) on
  the RX 9070 XT. The dynamic resolution controller (`f_806d8580`, 1.4.3's `main+0x584300`, matched against the 1.4.3
  main) is held at 1.0 by `totk.dynresScale` (TotK Recomp's `fixres`; `HOS_TOTK_FIXRES=0` off); at Lookout it stayed at
  100 % anyway and stepped only during loads. Left: the Render resolution live (the texture heap is sized at the start),
  above 100 % (the game takes the smaller of scene and picture), heavier places (Hyrule Field, the Depths, battles).
- **Shadows and TotK Recomp's quality sets: merged** (fix/shadowq, 2026-12-07; [branch-shadowq.md](branch-shadowq.md)).
  The sun shadow controller (`f_80948d88`) resized its four cascades between 512 and 2048 every few frames, so thin
  shadows crawled: Graphics > Detail's **Shadow resolution** holds it (Game's, 1024, 1536, **2048** the default, 3072;
  +0.3 ms at 2048, +0.8 ms at 3072 at Lookout, RX 9070 XT). **Shadow distance** (50-400 %) and **Grass distance**
  (100-400 %, the grass heap grown with it) default to the game's; the lightning chances keep 60 fps' rates above 60
  (`HOS_TOTK_LIGHTNING=0` off). Twelve sites, TotK's build only. The five-value TEX lowering now keeps the coordinates
  in Ra for every list with bit 60 clear, not only depth compares (243 ARRAY_2D.LL / 3D.LL with offsets read the wrong
  registers; no visible change found at Lookout). Left: Grass and Shadow distance shown on screen, cutting grass at
  200 %, a real thunderstorm, 3072 over long play.
- **The game-free checks before 0.2.0, 2026-12-07**: `tests/run_all.py --jobs 8` with llvm-mingw and MSYS2's ucrt64 on
  PATH (without them most C/C++ checks fail to start a compiler): 930 passed, 6 failed, 56 skipped. The merges had left
  18 fixtures behind the code (upstream's own #3343, #3373, #3411 and #3362 among them, failing on longshot/main too);
  fixed in 06fc05f8a, 81513ba57, 9f1c98c52, with one source fix (invalidate_quick is off with
  RX_VK_LOG_READBACK_AFTER) and the controls' new hints translated. The 6 left fail on the v0.1.1 public code the same
  way: `test_lifter` (runs cargo without dev.py's llvm-mingw: the cloth crate refuses MSVC), `test_longshot_builder` and
  `test_helpers_extract` (symlinks need a privilege this account lacks), `test_parity_gates` (temp on C:, repo on D:),
  `test_program_cache_store_record` (Git Bash's forward-slash temp paths make two store ids), `test_no_game_title`
  (Longshot's rule against naming its game; this fork names TotK throughout).
- **GitHub issues, 2026-12-07** (#2 to #5, v0.1.1 reports):
  - **#2, Menu language never kept: fixed by the upstream merge** (Longshot fa091f0d, #3084: a choice whose list is
    filled at run time, `choicesFrom`, has no upper limit when settings.toml is read; Game language is saved as its
    code, numbers 1-16 read as their language). Runs up2, up3: `menu_language = 14` kept over two restarts.
  - **#3, Simplified Chinese and Korean letters blank in the Insert menu: fixed** (512488660, then upstream's #3075,
    which the merge took in its place). The UI (game/crates/ui text.rs) read only the first CJK file found, Yu Gothic
    on Windows, which lacks Hangul and 232 of the zh-Hans menu's 888 letters. Every CJK system font found is read now,
    as its scripts' fallbacks, the menu language's first (`Msg::Language`).
  - **#4, the Purah Pad camera crashing: fixed as a crash, the pick value left** (fix/camcrash, merged;
    [branch-camcrash.md](branch-camcrash.md)). It crashed at every first open, not after 36 minutes: the object pick
    (the render target `ActorDetector(color0)`, each pixel a pick record's address in four 16-bit channels, read back
    by f_8044d094) reads back (0, 0x10, 0, 0) or zero every time, so the record is 0x1000000000, the heap's start,
    whose first word 0x3c00 the camera took for an actor. `host/totk_pick.c` checks the three loads of the record's
    word (sites totk.pickTargetCamera, totk.pickTargetB, totk.pickTargetC; `HOS_TOTK_PICK_GUARD=0` off) and drops only
    a target the game would fault on. Runs cam-2 (2560x1440) and cam-4k: 56 opens each in 620 s, no crash, pictures
    saved. Its cause was found on fix/ultrahand (#5, below); the guard stays as a safety net.
  - **#5, Ultrahand never targeting: fixed** (fix/ultrahand, merged; [branch-ultrahand.md](branch-ultrahand.md)). The
    shader translator's Ampere-to-Maxwell lowering (`gpu/vk/eden/shader_recompiler/frontend/ampere/lower_to_maxwell.h`,
    case 0x983, LDL) split a 64- or 128-bit local load into 32-bit loads; when the address register was also a
    destination (`LDL.64 R8, [R8]`) the first load overwrote it and the next word came from the loaded value + 4.
    TotK's object pick draws each object's 64-bit pick-record address into a 2560x1440 RGBA16 ID target (right, by
    frame dumps), then reduces the candidates through local arrays with such loads (programs b71d1329e133f13c,
    749bbb4374cd9bf3, Ultrahand's 713432e014cd6063): every address lost its low half, Ultrahand's 64-byte results read
    back zero and the camera's texel (0, 0x10, 0, 0). Now the destination that is the address register is loaded last
    (any game: not gated; the translator stamp changed, so the shader store is made again). Test
    `gpu/vk/tests/ldl_alias_test.cpp` (in `tests/run_all.py`; fails without the fix). Upstream's #3039 does not cover
    it. Ruled out on the way: the depth-query frame check, the render thread, RGBA16 swizzles, the write-back.
    Diagnostics added: `RX_VK_LOG_READBACK_AFTER`, `RX_VK_WATCH_RANGE` reports, `RX_VK_IR_DIR`. Main was rebuilt with
    the fix on 2026-12-07 (shaders translated again, 519 MB of stage libraries warmed) and run (nostutter-main, 150 s,
    fast Continue into Lookout Landing): 60 fps, speed 1.000, 0 draws left out, 5,412 draws 0 skipped, no fatal, the
    world drawn right. **Left:** a scripted run showing a highlight and a grab (stick aiming is fiddly: a save in
    front of a grabbable object would make it a one-line check); the camera's recognition with `HOS_TOTK_PICK_LOG=1`.
    Other shaders loading a wide local value into their own address register were wrong the same way.
- **GitHub issues, 2026-12-10** (#7, #9):
  - **#7, Ultrahand's held object not moving by the mouse in Native: fixed** (fix/handmouse, merged;
    [branch-handmouse.md](branch-handmouse.md)). In Native the mouse reached only the camera input and the cameras'
    angle sites; Ultrahand's manipulation controller reads the player's own input through per-axis power curves and
    never saw it. TotK Recomp's `hand_input` is ported: site `totk.handInput` (`f_81dfb9b0+0x5e4`, x at `[sp + 0x60]`,
    y in s15, x19 the controller; 1.4.3 `main+0x1d59460`, the same code) adds the mouse's share once a camera sample,
    0.03 a count vertically and 0.06 sideways times the Mouse sensitivity over the frame ratio (the user's check:
    TotK Recomp's 0.01 was too slow; `HOS_TOTK_HAND_SCALE`, `HOS_TOTK_HAND_SCALE_X` multiply them). While the
    controller runs (it does only with an object held) the mouse stays the camera input's even when the camera blocks
    input. TotK Recomp's mouse shake is ported too (a horizontal shake swings the right stick to detach a fused part;
    `nn_hid.c`), not yet checked in play. The user checked raising, lowering and swinging a held object by hand.
  - **#9, the Depths ground a black void (reported on AMD): fixed** (fix/depthground, merged;
    [branch-depthground.md](branch-depthground.md)). Not AMD's: the shader translator's legacy storage buffer search
    (`gpu/vk/eden/shader_recompiler/ir_opt/global_memory_to_storage_buffer_pass.cpp`, graphics stages' default) took
    the Depths terrain's offset word c16[0] for its vertex pointer instead of c6's 64-bit pointer (low = c6.lo + c16[0]
    + i * 4, high = c6.hi + carry), bound nothing and every terrain draw came out empty. `PreferPairedPointer` keeps to
    the word whose next word is summed into the address's high half when the search's pick is not such a pointer and
    exactly one word is. Any game: the translator stamp changed, the shader store is made again. Test
    `tests/test_storage_buffer_paired.py`. Runs dg-1 (main: the void), dg-fix1 (ground textured and lit), dg-surface
    (Lookout right); the user checked the Depths. A Depths save: `work\saves\totk-current-before-lookout-2026-12-04`,
    slot_01. Not explained: why the Depths looked right on 2026-12-04 and only an AMD player reported it.
- **TotK Recomp audited against this fork, 2026-12-10** ([recomp-audit.md](recomp-audit.md)): 315 rows from its
  symptoms, Maxwell notes, 176 patch sites and fix commits, each covered here, not needed, or a gap; 26 gaps ranked by
  what a player meets. **Batch 1 merged** (fix/guards, [branch-guards.md](branch-guards.md)): gap ranks 1 and 2, the
  ability target (`totk.abilityTarget`, `f_81c69a2c+0x90`; TotK Recomp's `optref`/`ability`) and the model scene report
  handle (`totk.reportHandle`, `f_8049a2dc+0x34c`; `report`) checked where the game loads them (`host/totk_guards.c`,
  test `tests/test_totk_guards.py`), two random crashes while using Ultrahand, Recall or aiming. The report guard was
  seen catching a planted crash value (`HOS_TOTK_GUARDS_POISON`); the ability site is left for a hand check. Next:
  the audit's rank 4 on (charged spear hits above 60 fps, ...; rank 3, `GetCommandMemoryUsed`, is done: `73b10a66b`).
- **Longshot upstream merged, 2026-12-07** (fix/upstream; [branch-upstream.md](branch-upstream.md)): longshot/main
  f11da3bc8, 254 commits since the fork's b4d56f52 (the local `D:\git\Longshot` fast-forwarded from its forge first).
  136 conflicts: the fork's TotK work and TotK NS2E names kept, upstream's code in host/, gpu/, builder/, game/crates;
  website/ and assets/branding/ stay deleted; the controller default is upstream's Auto preset (an Xbox pad still A at
  the bottom; the fork's fixed "Xbox / PC" default dropped: revisit if wanted); the Mods tab's permission texts say
  TotK NS2E. Builder and game build; run up1 (Continue into Lookout Landing, 200 s): 60 fps, no fatal; on main after
  the merge with fix/camcrash and fix/precache, run mainmerge-1 (180 s, a walk): 60 fps, 3,496 draws, 0 skipped, no fatal. The sites
  check `the_worker_outcome_sites_are_listed` takes every build's sites together now (it failed for TotK-only sites).
  Not played by hand after it: the Insert menu and Controls page with a real pad, quick save keys, Play time.
- **In-play stutter: pipelines compiled in play; a release can carry a list** (fix/precache, merged 2026-12-07;
  [branch-precache.md](branch-precache.md)). Lookout Landing to two glides and walks, about 170 s, `-Exclusive`: a
  fresh player (no list, cold driver cache: today's public release) had 54 frames over 50 ms, 27 over 100 ms, worst
  2.2 s, 1,486 pipelines compiled in play (62 s of driver time); with the list prepared 10 / 3 / 201 ms (the title),
  32 compiled. TotK Recomp's other parts were here already (driver-crash retry, rebuild on an evicted cache, the
  first start's prewarm counted on the start-up screen, keys flushed as made, background cache saves). New: the
  builder ships `assets/pipeline_states/6fc84352f8ff2990/` first (git-ignored); `scripts/totk_pipeline_list.py make`
  / `check` makes the list from the builder stores and checks it holds keys and draw state only (5,856 pipelines, 67 KB
  xz); `release_github.py build` fetches it from the GitHub release `pipeline-states` (none: a warning, no list); the
  preparation also fills NVIDIA's cache for the confined game (`__GL_SHADER_DISK_CACHE_PATH`, not run on NVIDIA).
  MacNativeGames' TotK list (TotK Recomp's) cannot serve: its keys are Switch 1 shaders, 0 of 12,541 match the 27,962
  Switch 2 stages. **Left:** the maintainer uploads the list (releases.md); a fresh pipeline tour on main first (553
  records predate prepare2's key fix); an NVIDIA player's log to confirm its cache path.
- **In-play stutter: what no pipeline list covers** (fix/nostutter, merged 2026-12-07; [branch-nostutter.md](branch-nostutter.md)).
  The list covers a recorded tour; a player in a new place still met what a fresh install met: not the draws left out
  but the draws that may not be left out. F1's 450 quick builds in draws (10.1 s) and 12 pipeline waits (2.1 s) were
  draws into targets made in that frame (TotK bakes terrain tiles and menu captures once), the turf and write-back
  draws, and nothing else; the 12 waits came from a draw's library link queueing at AMD's serial per-program gate
  behind the program's full build. Graphics pipeline libraries are now on by default for TotK (and the setup's
  preparation, which knows no build): the setup warms every kept program's two libraries into the pipeline cache and
  the confined game's driver cache, and play links a pipeline no list names from them instead of compiling in the draw
  (vertex input and fragment output made on the spot; the worker's optimised build replaces the link). A link compiles
  no shader, so it takes the quarantine alone, not the gate. An entry no link served is built ahead of the queued
  optimised ones. A target the game reads back (a pick, a capture) gets its pipeline instead of being left out
  (`RX_VK_PIPE_READ_BACK=0` off). Stretch of branch-precache, no list, cold driver cache: 54 frames over 50 ms -> 9, 27
  over 100 ms -> 3, worst 2.2 s -> 298 ms (the title), draws left out 16,789 -> 95, no frame in the world over 53 ms.
  Cost: about 4 min more at the setup after each translator change and about 1 GB more disk (476 MB pipeline cache);
  `RX_VK_GPL=0` off. Test `tests/test_no_stutter.py`. **Left:** an NVIDIA (and Intel) player's log; the 17 programs
  translated in play a start still have cold libraries (their draws left out a moment where the world appears); the
  title's and the world's first frames are texture uploads.
- **The user's test-run issues, 2026-12-04 (on `main`, worked one by one)**:
  - **Sound gone after a while: fixed** (78d4b601). At a cap above about 200 fps TotK queues a sound command list a
    frame while its audio thread takes one per 5 ms audio frame; the ring fills and the game's guard switches its sound
    off until a restart (TotK Recomp's issue #337). The site `totk.audioDrain` (`f_8035d800+0x8d0`, a `jump` back to
    the ring's check at `+0x60`, x8 loaded from [x19]; found by the shape of 1.4.3 `main+0x149244`; the thread's two
    other rings left alone, as TotK Recomp does) drains every queued list. Runs (Lookout Landing, `HOS_AUDIO_LEVEL=1`):
    audio240 silent (-999 dBFS) from the first minute, audio60 -30 to -42 dBFS; audio240-drain 175-207 fps with -30 to
    -42 dBFS for 4 minutes. `HOS_TOTK_AUDIO_DRAIN=0` off. Test: `tests/test_totk_audio_drain.py`.
  - **Stutter: the presentation** (a7346013). Frame times were steady at the user's cap of 240 (run stutter-240: median
    5.65 ms, p99 8.3 ms, 10 of 21,670 frames over twice the median) but V-Sync Auto took immediate (AMD's Windows driver
    has no mailbox): 166-207 fps on a 144 Hz screen, torn and uneven. Auto now keeps FIFO when the cap is over the
    refresh rate (`swapchain_auto_fifo`): run stutter-fifo 120.0 fps on a 120 Hz screen, frame-to-frame change 0.48 ms
    mean / 0.88 ms p95 (was 0.89 / 2.05). Left: 2-3 frames of 50-207 ms in two minutes in both runs (loads,
    streaming), not looked into; the user has not judged it by eye yet.
  - **Windowed cursor leaving the window** (0023aee0): the captured mouse's clip is set again whenever it is lost
    (`host/display.c` `mouse_clip_keep`, logged as `display: the cursor's clip was lost`). Not seen in a run: a run's
    clip would trap the user's own mouse, so the cause is the likely one, not a measured one.
  - **Ocarina of Time rows in the Insert (F1) menu** (e69a3353): rows can test `game.oot` / `game.totk`; the Cheats tab,
    the ocarina's note bindings and Microphone are hidden in TotK; Area names, Damage taken, Heart containers, Skip title
    screen, Grass, Discord status and Controller speaker load for Ocarina's build only. Not seen in a run: `RX_VK_SHOTS`
    takes the game's picture before the menu and the FPS counter are drawn.
  - **The FPS counter's "Resolution: not in gameplay"** and **Render resolution doing nothing** (671c09fc): the host
    sends TotK's scene and picture sizes (`HOS_OPT_GAME_SCENE`, `HOS_OPT_GAME_PICTURE`, `HOS_OPT_GAME_SCENE_AUTO`) and
    the footer shows them; TotK reads the row once at its start, so the row now takes a restart and the menu says so.
    Live changes would need the game's targets made again (not done). Not seen in a run (as above).
  - **No anti-aliasing: fixed differently** (fix/dynres, see the entry under "Now" and
    [branch-dynres.md](branch-dynres.md)). The FXAA ran all along; the soft, stepped edges were a 2560x1440 scene
    stretched to the 4K picture by the FXAA draw.
  - The test save's Continue is now Lookout Landing (b9c5d2a6, AGENTS.md).
  - **The "Alt+Tab crash": the inventory at a picture over 2560x1440, fixed** (8b742e08). The crash (an access at
    guest 0xa0 on a ModuleSystemWorker, `f_804d40a0+0xa80`: a render target looked up by size, none found, the path that
    makes one skipped, then `ldrb w27, [x21, #0xa0]` with x21 null) came from opening the pause menu or inventory, not
    from Alt+Tab: run audio60 hit it with no Alt+Tab (PLUS as the world appeared), and 3200x1800 and 3840x2160 crashed
    every time at any Render resolution, early or 20 s after a load (crash-r1, -100, -auto, -1800, -late), where 1920x1080,
    2560x1440 and 4K with `HOS_TOTK_DISPLAY=0` ran on. The Switch 2 HeapDef's DynamicTextureAllocatorMem is 208 MiB for
    the game's 2560x1440; `host/totk_heap.c` grows it and Graphics by TotK Recomp's formula over the Switch 2's sizes
    (4K: 728 MiB at Auto, 1092 MiB at 100 %), served through `hos_ultrawide_redirect`; runs heap-auto and heap-100 ran
    on with the pause menu open. `HOS_TOTK_HEAP=0` off. Test: `tests/test_totk_heap.py`. Alt+Tab itself did show one
    fault, fixed (16553d1e): while minimized the window was made fullscreen again every second (run alttab-1), now not
    (alttab-2).
- **The name, 2026-12-04 (fix/rename, [branch-rename.md](branch-rename.md))**: what a player sees says TotK NS2E (the
  window `<game> (TotK NS2E)`, message boxes, the builder's windows in the logo's teal, the crash window, the Insert
  menu with About crediting Longshot and TotK Recomp); the program is `TotK-NS2E.exe` (`Longshot.exe` still plays); the
  log `totk_ns2e_log.txt`, the switch file `totk_ns2e_env.txt` (the old names still read); the AppContainer
  `TotKNS2E.Game`; the logo is the teal "S2". **Nothing is uploaded** (no crash, build or perf address; links go to
  `github.com/conongnang/totk-sw2-recomp`). Internal names (`longshot-builder`, `longshot-game.exe`, `LONGSHOT_*`,
  the mod API) stay Longshot's.
- **State, 2026-12-04**: `main` has, since the four merges of 2026-12-03, `fix/pacing` and the branches of the
  first parallel round merged: `fix/dlss`, `fix/shaders`, `fix/world`, `fix/input`, `fix/realtime`, then
  `fix/movies`, `fix/hostfeat` and `fix/prepare` (their pages: `branch-<name>.md`, Findings below). The build says `the host's functions: 668 HLE, 22 NVN functions routed, 53
  OS-facing imports stubbed`, `lift: 4 hook sites placed` (TotK's own). Checked on main: the opening (run
  `main-v2-open`: Zelda's torch drawn, 45,652 programs, 0 failed, 0 skipped draws, 60 fps to 6,720 presents) and
  Continue at a cap of 120 (run `main-v3-cont`: 119.6-119.8 fps, `speed 1.000`, about 4,300 draws a frame, no fatal).
- **TotK is the only game this fork supports** (the user, 2026-12-04; AGENTS.md "Code"): Ocarina of Time is neither
  built nor checked. The OoT notes below are history.
- **Working in parallel** (AGENTS.md): each line of work has a worktree from `scripts\totk_worktree.ps1`; runs go
  through main's `scripts\totk_run.ps1` with `-Root <worktree>` (two games at once, a fair queue; below), builds take
  one of two slots in `scripts\totk_build.ps1`. No line of work is open after 2026-12-04's merges.
- **Shadows** (fix/shadows, [branch-shadows.md](branch-shadows.md)): the sun shadows are drawn. Their compares,
  `TEX.LL.DC.ARRAY_2D` with five values, keep the coordinates in Ra and the LOD and reference in Rb; the lowering read
  the LOD as the reference and every compare passed. An R32_SFLOAT or R16_UNORM texture under a compare sampler on a
  device that compares depth formats alone (AMD) is read through a D32 / D16 depth twin (`RX_VK_DEPTH_TWIN=0`: off).
- **Frame rate and game speed**: TotK steps its clock by whole vsyncs; `host/totk_frame.c` makes it follow the
  frames through the sites `totk.frameStep` and `totk.globalRatio` (Findings, fix/realtime), so the frame rate cap
  applies (240 at most). `HOS_TOTK_REALTIME=0` gives the whole-vsync pacing of fix/pacing back.
- **Play it**: `scripts\totk_play.cmd` (or `scripts\totk_play.ps1 [-Fresh] [-Profile <name>]`) plays `work\game` in
  the profile `work\profile-play` (the user's own play: agents never use it), which gets a copy of the test save
  while it has no save of its own.
- **Next steps** (each stands alone; [next-steps.md](next-steps.md) has the whole plan; the lines at work above are
  not repeated):
  1. **The Insert menu closing by itself**: fix/input found no cause without input; the likely one, an Xbox pad's A
     acting as Back by position, is gone with the Xbox / PC default. Each close now logs its cause (`menu: closed
     (...)`, and a `vk: UI: Back` line names the button): read the user's play log after they open the menu.
  2. **A temporal upscaler or DLAA for TotK** (fix/dlss): TotK calls none of NVN's DLSS procs and draws 1440p with no
     motion vectors or temporal pass, so it needs its own: the scene found from its pass shapes, motion vectors from
     the camera's reprojection and a per-object pass, a jitter site, and Longshot's chain given a TotK entry
     (`branch-dlss.md`, "What is left"). Multi-day.
  3. **TotK's HDR peak** is capped at 700 nits by the game (frame object +0x212) whatever the menu's peak: a site, if
     players want more. An HDR10 picture has not been seen (this display's HDR is off).
  4. **Zelda Notes** (`libPorterDll`, loaded with `nn::ro`): `host/totk_porter.c` answers that it is unavailable.
  5. The quality patch sets of TotK Recomp (`shadow`, `cascade`, `grass`, `scene`, `output`, `steady`, `fade`):
     compare with what the Switch 2 build already does (fix/display writes this up), then port.
- **Smaller open items**: the other script mods without hook sites (area-names, damage, fov, heart-containers,
  skip-title) still start on TotK; the control bridge's `key` and `pointer` commands work on Linux alone; whether the
  title's green brush strokes should be that bright needs a console picture; `GetSaveDataSize` is reached only by game
  flow node `0xe3ff6789`, which no run reached; the game side's Rust BNTX swizzler (`game/crates/content/src/assets/
  bntx.rs`) writes the Switch 2 GOB (matters for TotK texture packs made with it); the Depths map's black "C" shape
  (fix/world) wants a console picture; water not looked at closely.
- **Checks at the end of 2026-12-04** (`run_all --changed 044b02c5`, every branch merged): 836 passed, 11 failed, 52
  skipped; three were the merges' (`RX_VK_DEPTH_TWIN`'s switch row, the store-record check's shader folder, a doc line
  read as a command) and pass now (4f458d72). `test_nvn_dlss_hdr` and `test_settings_atomic` fail on this PC alone:
  one byte of MSYS2's `C:\msys64\ucrt64\include\combaseapi.h` (line 310, `WI\0OLEAPI`) is a NUL, its date unchanged,
  so gcc stops at `windows.h` (the only such byte in MSYS2's headers; reinstalling `mingw-w64-ucrt-x86_64-headers`
  mends it). The other six as below.
- **Checks on this PC, 2026-12-04** (`run_all --changed 044b02c5`, 8 at once): 829 passed, 7 failed, 52 skipped.
  `test_amd_subgroup_profiles` was this round's (fixed, 46495a87); the other six fail here for reasons older than it:
  `test_parity_gates` (temporary folder on C:, checkout on D:), `test_i18n_complete` (the OoT colour presets' names
  untranslated), `test_no_game_title` (this fork's docs name the game), `test_helpers_extract` and
  `test_longshot_builder` (Windows refuses them symlinks), `test_lifter` (runs cargo without llvm-mingw: the cloth and
  script crates' build scripts refuse MSVC).
- **Build with `scripts\totk_build.ps1`** (`[-Builder] [-NoPrepare]`): it takes one of two build slots, prepares the
  shaders by default (fix/prepare: the first start loads them; `-NoPrepare` is the old `--no-prepare-shaders`) and keeps
  the builder's caches under `work\localappdata`. By hand, as below.
- **Build.** Builder (after a change under `builder/` or to `gpu/vk/switches.def`, which `build-core/build.rs` reads):
  `python -I scripts/dev.py cargo -- build --release -p longshot-builder -j 16` (35 s incremental). Game:
  `target\x86_64-pc-windows-gnullvm\release\longshot-builder.exe dev build --game <dump>.nup --out work\game --work work\build --root . --no-prepare-shaders --output text --jobs 8` (3 min
  from nothing; 15 s after a host-only change, about 2 min after a builder or game-crate change; pass `--jobs 8` while
  other agents build, 16 alone).
- **Run it with main's `scripts\totk_run.ps1`**, called with `&` from PowerShell (a hashtable for `-Env` does not pass
  through `powershell -File`): `& D:\git\totk-sw2-recomp\scripts\totk_run.ps1 -Name <run> [-Root <worktree>] [-Seconds
  120] [-Profile profile-totk -Pristine] [-Shots] [-ShotEvery 300] [-Env @{...}] [-AfterPresents N] [-Until '<regex>']
  [-FastUntil N] [-Exclusive] [-Priority] [-Audio]`. The queue (2026-12-04): two games at once (`TOTK_GPU_SLOTS`, two
  held 60 fps each), first come first served from tickets in `work\gpu-queue\` (`-Priority` first), a second game only
  with 9 GB of RAM free, `-Exclusive` both slots for timing measurements, no new run while the user plays
  (`totk_play.ps1`'s ticket); `scripts\totk_queue.ps1` shows it. A run ends at the first of `-Seconds`, `-Until` (a log
  regex, 2 s after), `-AfterPresents` (the vi log's count), a FATAL line, or the game ending; `-FastUntil N` sets
  `HOS_FAST_FORWARD=N` (no pacing and a 1/60 s game step until frame N, in builds since 5de756e6) and
  `HOS_INPUT_FRAME_CLOCK=1`. It sets the profile, `--user work\user`, `LOCALAPPDATA=work\localappdata`,
  `HOS_WINDOW_NOACTIVATE=1` and `HOS_AUDIO_MUTE=1` (unless `-Audio`), writes the log to `work\run-<run>.err` and
  screenshots (`RX_VK_SHOTS`, game data: never commit) to `work\shots-<run>\`, and stops the builder by its PID (the
  game ends with it).
- **Profiles** (all under `work\`): `profile-m1` holds the opening's save, so the title shows Continue (the title is up
  at about 1,200 presents); `profile-nosave` for the opening (empty its `saves\` before each run: the opening saves);
  `profile-totk` holds the test save. Put the test save back before a run that needs it and after one that may have
  written: `rm -rf work/profile-totk/saves/save work/profile-totk/saves/save-work; cp -r
  work/saves/totk-current/save work/profile-totk/saves/save` (`work\restore-totk-save.sh` does that and compares).
- **Scripted input** (`host/nn_hid.c`): `HOS_INPUT_SCRIPT="<s>:<button>[/<ms>],..."`, with `HOS_INPUT_FRAME_CLOCK=1`
  its seconds are presents / 60, so a script holds across load-time differences; presses count with the window in the
  background. From the test save:
  - **Fast Continue (the standard, 2026-12-04)**: `-FastUntil 1250` with `HOS_INPUT_SCRIPT=21:A,23.5:A,25.5:A,27.5:A,29.5:A`
    (run ff-4: the boot's logos fast-forwarded at 270 fps to the title at about frame 1,200, then A every 2 s at the
    normal pace: each menu takes 2-3 s to take input and the save list's thumbnails load in wall time, so a press 2 s
    after the last was lost (ff-3), and fast-forwarding through the menus lost the last press (ff-2); extra A presses
    are harmless, as "Load save data?" opens on Load and the loading screen ignores them). The shrine is drawn at
    frame 2,400, 33 s from the start of the run (about 50 s before); `-AfterPresents 2500` ends a load check there.
    Other recipes: fast-forward only up to the title (`-FastUntil 1250`), keep later presses at their old spacing.
  - Continue: `22:A,26:A,30:A` (A on Continue opens "Select save data to load" with the newest slot highlighted; A asks
    "Load save data?"; A on Load). Since 2026-12-04 the newest is `slot_01`, a manual save at Lookout Landing's Skyview
    Tower (1:20 PM, in daylight: the standard place to check what is seen; run lookout-save, the recipe below); the
    world is up at about 4,200 presents with `HOS_INPUT_FRAME_CLOCK=1`. Before, it was `slot_05`, Yamiyo Shrine, up at
    about 2,200-2,400 (the old test save: `work\saves\totk-current-before-lookout-2026-12-04`).
  - A memory movie: `22:A,26:A,30:A,46:MINUS,49:L,51:LEFT,52:DOWN,52.5:DOWN,53:DOWN,53.5:DOWN,56:RIGHT,57:DOWN,58.5:A,61:A`
    (MINUS the map, L the Adventure Log, Memories, "View Memory": it opens memory 2, "The Awakening", not 04 as this
    line said before fix/movies; the decoder is made at about 3,600 presents). To the end of a memory, "The Master
    Sword's Power", 110 s: `21:A,24:A,27:A,44:MINUS,47:L,49:LEFT,50:DOWN,50.5:DOWN,51:DOWN,51.5:DOWN,54:RIGHT,56.5:A,59:A`
    in a 180 s run (branch-movies.md).
  - A manual save: PLUS (inventory), R ten times to System, A on Save, UP, A (writes `slot_01`).
  - `HOS_INPUT_LIVE=<file>` (lines appended while the game runs are pressed when read) works only for a file in a
    folder the sandbox grants: put it in the shots folder (`-Shots`, `HOS_INPUT_LIVE=...\work\shots-<run>\live.txt`)
    and steer by the newest `vk_*.png`.
- How to start the game from an agent's shell without the script: `longshot-game.exe` alone refuses to start (it must
  be started by the builder, `host/hos_main.c` `started_by_builder`). Use a profile under `work\` (AGENTS.md) and the
  builder's `game` command: `LONGSHOT_PROFILE=D:\git\totk-sw2-recomp\work\profile-m1` (a folder with `profile.json`
  `{"v": 1, "name": "m1"}` and `saves\`), `HOS_WINDOW_NOACTIVATE=1`, then `longshot-builder.exe game
  work\game\longshot-game.exe --user D:\git\totk-sw2-recomp\work\user`, its stderr to a file under `work\` (the game's
  log lines all go there). Cap the run and stop the builder by its PID: the game is in the builder's kill-on-close job.
- **Pass `--user` as well as the profile.** The profile takes only the saves and settings; the user folder (cache
  storage, logs, recordings, mods' stores) stays `%APPDATA%\Longshot` without `--user`. The first run had no `--user`:
  it made empty folders there (`cache`, `logs`, `modcache`, `modstore`, `nfc`, `recordings`, `screenshots`), an empty
  `longshot_mod_items.txt` and `cache\0\storage\CacheStorageInfo.dat` (24 bytes), all new at 18:47-18:48 on
  2026-12-03; `save\` and `save-work\` (OoT's saves) were not touched. They were left for the user to remove.
- From the Claude desktop app's shell, `%LOCALAPPDATA%` is the app package's redirected folder (MSIX), and the builder's
  sandbox stops the start (`%USERPROFILE%\AppData\Local\NVIDIA\DXCache could not be granted to the AppContainer (error
  1920)`). Setting `LOCALAPPDATA=D:\git\totk-sw2-recomp\work\localappdata` for the builder's process keeps the sandbox
  on and the game starts; the builder's cache and shader store are then under that folder too. The game runs confined:
  a file a switch names (`HOS_AUDIO_DUMP`, `HOS_INPUT_LIVE`, `RX_VK_DUMP`) must be in a folder it may write
  (`work\user\logs\`, the shots folder).
- **Checks on this PC**: `tests/run_all.py` wants llvm-mingw and MSYS2 UCRT64 (`gcc`, `g++`) on PATH and its compile
  cache out of the real `%LOCALAPPDATA%`: in Git Bash `PATH="$PWD/tools/llvm-mingw/bin:/c/msys64/ucrt64/bin:$PATH"
  LOCALAPPDATA='D:\git\totk-sw2-recomp\work\localappdata' C:/Python314/python.exe -I -B tests/run_all.py --changed
  <base> --jobs 12`. Without `g++`/`gcc` many checks fail at their compile, not at their test. `test_parity_gates`
  fails here (its temporary folder is on C:, the checkout on D:); `sites`' `repository.rs` lacks `event.skip` in
  `tests/site_owners.txt`; the doctest steps of `cfg` and `api` fail with no output. All three are older than the
  merges. Rust: `python -I scripts/dev.py cargo -- test --release -p <crate> --lib --tests`.

## Findings

- **Blood Moons too often (the user, 2026-12-04): fixed, fix/bloodmoon** ([branch-bloodmoon.md](branch-bloodmoon.md)).
  TotK's panic Blood Moon from the host's memory accounting: TotK's resource memory frees a block with
  `nn::os::FreeAddressRegion` alone (main+0x354054), and the host took mapped pages off the used memory it reports only
  in `FreeMemoryPages`, so the game's free room (total - used, `QueryMemoryInfo`) fell to 0 after a few loads; its
  resource system raised its memory shortage (the log's `game: MSF` / `R`), and `SeqExecuteRequestBloodyMoonIfMemoryShortage`
  asked for a Blood Moon, again at each load. `host/hos_mem.c` `region_free_unmap_locked` unmaps a freed region's pages
  as the console does. Runs: bm-1 (main before): 5 Blood Moons in 100 s from the Lookout Landing slot; bm-3, bm-4
  (three loads), bm-5 (120 fps): none. The game clock is right (one in-game minute a second at 60 and 120 fps). The
  user's play log had four `MSF R` lines, each before the Blood Moon movie. If one comes at a load again, a letter other
  than R after `game: MSF` is another cause. The resource memory runs nearly full by design (1,068 of about 1,077 MB).
- **fix/prepare2, merged 2026-12-04** ([branch-prepare2.md](branch-prepare2.md)): the preparation compiles into the
  confined game's AMD driver cache (`AMD_VK_PIPELINE_CACHE_PATH` at the AppContainer's folder, from
  `GetAppContainerFolderPath`; off with `HOS_SANDBOX=0` or `LONGSHOT_PREPARE_DRIVER_CACHE=0`): the start's sample went
  from "kept 0 of 32" to 32 of 32, 3,016 listed and 1,570 compute pipelines in 0.5 s. A stage's code key hashes its
  control section's +0xd0 as zeros (an archive offset the game relocates into a heap address at load: 184 of 506 stages
  differed only there): programs translated in play a first session 136 to 19, worst frame 1,532 to 269 ms on the
  Continue stretch. The census reads the two BNSH files in the program image (492 of 506 stages found). The pipeline
  tour, `scripts\totk_pipeline_tour.ps1` (seven capped legs through main's run script, about 25 min): after it, draws
  left out 4,440 to 292 in Hyrule Field, 1,173 to 195 in the Depths. Compile shaders All stays off (its predictions
  reach play now, but the opening met none). The title's 210-270 ms hitch is the texture path (373 MB of uploads, 179
  textures made, 138 ms creating textures at first bind), left for texture work. Untested on NVIDIA
  (`__GL_SHADER_DISK_CACHE_PATH`); state lists recorded before the key fix keep old keys; `HOS_PROFILE=1` makes no
  profile under the sandbox in an organized game folder (`host/profiling.c`).
- **fix/quicksave, merged 2026-12-04** ([branch-quicksave.md](branch-quicksave.md)): F6 quick saves through TotK's
  own AutoSaveMgr (`host/totk_quicksave.c`, called with `game_call`, each function checked word by word first: the
  request `0x820401a4`, the "would it autosave" check `0x80275e84`, the component getter `0x803d815c`, the type
  `0x80c6282c`, the game root's GOT entry `0x83ac2e28`; 1.4.3 `main+0x1f8ed24` and the rest on the page): a real
  autosave with the game's Saving icon, its slot copied to `<saves>\modstore\quicksave\slot`. F7 loads it through the
  pause menu (Plus, R x12, Down, A, A, Up, A, counted in frames) with the slot reads redirected to the copy (`nn_fs.c`).
  Run qs-7: Link back at the saved place and time. Keys in Controls > Keyboard + Mouse (`quicksave_key`,
  `quickload_key`; cleared turns it off). The Gameplay tab shows the play time (`playMinutes`). Left: quick load presses
  blind (from a dialogue or a menu its presses land elsewhere: TotK Recomp reads the UI panes), no on-screen message,
  the menu visible for about 15 s, frame counts measured at 60. Discord: TotK Recomp reads no game state for it.
- **fix/release, merged 2026-12-04** ([branch-release.md](branch-release.md)): TotK NS2E's own folders,
  `%APPDATA%\TotK NS2E` (user folder, saves) and `%LOCALAPPDATA%\TotK NS2E` (builder cache, shader store, NFC, DLSS
  runtime, sandbox record; `totk-ns2e` on Linux), never Longshot's (an Ocarina of Time install's); the builder takes
  TotK's build alone; `scripts/totk_saves.py` (list, import, export) brings a TotK Recomp, emulator or console save
  into a profile, backing up first. The player's path: run the setup program, pick the `.nup` (read in place), it builds
  (about 3 min) and plays; a first start without prepared shaders prepares them (142 s). The user decided: no launcher,
  the setup program is enough.
- **fix/realtime2, merged 2026-12-04** ([branch-realtime2.md](branch-realtime2.md)): above 60, climbing keeps its
  speed (`totk.climbFactor`, `f_81ff8e70+0xb0`, TotK Recomp's fit g(u); 1.4.3 `main+0x1f497f4`) and fades keep moving
  (`totk.fadeMeshA/B/C`, `totk.fadeActorA/B`: the increment trunc(2.1 x ratio) floored at 1 by the new inline rule
  `floor_u32`; fades run twice as fast at 120 as at 60, as in TotK Recomp); the step's 1/240 s floor is paid back
  from later steps, so an uncapped title no longer runs 1 % fast; equipment switching works at 120 (rt2-2, rt2-3); the
  cap row from the profile holds 90 (rt2-cap90) and uncapped stops at 240. Frame generation runs on TotK but FSR 3.1
  makes no frame (no depth or motion from the game): the renderer's colour interpolation makes them, and the row says
  so. Ruled out: cloth (its clock factor, the frame-rate object's +0x10, already follows the step); the time of day
  (one in-game minute a second at 70-235 fps). Not found: the charged-spear hit list; not shown: the same climb height
  at 60 and 120, a trampoline. Leads: TotK Recomp's `lightning` (its constant at `0x82e22428`) and `shutter` sets.
  `HOS_TOTK_PEEK=1` logs the frame-rate and time objects.
- **fix/ci, merged 2026-12-04** ([branch-ci.md](branch-ci.md), `docs/dev/reference/releases.md` "This fork's GitHub
  release"): `.github/workflows/release.yml` (a pushed tag `v*`, or by hand with a version; `windows-latest`; GitHub's
  own actions pinned by commit) builds `TotK-NS2E-Setup-<version>-windows-x64.exe` with `scripts/release_github.py`
  (`git archive` of the commit, a starter builder, its `from-source`: the self-contained builder with the sources pack)
  and `SHA256SUMS`, publishes a draft then the release (unsigned; notes from `.github/release-notes.md`).
  `.github/workflows/build.yml` compiles the builder on each push to main. A release program started by another name
  than `longshot-builder` plays (asks for the `.nup`, builds beside itself, starts the game). Checked here: setup files
  from main's tree and the filtered tree (320 / 319 MB), `--version`, `check --game`, and a player's game build from
  the filtered one (5 min 24 s). Not run on GitHub yet: the user enables Actions with `contents: write`.
- **fix/display, merged 2026-12-04** ([branch-display.md](branch-display.md)): TotK draws at the Output resolution and
  the screen's shape (`host/totk_display.c`, 37 sites: `totk.canvasSize`, `totk.sceneSize`, `totk.windowSize`, four
  camera aspect sites, two field of view sites with Vert+ on by default, 28 full-map bounds), its HUD and menu layouts
  rewritten for that shape (`host/totk_layout.c`, a port of TotK Recomp's `ultrawide_layout.py`, through `nn_fs.c`'s
  `hos_ultrawide_redirect`: 475 edits of `Common.Product.140.Nin_Ounce_NVN2.blarc.zs`), and its 3D at the Render
  resolution row's share (Auto: the game's 3/4 and its dynamic resolution; `HOS_TOTK_SCENE_PCT` 25-200). Runs: 21:9
  and 32:9 undistorted with the HUD at the edges, 4K at 100 % with the game's HeapDef. Left: the dynamic-resolution
  controller (`fixres`), live resolution changes, 2560x1440 post-process targets at 4K, the quality sets (`cascade`
  and `grass` worth porting).
- **fix/camera, merged 2026-12-04** ([branch-camera.md](branch-camera.md)): Mouse camera Native in TotK turns the
  game's own camera angles, 0.08 degrees a count, no dead zone or acceleration (`host/totk_camera.c`, 16 `totk.*`
  sites in their own block): the field orbit (run camera-1), the bow's aim (camera-2), the Purah Pad camera, the
  ability camera (placed, not seen in a run); the mouse enters TotK's camera input after the stick's dead zone and
  curve (`totk.cameraInput`, `f_808fd6c4`), so every other camera takes it as a linear stick share. Sensitivity and
  inversion apply; the stick path with Native off (camera-4). Not ported: Ultrahand's held-object input and shake (since ported: fix/handmouse), the
  orbit's distance fix, direct degrees for the scope, horse, lock-on, climbing, surfing and dialogue cameras,
  `camera_speed.c` (it rewrites a RomFS pack).
- **fix/qa, merged 2026-12-04** ([branch-qa.md](branch-qa.md)): coverage from the test save (runs qa-1 to qa-8): each
  slot loads; abilities' views, bow, fused arrows setting grass alight, throw, melee, climbing, night, sky islands,
  inventory, map, Compendium, a manual save with its thumbnail; 3 min of input in the shrine with no fatal, 60 fps, host
  memory flat at 6,664 MB. Audio: only the I3DL2 reverb, Aux and the boot limiter are ever attached. Not reached:
  Ultrahand on a real target, enemies, bomb flowers, ice and shock, the paraglider, swimming, rain, cooking. The host
  answers `nn::swkbd::ShowKeyboard` (`host/nn_swkbd.c`: `HOS_SWKBD_ANSWER`, else the game's initial text, else
  "Horse"; a horse's name, not reached). Its Blood Moon hang was the movie decoder fix/movies fixed (its branch
  predates that merge).
- **The first parallel round, merged 2026-12-04** (each branch's page has the addresses, runs and leads):
  - **fix/prepare** ([branch-prepare.md](branch-prepare.md)): a prepared build was wasted: the builder's `game` command
    set no `LONGSHOT_SHADER_STORE`, so the game opened another store than the one the preparation wrote and translated
    in play. `game_cmd` now calls `build_driver::shaders::configure_store` (43,441 programs loaded, 0.2-0.5 s before the
    title). TotK prepares the pipelines this PC's play recorded: each build gathers the game folder's
    `cache/longshot_pipeline_states.bin` (and `LONGSHOT_PIPELINE_STATES`'s files; `0` none) into the builder's cache,
    `pipeline_states/6fc84352f8ff2990/played.bin`, and ships it as `longshot_pipeline_states_shipped.bin` (never in
    git). Continue into the shrine: unprepared 12 frames over 100 ms, worst 2.8 s, 6,843 draws left out, 44.6 s before
    the title; prepared with a list of 740: 1, 0.36 s, 140, 0.2 s (the driver's own cache, shared, was warm after the
    first run). Ruled out: Compile shaders All (the preparation runs outside the sandbox, AMD keeps another driver cache
    for the confined game: none of it reaches play), graphics pipeline libraries (10-12 min first start), predicting
    pipelines from the archives, a background pre-compile. Left: never-seen pipelines (the opening made 1,044 in play,
    frames to 1.6 s): a scripted tour, or the preparation inside the game's AppContainer; about 133 programs a first
    session not in the census; a 300 ms hitch at the title in every run.
  - **fix/hostfeat** ([branch-hostfeat.md](branch-hostfeat.md)): RomFS mods apply (run hostfeat-2: a mod's title
    texts); the size table fitted and served is the Switch 2 one (`...Nin_Ounce_NVN2...`; Longshot fitted the Switch 1
    one, which the game never opens), pack members raised, new files estimated by TotK's own measurements; HD texture
    packs need no heap growth (`Product.Nin_Ounce_NVN2.HeapDef`'s TextureHeap is 4,587,520 KiB); an ExeFS patch for
    another build is refused with its build named (a 1.4.3 one told its offsets are Switch 1's); nn::nfp's activate and
    deactivate events, `HOS_NFP_TAP`; play time per profile in `saves/modstore/playtime.txt` (`host/playtime.c`, log
    only); cheats load (`cheats/6FC84352F8FF2990.txt`); Discord shows the version alone. Left: quick save and load
    (fix/quicksave), 1.4.3 layout mods' Switch 1 files (reported, not served).
  - **fix/movies** ([branch-movies.md](branch-movies.md)): TotK's movie shim (subsdk0 `multimedia_compat_nx`) clears
    the SDK 20 decoder's submission-ready event itself (its adapter thread `0x83c5a690`, and before each submission
    `0x83c6b058`), and the host signalled it once, before Start: the decoder never got input. `host/nn_video.c` now
    gives one credit per submission (the first at `Start*Decoder`), refuses no submission (the shim drops a refused
    sample, and libavcodec then rejected every frame to the next key frame: the blocky stretches), leaves out
    Longshot's catch-up and hold for these decoders (the shim takes pictures up to 8 ahead and paces them), and
    submits the end of stream once. VP9 1080p through the static libavcodec at 2.9 ms a picture; the sound is Opus
    through `nn::codec`'s hardware Opus decoder. The game presents at 30 fps while a movie plays (not compared with the
    console). Not tried: a second movie in one run. `HOS_VIDEO_LOG` logs which holder wakes a WaitAny over the
    decoder's event and who clears it.
  - **fix/realtime** ([branch-realtime.md](branch-realtime.md)): the site table supports another game's build by its
    own entries alone (`[[game]] build = "6fc84352"` in `game/sites/sites.toml`; a `totk.<word>` row and its
    `site_owners.txt` line add a site; `longshot-builder dev sites --image work\build\image --tables game` checks
    placement; host C asks `game_site_placed(name)`; `docs/dev/reference/hooks.md`, "Another game's build"). Built-in
    mods without TotK entries are held (camera-centering, shadows, sprint-walk, text, voice-language, widescreen).
    `host/totk_frame.c`: the real-time step (`totk.frameStep` at `f_803783c0+0xa8`, `totk.globalRatio` at
    `f_82c3dc98+0x64`, by the value `frame.vsyncs`), the equipment cooldown (`totk.cooldownFloor`, `f_80590ea0+0x22b8`)
    and the trampoline test (`totk.bounceTest`, `f_8046c364+0x1ac`, scaled to the Switch 2's own 60 fps). The stuck
    interval 2 of next-steps 1.1 was not reproduced: the one listener in play (`0x80b77968`) never vetoes, and the
    negative GPU end is ignored (the controller takes the larger of CPU and GPU). Not found: the charged-spear hit
    list, climbing speed, the cloth clock (fix/realtime2).
  - **fix/shaders** ([branch-shaders.md](branch-shaders.md)): the Ampere lowering takes F2F with an F64 side (`0x310`),
    DMUL/DADD/DFMA, SGXT by register (`0x21a`), LEA with a constant and no carry (`0xa11`), VOTEU under a uniform guard
    (`0x886`), TLDS of R+B or G+B, and masks BRA's hint bits 32-33 (the 14 "no EXIT" programs were cut at such a
    BRA). The preparation: 707 failed before, 0 now. Offline loop: a `-Prepare` build with `RX_VK_DUMP_FAILED=<work
    folder>`, then `python -I scripts/lower_test.py <folder>`. F64 is used where the GPU has `shaderFloat64` alone
    (8331ed58).
  - **fix/world** ([branch-world.md](branch-world.md)): the slots and how to reach them (`22:A,26:A` lands on "Load
    save data?", `29:B` back to the list, one `DOWN/300` a slot); the surface, the Depths, the maps, save thumbnails
    and fused weapons' icons right; the GPU-written grass map read back works as far as screenshots tell. Open world
    at 2560x1440 internal: 60.0 fps standing (1% low 57.9), hitches from cold pipelines; the game's CPU work 4-9 ms a
    frame (a limit near 140 fps). `mkwvk_texture_decode` reads the Switch 1 GOB with `MKWVK_TEXTURE_DECODE_NX`; a
    multisample Downsample is resolved then blitted; a ReportValue in a render pass leaves it open (TotK calls
    neither in the world).
  - **fix/input** ([branch-input.md](branch-input.md)): TotK imports 51 hid functions; `GetKeyboardState` and
    `GetMouseStates` answer "none connected" (TotK never calls them); scripts hold keys and move the mouse
    (`KEY_<name>`, `MX=`, `MY=`, `HOS_INPUT_DEVICES=script`) through the real bindings, with the player's devices left
    out; Mouse camera Native acts as the stick in TotK; the menu logs each close's cause; script mods are held by
    their own sites (`system/text`). Then on main (05a36422, the user's choice): the face buttons go by their letters
    by default, the Xbox / PC preset.
  - **fix/dlss** ([branch-dlss.md](branch-dlss.md)): TotK loads all 58 NVN DLSS procs and calls none; it draws native
    1440p with no temporal pass. The procs now answer that no network can be made (`host/nvn_dlss_hdr.c`; the generic
    answer said 1 to `nvnDlssNetworkInitialize`). HDR: told HDR10, TotK draws PQ into RGB10A2 and sends nn::vi layer
    metadata (paper white 200, peak capped at 700), kept and logged now; `HOS_VI_HDR_REPORT=1` shows the path on an
    SDR display. The hdr mod's curve patch is OoT's build alone.

- **fix/pacing: TotK at 60 fps, interval 1** (runs p0-off, p1, p2 of its worktree, profile from the pristine test
  save, Continue `22:A,26:A,30:A`). Since 784bf158 TotK was shown at the interval it asks for, and it asked for 2:
  30 fps at the right speed. The cause was the host's pacing sleep, not the game.
  - TotK's frame (main `0x803b5370`, run once a loop by `0x80bee57c` through the vtable at `0x83ab38e8`, slot +0xe0
    `0x82c3dc98`) calls vtable +0xf0, +0x70, +0x120 (`0x803d57a8`: nvnWindowAcquireTexture at `0x803d586c`, window
    `[obj+0x168]+0x70`, sync `+0x78`), +0xe8, then takes its CPU time `+0x130 = GetSystemTick - [+0xf0]`
    (`0x803b5478`), then vtable +0x110 (`0x806cdfac`): nvnSyncWait on the acquire's sync (`0x806ce054`) and on the
    frame's GPU sync (`0x806ce088`), the GPU measure (+0x118, `0x82c3df24`: `+0x138` = ConvertToTick of
    nvnDeviceGetTimestampInNanoseconds (GOT `0x83ad3768`) of the frame's end report, minus `[+0xf0]`), and stamps the
    next frame's start `+0xf0` after those waits (`0x803b54b4`).
  - The present-interval controller (`0x82c3e114`, object at frame+0x250, made at `0x80c2c3b8`): minimum 1, maximum 2,
    biases 0.05, raise after 3 frames (+0x10 2), hold 6 (+0x14). Interval = trunc(max(+0x130, +0x138) * 60 / freq +
    0.05) + 1, so a frame of 15.83 ms or more counts as 2. It stores the interval (+0x40, frame+0x88), 60 / interval
    (+0x50, frame+0x2a0) and calls nvnWindowSetPresentInterval (GOT `0x83ad3978`) at `0x82c3e2a4`.
  - Longshot slept for the pacing inside nvnWindowAcquireTexture and handed back a signalled sync, so the 16.7 ms (33.3
    ms at interval 2) fell inside +0x130. Run p0-off (the old behaviour, `HOS_VI_ACQUIRE_SYNC=0`): "frame work 33.0-33.6
    ms ... interval 2", 30.0 fps. The fix (`host/nn_vi.c` `hos_vi_acquire_on_sync`, `host/nvn_native.c`): for TotK the
    acquire returns at once, its sync holds the time the texture is free (`SYNC_DISPLAY`), and nvnSyncWait on it sleeps
    until then, where the console's display wait is. A second acquire before the wait is paced at the acquire (logged
    once; never seen). Runs p1 and p2: "frame work 1.0-4.8 ms, GPU end -10 to -15 ms after the frame's start, interval 1
    (1 to 2), step 1/60 s, global ratio 0.500", 60.0 fps (299-301 of 300 presents in 15.5-17.8 ms) from the save's load
    to the end, with Link walking; p2 has no interval change at all, p1 (cold shaders) one 1 -> 2 -> 1 during boot.
    The GPU end is negative because the replay's counter timestamps run at 0.1 times the clock from the last present
    (`gpu/vk/vk_replay.cpp`, NOP_REPORT_COUNTER).
  - The vi log's 5 s lines add "vi: the game's controller: ..." for TotK (the frame object from x19 at the acquire,
    lr `0x803d5870`).
  - TotK Recomp's sets for these sites, on the Switch 2 build. `fps60` (lower the minimum) is not needed: the minimum
    is already 1; its clamp is `0x82c3e1a8 cmp w10, w8` / `0x82c3e1ac csel w10, w8, w9, lt`. `realtime`: the
    frame-step producer is `0x803783c0`, the multiply `0x80378468 fmul s8, s0, s1` with s0 = 60.0 / frame+0x2a0
    (`0x8037842c` ldr, `0x8037845c` fdiv) and s1 = 0.5 when frame+0x224 bit 0 is set, else 1.0 (`0x80378464` fcsel);
    the frame object there is `[[x0+0xa8]+0x20]`. The global ratio is stored at `0x82c3dcd8`-`0x82c3dd00`
    (60 / frame+0x2a0 * 0.5 to `0x83b8c438`); its readers go through GOT `0x83ad53a8` (`0x8080fc0c`, `0x828d0860`,
    `0x828d11fc`, `0x828d1298`, `0x828d1374`).
  - Checks: `run_all --changed main` 77 passed, 1 failed (`test_parity_gates`, older), 9 skipped; the pacing fixtures
    with both compilers. `test_continuous_fps_cap`, `test_frame_rate_cap_30` and `test_pacing_policy` failed on main
    since 784bf158 (no `hos_game_is_totk` in their fixtures) and pass again.

- **Merge and verification, 2026-12-03.** `fix/textures`, `fix/host`, `fix/gates` and `fix/audio` merged into `main`
  in that order (`git merge --no-ff`), each without a conflict (textures and gates both change `host/nvn_native.c`, in
  different functions). After each merge the builder (when Rust changed) and the game were rebuilt and run once: `mt1`
  (title right), `mh1` (Continue loads, `threads: 6 cores`, `tier 0`), `mg1` (title; the five held mods, scene not
  watched), `ma1` (opening: no stub line, the light limiter added and removed after 9 frames, voice biquads set, level
  -28 to -41 dBFS, 0 clipped). Fixed on the way: the switch table lacked `HOS_TOTK_NX_GOB` and `HOS_NVN_LOG_PACKAGED`
  (`tests/test_switch_table.py`); `test_video_input_limit` did not cut `ready_event_for`, which fix/host's SDK 20 event
  goes through; `test_fs_save_commit`'s stand-ins lacked `hos_program_id` (already failing before the merges). Checks:
  `run_all --changed eda24663` 327 passed, 1 failed (`test_parity_gates`, older), 20 skipped; `cargo test --release`
  of `build-driver`, `build-assets`, `site-table`, `api`, `game-core`, `longshot-game`, `sysmod-scene`, `sysmod-hdr`
  all pass. The verification runs (the final build, 662 HLE, 59 OS-facing imports stubbed):

  | Run | Profile, input | What it showed |
  |---|---|---|
  | `v-title`, 50 s | `profile-m1` | the title right at 1,200 presents (logo, banner, mural, menu; the green brush strokes smooth); 2,760 presents at 60 fps, no fatal, no stub line |
  | `v-open`, 110 s | `profile-nosave` (empty) | Zelda under the castle at 2,400, the first gameplay at 3,000 (Link on the stones, hearts, Move / Controls / Camera), right; 6,480 presents at 60 fps, up to 1,383 draws a frame, 106 programs, 0 failed |
  | `v-cont`, 100 s | `profile-totk` (pristine), `HOS_INPUT_SCRIPT=22:A,26:A,30:A`, `HOS_INPUT_FRAME_CLOCK=1` | "Load save data?" for Yamiyo Shrine at 1,800, the shrine drawn from 2,280 on (Link, shield, HUD), 4,290-4,333 draws and about 860 passes a frame, 60 fps to 5,880 presents; `threads: 6 cores`, `tier 0`; audio -40 dBFS, 0 clipped; no fatal, no stub line. The pristine save was put back after it |

- **fix/textures: TotK's textures are in the Switch 1 GOB** (merged; runs t1-t6, o1, g1-g3 of its worktree). TotK copies
  its Switch 1 files' texels into the textures' storage as they are, in the Tegra X1's GOB, and Longshot read every
  block-linear storage in the Switch 2 GOB (offset bits 5 and 6 exchanged). The fix: `nvn_texdesc` has a bit `nx_gob`
  (`gpu/render/rx_nvn.h`, in the swizzle field's spare bits, no size change), set at `nvnTextureInitialize` for every
  block-linear TotK texture (`host/totk_textures.c` `totk_texture_made`, gated on `hos_game_is_totk()`). The renderer
  puts it in the image's key (`gpu/vk/vk_texture.cpp` `texture_get`: the cache key's layout bit 8, the fast lookup's
  `tile_h` bit 7) and reads or writes such a storage in the Switch 1 GOB: the GPU unswizzle and the two ASTC passes
  (`native_tiling` 0), the CPU unswizzle (`unswizzle_upload`, `texture_tiles::unswizzle`, `texdecode::deswizzle` with
  `nx`) and the write-back swizzle (`texdecode::swizzle` with `nx`). Nothing is converted in guest memory.
  `HOS_TOTK_NX_GOB`: 0 none, 1 only textures made with a packaged layout, 2 every block-linear one (TotK's default).
  - What TotK passes: 459 textures on the title are made with `nvnTextureBuilderSetPackagedTextureLayout`, **none with
    packaged data** (the game writes the texels itself, before `nvnTextureInitialize` for most, after it for 41).
    Layout bytes `[log2 block height, 0, 0, 0, 7, 0, 1, 0]` (the BNTX's `textureLayout`, `textureLayout2` 0x10007),
    flags 0x4. Another 605 textures (the world's TexToGo, the title's mural among them) have no packaged layout; render
    targets are flags 0x8. Nothing in a description separates Switch 1 data, so the whole game runs in the Switch 1
    GOB: with only the packaged-layout ones (t3) the mural stayed blocky. Offline, all 1,536 BNTX textures of the
    upgrade pack's UI have the target `NX  ` and `textureLayout2` 0x10007 (Switch 1 tools); no Switch 2-native texture
    was found. TotK's sdk names an NvRm attribute `ForceTegraRawSwizzling`.
  - The green jagged lines over the title were the title's effect textures (RGBA16F, odd sizes, loaded by
    `EffectResLoadingThread`) read in the wrong GOB: a frame dump (t6, step 313) showed them enter with the effect
    draws. They are now smooth brush strokes; still a flat bright green (HDR values up to about 9.9).
  - Four NVN procs added (`host/nvn_native.c`): `nvnCommandBufferReportValue` (a 4-byte `NOP_CLEAR_BUF`),
    `nvnCommandBufferDownsample` (a linear `NOP_COPY_T2T` of level 0), `SetColorReductionEnable` and
    `SetColorReductionThresholds` (no-ops); TotK called none of them in any run (first calls are logged).
  - Checks: `test_texdecode_swizzle` adds 768 Switch 1 layouts; `test_texture_tile_upload` both GOBs.

- **fix/host: host calls TotK needs around a save, cores, movies** (merged; runs h1-h9 from the test save).
  - `host/nn_fs.c`: HLE `GetSaveDataSize`, `GetSaveDataSizeMax` (both 0x6760000 bytes, journal 0x2c000) and
    `ExtendSaveData` (raises the size told); as lifted SDK code they reach the file-system proxy and abort on its empty
    reply. **Not reached in any run** (Continue, a manual save, a new game): their only caller, main+0x207ed68
    (`0x8209ed68`), is slot 0x110 of the vtable at `0x8384a9b0`, a flow node registered by hash `0xe3ff6789` (outputs
    "Success", "Failed") that makes the "savc" cache storage, compares the save's size with its maximum and calls
    `ExtendSaveData` on a difference. Which flow runs it (a Switch 1 save's upgrade, the upgrade pack's first start,
    Zelda Notes) is not known; with equal sizes it takes its Success path.
  - `host/mkw_glue.c` `hos_game_cores`: 6 for TotK (main.npdm cores 0-5), so `GetThreadAvailableCoreMask` is 0x3f and
    Havok's `hkHardwareInfo` (main+0x11bff28) counts 6 workers. `host/nn_applet.c` `GetCurrentGraphicsScale`: tier 0
    for TotK (TotK maps 1 and 2 to a byte of its render settings, anything else to 0, main+0x2c1dd98). The 40 stalls of
    run h1 were its first start translating every shader (h2, warm cache: none).
  - `host/nn_video.c`: the SDK 20.5.22 `nn::codec` calls TotK's movie shim (subsdk0 `multimedia_compat_nx`) makes for
    VP9, VP8 and AV1 (`Initialize*Decoder` without an output mode, `Calculate*DecoderWorkBuffer`,
    `Get*DecoderSubmissionReadyEvent(SystemEventType**, decoder)`, `MakeDecodeImagePreference(..., CodecMode)`,
    `InitializeDecoderImagePool(..., CodecMode)`, `GetDecoderImagePoolNativeImageHandle`); an SDK 20 preference sizes
    a non-RGBA pool as NV12 (w*h*3/2), not 4 bytes a pixel (OoT's SDK 22 path unchanged). `build-driver/src/hle.rs`
    `KEEP_LIFTED`: `nn::movie::Initialize`, `IsInitialized`, `Finalize` run as the SDK's code (the stub allocated no
    TLS slot, and the SDK's MediaExtractor then used slot 0: the h6 crash about 25 s into a movie).
  - TotK's movies: main's player (`0x82c4470c`) makes a 0xaa00000-byte heap, a `movie::Extractor` and, per VP9 track,
    `movie::Decoder(3, format 4, mode 1)`, then Configure (`DecoderAdapterImpl<VideoDecoder, VideoFrame>`, subsdk0
    `0x83c5ba78`), which sizes its memory from `CalculateDecoderImagePoolBuffer` and allocates input buffers of w*h*3/2
    from the same heap (at 4 bytes a pixel they did not fit: result 17). A failed Configure deletes the decoder and main
    writes through the renderer it never made (the write to guest 0x198 of runs h3-h5). Pictures are read back with
    `ReadDecoderOutputImageNv12`. **Left**: after `StartVp9Decoder` nothing feeds the decoder (no
    `SubmitVp9DecoderInputBuffer`; the extractor thread did open the .webm), so the memory's loading screen stays. The
    client gets an input buffer only when the adapter's count at +0x528 is above 0
    (`DecoderAdapterImpl::AcquireInputBufferIndex`, `0x83c5c2c0`); the adapter thread adds one each time the holder at
    +0x330 fires, the holder made from `GetInputReadyEvent`, i.e. our submission-ready event (signalled at creation).
  - Tools the branch used (copied to `work\branch-tools\host-dis\`, not committed: they read
    `work\build\image\image.bin` and `image.json`): `dis.sh <addr> [bytes]` (a slice of the image disassembled with
    MSYS2's `llvm-objcopy` and `llvm-objdump`), `plt.py` (the symbol a PLT stub reaches), `modplt.py`, `callers.py`,
    `callers_mod.py`, `adrp_page.py`, `xref_global.py`.

- **fix/gates: Longshot's Ocarina of Time assumptions gated off for TotK** (merged; the rows are
  `notes-oot-assumptions.md`'s). B10: `site-table` `load` gives `None` as soon as the core has sites and none names
  the build, so no core site is searched by signature in an unnamed build. Mods: in a build the tables do not name, a
  native system mod is held when its manifest lists a site or its own `sites.toml` defines one (`api::loader`
  `native_not_here`): camera-centering, shadows, sprint-walk, voice-language and widescreen are held ("not available
  for your game version"), the other 29 start. H4: the shadow bucket's Auto is 384 in OoT alone. H5:
  `HOS_SCENE_RGBA16F` on by default in OoT alone, and the hdr mod's RGBA16F wish reaches the host only where
  `render.sceneFormat` is placed. H6: OoT's clock-read return address only in OoT's build. H9: `game_wide_picture` is
  0 where `wide.outSize` is not placed (TotK keeps its 16:9 picture whole on a wider screen, run gates-wide). Scene mod:
  OoT's world program watched in OoT's build alone. LensEyePass: only in OoT or an unknown build; the renderer learns
  the build from `MkwVkHost.game_build` (`MKWVK_API_VERSION` 89). B14, B15, B17: the texts, button prompts and pipeline
  lists are made for OoT's build alone (the TotK finish has no warning now). B16: the census reads no
  `.Nin_NX_NVN.` file.
  - The 707 failed programs of the shader preparation (23,941 programs from 27,984 stages, 48.7 s) are **not** Switch
    1 stages: the 1,608 Switch 1 archives hold no stage with code. Each failing stage was traced to its archive by a
    census per file with the renderer's `code_key`: all 275 the preparation names are in `.Nin_Ounce_NVN2.` archives
    (`Shader/material.Product.140.product` 74, `cave_quadmesh` 21, `tree` 11, `cave` 10, `cave_variations` 3 bfsha, and
    many `Effect/*.esetb.byml`: wooden boxes, rafts, wagons). Eden's `LowerToMaxwell` refuses them (next step 3).
  - Side effect: the gates build with shader preparation copied its program cache (`spirv.pack.programs-fbec5445a3fc26ae`,
    101 MB, and `spirv.zidx`) into the builder's shader store under the real `%LOCALAPPDATA%\Longshot\shaders`: a build
    with preparation from an agent's shell wants `LOCALAPPDATA` under `work\` too.

- **fix/audio: TotK's audio effects** (merged; runs base, fx1-fx3, save1, save2). The host stubbed 65 of TotK's
  `nn::audio` imports, all effect calls; now all are HLE functions (`host/nn_audio.c`, "the SDK's other effects" and
  "other effects") over the DSP of TotK Recomp's `runtime/audio_effects.c` (delay, standard reverb) and
  `runtime/audio_mixer.c` (light limiter, biquad, buffer mixer) in `host/audio_effects.c` (MIT, notices kept, a
  paragraph in `host/PROVENANCE.md`). Each effect keeps the wire parameters the Switch 2 SDK's setters write, read from
  TotK's own sdk module with `dev disasm` (details in `host/nn_audio.c`'s comments). `RequestUpdateAudioRenderer` hands
  them to the mixer, which runs each effect on its mix in the order they were added, among the I3DL2 reverbs and Aux.
  An effect call on an object without the host's handle keeps the old answers (a game that never calls `Add*` runs as
  before). Switches: `HOS_AUDIO_LEVEL=1` (every 5 s the mix's RMS, peak, clipped samples and each effect's frames),
  `HOS_AUDIO_NO_EFFECTS=1` (the new effects passed through). Test: `tests/test_audio_effects.py`.
  - In the game: at boot TotK adds a light limiter to its final mix (6 channels, threshold 0.708, gains 1, attack 0,
    release 2 ms, look-ahead 4 of at most 9 samples, mode 1); at the first present its audio framework's deferred detach
    (`0x80c0db40`, slot 0x50 of the vtable at `0x83a790f8`) disables and removes it, as it did with the stubs. The
    voice biquads (one-pole low passes) now filter the voices; before they were dropped. Opening: RMS -28 to -44 dBFS,
    peaks to -7 dBFS, 0 samples clipped; the world from the test save: RMS -36 to -45 dBFS.
  - The delay, standard reverb, biquad filter effect and buffer mixer were **not reached** in any run: TotK builds them
    from its sound data by name (an effect builder whose vtable is at `0x83ad6578`; presets with keys `DspDelay`,
    `DspBiquadFilter`, `EarlyMode`, ...; the toolkit's wrappers `0x829a21d4` buffer mixer, `0x829a25e8` delay,
    `0x829a2d34` reverb, `0x829a30c8` biquad, `0x829a31ec` limiter), and neither the opening nor the shrine attaches
    one. They are checked by the unit test only. `GetLightLimiterChannelStatistics` and the float
    `SetBiquadFilterParameter` are not TotK imports and not implemented. A dump (`HOS_AUDIO_DUMP`) must be in
    `work\user\logs\` (the sandbox).

- **Run `m2b`, 2026-12-03** (the host changes below, profile `profile-m1` with the opening's save, 120 s, stopped by the
  cap): 6,960 presents at 60 fps, no fatal; the title screen from about 1200 presents on, waiting for input, "ZELDA, Nintendo Switch 2 Edition" with Continue, New Game, Options, amiibo and ZELDA NOTES
  Setting; the logo, the mural and the menu's frame are scrambled in blocks (the texture layout, above). The log has
  `oe: SetGraphicsTargetFrameRate(60)`, `fs: the save data of application 01007ef00011e000 asked: none`, `ro:
  RegisterModuleInfo` / `ro: LoadModule: no module is loaded`, `porter: Environment::createInstance: Zelda Notes is
  off`; the imports still stubbed are the audio effects only (`SetDeviceOutputVolumeAutoTuneModeEnabled`,
  `SetVoiceBiquadFilterParameter` with `TBiquadFilterParameter<short>`, the LightLimiter family).
- **Host changes for TotK** (all reached in run `m2b`): `hos_game_is_oot()` and `hos_game_is_totk()` beside
  `hos_game_is_mkw()` (`host/hos_main.c`, whole build ids); `host/totk_porter.c`: `nn::ro` loads no module but
  succeeds (`GetBufferSize` 0x1000, `LoadModule` 0: TotK aborts on a failure), and the 29 `porter::global::*` imports
  answer as an offline console with no linked account (instance() returns a zeroed object of 0x200 bytes in guest
  memory, never NULL; Messaging's +0xc0 is -1, else main `0x81dab1a0` writes through a null pointer; not authenticated,
  no messages, the store fails); `nn::oe` `SetGraphicsTargetFrameRate` (told), `GetPreviousProgramIndex` -1,
  `TryPopLaunchParameter` none, `SetUserInactivityDetectionTimeExtendedUnsafe`; `account::PopOpenUsers` 0;
  `nifm` offline; `prepo` `AddInternetConnectionStatus`, `RequestImmediateTransmission`; `nfp::GetState`;
  `nn::fs` `IsSaveDataExisting` / `MountSaveDataReadOnly` answer no save for another application (the id compared
  without its top byte and low 12 bits). Before it, TotK's prequel check mounted its own save as Breath of the Wild's
  (`fs: mounted prsv: -> ...\save\5a3c...0001` in the M1 run).
- **Run `m2a`, 2026-12-03** (the jump-table fix alone, profile `profile-m1` with no save, 150 s, stopped by the cap):
  8,640 presents, 60 fps from the first 30 s on, no fatal. What the screenshots show: "The Legend of Zelda" (300
  presents) and "Tears of the Kingdom" (600) on black, then, with no save, the opening cutscene under Hyrule Castle (Link
  and Zelda on the stairs, Zelda's name card) and the first gameplay with the Move / Controls / Camera prompts and the
  hearts, Link standing (no input). Up to 1,400 draws, 160 passes a frame; 498 pipelines, 542 textures (1.4 GB); heap
  8,638 MB, as in M1.
- **Fix: the jump table at 0x8010d334** (`builder/crates/cfg/src/table.rs` `Bounds::end_block`, commit `0b153b3b`). The
  first diagnosis (in this page after M1) was wrong about which table: 0x8010d4c8 is case 10 of the table at `0x82eac88a` of the BR at
  `0x8010d334`, not of the hoisted-base table at `0x8010d114` (that one was found, its 29 targets right). The switch at
  `0x8010d320` (`adrp x9; add x9, #0x88a; adr x10; ldrh w11, [x9, x8, lsl #1]; add; br x10`) indexes with a byte
  loaded at `0x8010d2a0` and is reached by a B.NE from `0x8010d2ac`; no compare bounds it (the table has 11 entries,
  up to the next table at `0x82eac8a0`). The window's "general bound", kept across block ends, came from the earlier
  switch's `cmp w8, #7; b.hi` at `0x8010d2f8`, before a BR and a B: 8 entries read, cases 8 to 10 missing. The general
  bound is now forgotten at a B, RET or BR. Over TotK's image (`dev discover --tables`, before and after): 21 tables
  grow, 2 shrink (both over-reads: `0x83dec83c` 12 to its real 4, `0x801a003c` 1025 to 256 byte entries, its real
  bound 6 is a compare outside the window), none lost; test
  `a_compare_before_a_block_s_end_does_not_bound_the_table_after_it`. (`cargo test -p cfg`'s doctest step fails with
  no doctest output on this PC, before and after the change; the unit and discovery tests pass.)
- **M1 build, 2026-12-03** (Ryzen 9 9950X3D, 32 threads, 32 GB, NVMe; first build, nothing cached): read 0.4 s, lift
  2.8 s, compile 181 s (876 units, 31 jobs; compilers' time summed: host and game 2,946 s, renderer 460 s), the game's
  Rust 175 s (beside the compile), finish 1.5 s: **3 min 6 s** in all. `longshot-game.exe` 573 MB, `longshot_vk.dll`
  14 MB. The romfs index: 305,872 files, 18.1 GB, read in place from the .nup (19 s, beside the compile).
- **The image**: 4 modules (rtld at `0x80000000`, main at `0x80020000`, subsdk0 at `0x83C50000`, sdk at `0x83D90000`),
  77 MB, 742 hooks; 29 unresolved imports (main's imports of `libPorterDll`, the Zelda Notes module TotK loads with
  `nn::ro`, which the image does not hold). The host: 531 HLE functions, 22 NVN functions routed, 160 OS-facing imports
  stubbed; 15 HLE functions of the host have no import in TotK (newer `nn::codec` and `nn::audio` overloads).
- **The lift**: 277,036 functions, 13,762,377 instructions (the four modules), 3,227 jump tables, 386 units (5.6 GB of
  IR, the largest unit 34 MB); with `LONGSHOT_KEEP_IR=1` every unit was lifted in 8.6 s, 32 functions split into 150
  pieces, and **no instruction the lowering does not do** (no "lowering does not do" line): pointer authentication, LSE
  atomics and `ldapr` all lift. 6 functions edited, all the host's libc entry hooks (memcpy, memmove, memset, strlen,
  memcmp, strcmp); **no hook site placed** and the built-in mods' sites left out, as TotK's build is in no site table
  (`site_table::load` gives `None`: the core's required sites have no entry for 6fc84352 and no signature found).
- **Fix: the program, not the add-on** (`game-files/src/nup.rs` `Nup::pick_title`). TotK's .nup holds two titles of
  version 0: title 0 `0400F2C0115B6001` (exefs and the whole romfs, 196 KB of metadata with its name and icon) and title
  1 `0100F2C0115B7001` (no exefs, a romfs; its record's u32 at +0x18 is 2, the program's 0). `pick_title(None)` took the
  newest title, ties to the last, so the add-on: hence "no exefs/main". It now takes the newest title whose exefs holds
  a file (`Nup::is_program`); `Nup::add_ons` lists the romfs-only titles for the host's `MountAddOnContent` later. OoT's
  base plus update still picks the update.
- **Fix: two supported builds** (`game-files/src/checks.rs`): `SUPPORTED_BUILD` became `SUPPORTED_BUILDS = [TOTK_BUILD
  "6fc84352", OOT_BUILD "e0f3ccfa"]` with `is_supported`; `check`, `exefs_problem`, `check_supported_build` and the read
  stage (`build-driver/src/read.rs`) take either. `check --game <dump>.nup` now says "This is the version Longshot
  supports (build 6fc84352)."
- **OoT-only finish steps, harmless on TotK**: the texts step rewords 0 languages (TotK's `Mals/*.Product.142.sarc.zs`
  have none of OoT's strings); the button prompts are not made (no `Font2/Scalable/External.Nin_Ounce_NVN2.bfotf.zs`),
  a warning at the finish; the shader list reads TotK's archives (23,943 programs from 27,986 stages; one `rouleau`
  container "NDSR" skipped). Nothing was gated for M1; since fix/gates they are made for OoT's build alone.
- **The first run**, 2026-12-03, 47 s (AMD RX 9070 XT, driver 26.11.2): `_init_libc0`, `nnosInitialize`,
  `nninitStartup` (TotK's memory profile: program 81 MB, 10.3 GB available; host heap 8,638 MB), main's `DT_INIT`,
  subsdk0's, sdk's, `nnMain`; `fs: mounted content` (the romfs, read in place from the .nup); the NVN device (the native
  layer's 429 procs), a texture pool of 33,068 descriptors, a window of two 3840x2160 textures; the audio renderer
  opened; frames presented over the last 16 s or so (182 at 31 fps, then 59.7 fps, 780 in all), then the fatal jump
  above. Imports it called that the host lacks: `nn::ro::ProtectRelro`, `nn::oe::SetGraphicsTargetFrameRate`,
  `nn::oe::GetPreviousProgramIndex`, `nn::account::PopOpenUsers`.
