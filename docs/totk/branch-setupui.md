# Branch fix/setupui: the setup's windows

What a player does in the setup program (`TotK-NS2E-Setup-<version>-windows-x64.exe`), without a command line. No game
was run and no vendor's file downloaded on this branch; the windows were drawn to PNG (`cargo run -p ui --example shots
-- work/ui-shots`), never opened. How it works: [build.md, The setup](../dev/reference/build.md#the-setup).

## What was missing, what is there now

| Gap (main, `e6c7f1975`) | Now | Checked by |
|---|---|---|
| The first run asked for the `.nup` in a bare file dialog; a wrong file was said after the build began | One window; the file is checked as it is chosen or typed; a lone `.nup` beside the program is found | PNGs |
| Upscalers only by command line | Three ticks, the one for this PC's card marked, the maker's licence to read and accept at the tick, nothing ticked by itself | `nothing_is_ticked_or_accepted_but_by_the_player`, PNGs |
| A download that failed stopped the build | Left out and named, three tries, resumed, proxy, files added by hand (Longshot `bf85e96d3`) | build-driver's `runtimes` tests, with made-up servers and files |
| The game was built wherever the download lay | The player picks the folder; it is judged at once; the program copies itself there | `each_folder_that_can_t_hold_the_game_is_refused_in_words`, `an_update_puts_the_program_in_and_leaves_everything_else_as_it_was` |
| A new version started from Downloads began a second game | The game set up before is found and updated in place; an older program says so | `a_folder_with_other_things_gets_a_new_one_in_it_and_an_earlier_setup_is_found`, `releases_compare_by_their_numbers` |
| Portable only by a file made by hand | A tick, in the first window and in the options; the upscalers' files go along | `the_choices_put_in_place_leave_a_profile_s_saves_alone`, `the_upscalers_files_go_with_the_builder_s` |
| Nothing was remembered | `setup.json`, in the portable folder or the user's | `choices_come_back_and_a_portable_game_keeps_its_own` |
| No shortcuts | Desktop and Start menu, where Windows says they are | `a_shortcut_names_its_program_and_only_its_own_is_removed` |
| A percent and a step | Step n of m, the download's bytes, the time left, the build's log (Details: Copy, folder), Cancel asked once more; the log from an error too | `ui`'s log tests, `a_person_sees_the_step_the_download_...`, PNGs |
| The PC's fitness and the time were found out by building | "This PC" and an estimate in the first window; a `.nup` dropped on it is taken | `pc.rs`'s tests, PNGs |
| A build behind other windows said nothing | Progress on the taskbar button; a flash and a quiet sound at the end, only when the window is not in front; "Leave part of the PC free" | PNGs, `ui`'s tests; not seen live |
| No way to remove the game but by hand | **Remove**, by the build's records, with sizes; saves stay unless ticked and asked twice | `remove.rs`'s 6 tests, `tree.rs`'s, junctions among them; a real build (below) |
| No way to move it but by hand | **Move**: copy, read back, switch, then remove | `relocate.rs`'s 6 tests; a real build |
| A save only by script | **Bring a save**, at the first run (a tick) and in the options, slots by date, the old one backed up | `saves.rs`'s 4 tests, PNGs |
| An update took no copy of the saves and said nothing of itself | The last three saves before updates; **What's new** from the release notes | `an_update_s_backups_...`, `the_news_are_the_notes_words_alone` |
| Nothing to change or repair later | Setup options: copy, upscalers, portable, shortcuts, folders, last log, Repair, Clear | `a_clear_takes_only_what_the_builder_made_and_never_what_a_link_leads_to`, PNGs |

**Paths the tools fail on**, measured with the carried clang and lld on a toy file, compiled and linked in a folder of
each name: `%` (linking) and `,` (`-Wl,` options) fail; spaces, non-ASCII (é, 日本), and `& ' ; = # ( ) ! ^ @ [ ] + $ { }`
and the backtick work.

## Seen live (2026-12-24, real release programs of the merged wave, in folders of their own)

- First run from Downloads, portable, FSR 4 downloaded from AMD after its licence, both shortcuts: 4 min 56 s from the button
  to the finish window. **Close** ends it.
- **Bring a save** found an emulator's save with its slots by date and copied its 25 files byte for byte.
- **Repair** found a `SDL3.dll` damaged on purpose and put it back in under 3 s.
- An update from Downloads into that folder: 25 s (only the setup had changed), the game file, FSR 4, shortcuts and save kept,
  the save backed up first. Before this wave's `8fbfc6ac6` naming a folder with a game in it showed empty choices, which would
  have taken its portable mode and FSR 4 away; now they are that game's own.
- The windows are as high as the screen lets them: 1317 of the picture's rows at 150 %, all of the page in view. The screen
  changed under an open window (150 % to 100 %, a streaming session): the window came along at the right size.
- **Move** (5.6 GB, portable, to a folder chosen in Windows' own chooser): under 3 min, the 25 files of the saves byte for
  byte the same, shortcuts and choices along, only the running program left behind, as it says. The window said nothing
  meanwhile: now it says how much is copied and checked.
- **Unticking "Keep everything in this folder"** did nothing before `01e492469`: the filled `cache/` was still taken. Now the
  builder's files go to the user folder in a full build (299 s, FSR 4's files and a stand-in for a fetched mod carried along)
  and the old `cache/` is gone 9 s after the start.
- **Details** open through that whole build: the log follows, its buttons in view, and it is open again at the next build.
  The bar's first guess was twice too long (10 min of 5): its weights were another game's, and are TotK's now.
- **Remove** without the saves: 7 s, 5.2 GB, both shortcuts and the choices gone; the saves, a file of my own in the folder
  and the fetched mod stayed.
- **0.5.2 updated**, as every present player will do it: 0.5.2 installed by its own setup, a save put in, the new setup
  started from another folder. It names the game's folder, and **Update the game there** took 59 s to the game's window
  (0.5.2's shaders were taken over). The 25 files of the saves are byte for byte the same and were backed up first; the title
  offers Continue. After an update the setup starts the game by itself, as 0.5.2's did.
- **What's new** opened from there had a white lower part, its button not to be seen: a long page opened where a short one was,
  partly under the screen's edge, and Windows keeps nothing drawn there. A window that comes in from outside the screen is
  drawn whole again now (`Place` in `ui/src/lib.rs`; both scales, 100 % and 150 %, had the fault).

## Not proven

- Shift at the start, the file chooser (the paths were typed), dropping a file from Explorer (a program run as
  administrator gets none), the taskbar's progress, flash and sound.
- The windows at other scales are drawn, not used: Tab order and screen readers were not tried in a live window.
- The shortcut and the copied program keep Windows' "from the internet" mark, so SmartScreen may ask once more at the
  first start from a shortcut. The mark is left alone on purpose.
- A cloud folder is known by its usual names and OneDrive's variables; another service's is not noticed.
- A `%` or `,` in the Windows user's own name would still break a build that is not portable; doctor does not say so.

## Decisions to know of

- A portable game is not remembered outside its folder, so an update started elsewhere does not find it: the player
  chooses that folder, and it is recognised.
- A newer download started inside the game's own folder is copied over `TotK-NS2E.exe` there, so a shortcut never
  starts the older one.
- Changing portable for a game that is set up moves what no build makes again (the upscalers' files, the mods fetched from
  their sources), not the rest: the work folders name their places, and the next build is a full one. Unticked, the
  game's own `cache/` is marked as left (`not-used.txt`) and emptied while the next build runs. Ticked, the player's
  shared cache stays, since another game's folder may use it.
- DLSS Frame Generation through Streamline (276 MB, licences of its own) is not offered in the window.
- Clear leaves the mods, the upscalers' files and what was used within the hour.

## What the line `buildspeed` must keep

The window reads `build_plan` (its `stages`, for "Step n of m"), `stage`, `build_progress` (the whole build with the
shaders in it, and `seconds`) and `download`. Another split of the stages needs no change here as long as every stage
sent is in the plan and `build_progress` covers them all.

## Tried on a real build

A copy of this worktree's `work/game` in a made-up folder was moved and then removed (a test not kept): 30 files, 706 MB,
9.5 s in a debug build; `verify` found the moved game intact; Remove then took the 27 files of the build and left
`config/longshot_options.ini` and the profile.

## Left

- A picture of each slot in **Bring a save** (`caption.sav` was not looked into).
- **Remove** leaves `TotK-NS2E.exe` when it was started from there: Windows deletes no running program. The page names it.
- **Remove** leaves what is outside the game's folder and the builder's cache: `%LOCALAPPDATA%\TotK NS2E\nfc` and
  `sandbox`, and `%APPDATA%\TotK NS2E` but its `setup.json`.
- A move shows no progress of its own, only that it goes on; a portable game's cache can be several GB.
- The time estimate rests on one PC's build (448 s on 32 threads) and says a wide range.
- `scripts/totk_saves.py` takes any folder with an `option.sav` for a save of this game; Breath of the Wild's has one too.
  The setup looks for a slot's `progress.sav` instead. The script was left as it is.

## What else a player would miss

- A word when a newer version is out, only when asked for (a "Check for updates" button: the network, so an idea only).
- Pausing a build, and "build tonight, shut down when done".
- The setup in the player's language: its windows are English only.
