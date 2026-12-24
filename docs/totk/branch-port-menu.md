# fix/port-menu: the Insert menu, built-in mods' switches, Tap tag

Longshot's fixes from `upstream-2026-12-24.md` for the menu and its mods, ported to this fork's older menu. The game was
not run on this branch.

## 1. The Insert menu stopped on a slow PC, or with a mod of a long id, name or translation

**The fault.** A script callback past 5 ms of CPU, or a mod's frame past 8 ms, was a fault, and three in a minute stop the
mod: a slow PC reached that by opening the menu. Apart from that, the UI refuses a focus key or page past 128 bytes, a
label past 256, a choice's option past 128 and a mod page's id past 128 (an id may have 129), and the Mods tab and the
menu's search made these from a mod's own text, so one such mod stopped the menu for as long as it was installed.

**Changed.**
- From L 5d1c896db, whole: a callback and a mod's frame may take 50 ms; time past 5 ms a frame that goes on is one warning
  in the log ("sustained slowdown detected"); a built-in mod stopped by its faults starts again after 5 s, at most once a
  minute, where it did so once a session.
- From L a488e2751, one of three parts: the layout's texts are translated once a language, not at every layout.
  **Left out:** not counting the time in which `settingsHost.decls()`'s answer is made into script objects, and keeping
  the first flush's 50 ms past an empty first flush. Every callback has 50 ms now, so the second does nothing, and the
  first matters only past 50 ms.
- From L 45a187c96: keys too long are cut and ended with a hash, labels are cut, a slot takes an id's 129 bytes.
  **Left out:** its Bindings page's rows of mods' keybinds, which this fork does not have; this fork's Keybinds page in the
  Mods tab had the same fault and is fixed in their place.
- From L d710c16e7: a setting's label, help and options and a keybind's label are cut where the game hands them to the
  Mods tab. **Left out:** the search's `rank`, since the search here reads the tab itself. So a setting is not found by a
  word past its label's first 256 bytes.

**Tests, each failing before for the fault's reason.** `script`: `a_12ms_callback_completes_without_fault_under_50ms_budget`
("it ran 12.0 ms of CPU, over the 5 ms"). `game-ui`: `a_mod_page_slot_takes_a_mod_id_of_its_most_bytes`. The Mods tab's
four tests of long ids, the prompt, translated settings and the Keybinds page, and the menu's search of a long mod
("focusKey is at most 128 bytes", "label is at most 256 bytes"). Not seen failing: `a_settings_translated_words_are_answered_cut`
(the Mods tab's test shows the same fault) and the test of switching between the two Chinese languages, which guards the
kept texts and passes without them.

**Not proven.** That a slow PC no longer stops the menu: no slow PC was tried. A mod that really hangs now holds a frame
for 50 ms, not 5, before it is interrupted.

## 2. A built-in mod switched off was on again at the next start

**The fault.** `profile.json` has no entry for a built-in mod until its first switch. The game sent the builder only mods
with an entry, and the builder refused the others, so the first switch was lost. `mod disable` refused too.

**Changed** (L eb3c147ae, whole): the game sends a built-in mod's first switch, the builder and `mod enable|disable` write
its entry at the top of the list, and a required mod stays on. The file's format is as it was.

**Mods held back for TotK** ("not available for your game version") keep their switch on and are only held, so nothing is
stored for them unless the player presses their switch: `a_built_in_mod_held_back_here_gets_no_entry_from_another_mods_switch`
(passes before the fix too; it guards the new code).

**Tests failing before:** `api` `with_a_list_sink_a_built_in_mods_first_switch_is_sent` and
`a_built_in_mods_first_switch_is_written_with_the_built_in_ones`; `build-driver`
`set_mods_writes_a_built_in_mods_first_switch` (`not_found`); `modtool` `a_built_in_mod_with_no_entry_is_switched_and_kept`.

**To know.** The game and its builder must both be of this change: an older builder refuses the whole request.

## 3. Tap tag tapped another tag than the row showed

**The fault.** The NFC tag row lists None, then the tags; its value was read as a place in the tag list, so the next tag was
tapped, and after a start always the first.

**Changed** (L 6461cf697): the row's value is read as the tag is tapped, against the list the row shows; None taps nothing.
**Left out:** its move of an `nfc_tag` line in an older Longshot's options file. TotK NS2E keeps this setting in
`settings.toml`; the builder writes only its own lines (`game_language`, `compile_shaders`) into `longshot_options.ini`.

**Tests:** `api` `tap_tag_holds_the_tag_the_row_shows_and_none_for_none` (before: `tap 0` for the third tag) and
`tap_tag_holds_the_tag_set_just_before_it` (not seen failing: it needs the new code to compile).

## Checks

`tests/run_all.py --changed main`: 52 passed, 1 skipped (Linux's sandbox). The library tests of `modtool`, `api`,
`script`, `game-ui`, `build-driver` and `launcher-profile` pass, `schema-gen --check` and rustfmt too, and the game builds
(`-NoPrepare`). The menu's script-time tests failed twice while the PC was loaded, once with the old menu scripts and once
with the new, and pass in the two later full runs.

## To look at in a run

- The menu: open it, go through every tab and the Mods tab. The log should have no "a built-in mod stopped by its faults",
  no "fault in" and no "sustained slowdown detected" for `system/menu` and `system/mods-tab`.
- The switch: Mods > Built-in, switch an optional mod that runs off, quit, start again on the same profile. The log says
  `switched off`, the profile's `profile.json` has `{"id": "system/<name>", "on": false}`, and the switch is still off.
- Tap tag: needs two tag files in the NFC folder; the log's `the NFC tag "<name>" held to the reader` names the row's tag.
