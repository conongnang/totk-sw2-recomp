# Branch fix/fov19: the Field of view slider did nothing (GitHub issue 19)

Only the issue's field of view. The button prompts and the post-processing filters are other branches' work.
Nothing here has been run in the game yet: the game run is the recipe at the end.

## Cause (shown by code, five logs and a failing test)

The row belongs to the system mod `game/mods/fov`, whose start called `camera.setFovScale`. That needs the core's
`camera.lens` site, which TotK's build does not have, so the call threw and the mod's start failed:

1. `game/crates/api/src/loader/mod.rs` `start_pending` logs `system/fov did not start` and calls `mod_stopped`.
2. `game/crates/api/src/services/mod.rs` `mod_stopped` calls `settings.detach`, which takes the mod's rows out of the
   settings service (`settings/service.rs` `detach`).
3. The host reads the row by name every 30 presents (`host/totk_display.c` `hos_totk_display_presented`). With no such row
   `game_setting_get("field_of_view")` is 0 (`game/crates/longshot-game/src/menu.rs`), which counts as 100 %.

So no value could reach the camera, live or after a restart. The value itself was kept in `settings.toml`: the Mods tab
still lists a failed mod's settings and saves them, so a player could change it and see nothing. The five logs of a
shipped build at hand all have `field of view 100 %` and then the failed start, and no other value.

The warning was therefore not harmless: the failed start is the whole fault.

## Fixed

- `game/mods/fov/src/main.ts` calls `setFovScale` only where `has("camera.setFovScale")`. In TotK the mod starts, its row
  stays, and the host reads it. The warning goes.
- The help said "Cutscenes keep their own view". In TotK that is not so (below), and the host has no cheap, proven sign of
  a cutscene, so the help now says "Zoomed views and cutscenes change with it", in English and the 13 translations, with
  the mod's description, its README and `docs/user/graphics-and-controls.md`. The translations are not checked by native
  speakers.

Tests, with no game:

- `game/mods/fov/test/fov.test.ts`, the last test: a build without the lens. It failed before the fix with
  `NotAvailableError: longshot/camera setFovScale()`, and passes now. `modtool`'s `field_of_view_passes_its_tests` runs the
  mod's tests with the suite (nothing did).
- `tests/test_totk_fov.py`: both sites' rows and words, and the host's reader and callback compiled against fakes (130 %
  gives s0 x 1.3 within 30 presents; no row gives 1; `HOS_TOTK_FOV` goes over the row). The host's code was right, so this
  one passed before the fix too.

Checks run: `test_i18n_complete`, `test_menu_i18n`, `test_game_fov`, `test_menu_ini_keys`, `test_menu_slider_ends`,
`test_option_ids` (`--cc clang`), `test_totk_dynres`, `test_totk_fov` pass; so do the menu's 80 mod tests in the release
builder. In `modtool`'s `passes_its_tests` set the menu's per-frame cost test failed once (3.103 ms, limit 2.60, debug build
beside other work) and passed when run again with only the field of view's test beside it. No whole game build was made.

## The two sites change the angle that is drawn (disassembly)

- `totk.cameraFov` (`f_80700120+0x5f0`) is after `ldr s0, [x19, #0x13c]`, the camera component's angle. All uses follow:
  s0 is stored as sead's projection angle (+0xa0), and its half's sine, cosine and tangent at +0xa4, +0xa8, +0xac.
- `totk.cameraFovSetup` (`f_80c5d3c4+0x174`) is the same load in the component's setup (x22 is the component + 0xd8).
- The component's own angle is never written back scaled, so nothing is scaled twice.
- They are the same two places as TotK Recomp's `fov` patch set (`main+0x628c3c`, `main+0xb4342c`), which needed no others.
- Every camera actor uses this component, so play, aiming, the Scope, shrines and cutscenes drawn by the game are all
  expected to scale. Movies are not. Other writers of a projection's angle exist (`0x80257ec4`, `0x80d774d4`,
  `0x828d2628`): captures and overrides with their own angle, left alone.

## Run on 2026-12-24

100, 130, 140 and 150 %: the log's factor is the row's, the picture widens to match, the HUD stays. In one of two runs at 150 % the
ground went dark for a while under a bright sky; not in the other, nor at 140: a cloud's shadow.

## Not proven

- Culling, HUD markers, the aim ray and shadow cascades: they are expected to follow, since the scaled angle is in the
  projection object itself, but their readers were not traced one by one.
- One copy of the unscaled angle: `f_80700120` at `0x80700924` and `0x80700968` stores the component's raw angle at +0x24c
  of a camera record. No reader was found. If something is culled at the edges at 150 %, look there first.
- The upscalers and TAA take the angle from the scene's projection block (`gpu/vk/vk_temporal.cpp`), so they should follow.

## Run recipe

After the merge and `scripts\totk_build.ps1` (the mod is packed in the build). The save is at Lookout Landing. Edit the
profile's settings only while the game is closed.

```powershell
$run = 'D:\git\totk-sw2-recomp\scripts\totk_run.ps1'; $root = 'D:\git\totk-sw2-recomp'
$in = '21:A,23.5:A,25.5:A,27.5:A,29.5:A'
$toml = "$root\work\profile-totk\settings\settings.toml"
Copy-Item $toml "$root\work\settings-before-fov.toml"
$common = @{Root=$root; Seconds=150; Profile='profile-totk'; Pristine=$true; Shots=$true; ShotEvery=300; FastUntil=1250; AfterPresents=3600}

# 1. 100 %: the picture to compare with
& $run -Name fov-100 @common -Env @{HOS_INPUT_SCRIPT=$in}
# 2. 130 % from settings.toml (this is also the restart check)
Add-Content $toml "`n[`"system/fov`"]`nfield_of_view = 130" -Encoding ascii
& $run -Name fov-130 @common -Env @{HOS_INPUT_SCRIPT=$in}
# 3. HOS_TOTK_FOV over the row (this path worked before the fix too, if the sites are right)
& $run -Name fov-env150 @common -Env @{HOS_INPUT_SCRIPT=$in; HOS_TOTK_FOV='150'}
# 4. Live: start this in the background, then the lines below from a second shell once the world is up
& $run -Name fov-live @common -Env @{HOS_INPUT_SCRIPT=$in; HOS_CONTROL='totk-fov'}
```

```powershell
$env:HOS_CONTROL = '\\.\pipe\totk-fov'
$b = 'D:\git\totk-sw2-recomp\target\x86_64-pc-windows-gnullvm\release\longshot-builder.exe'
& $b mod option get field_of_view        # 130
& $b mod option set field_of_view 150    # wait 5 s for a shot
& $b mod option set field_of_view 100
```

Put `work\settings-before-fov.toml` back afterwards. The live run's `set` is saved in `settings.toml`.

In `work\run-<name>.err`:

- `script runtime: started system/fov`, and no `system/fov did not start`.
- `totk: display: field of view 130 % of the game's (factor 1.3000)`. A `100 %` line before it is right: the host reads the
  row before the mods start. The live run has a line for each `set`, within 30 presents.

In the shots, from the game's 51.2 degrees at 16:9 (computed, not measured), about the picture's centre:

| Percent | Angle | A far object's size | World seen across and down |
|---|---|---|---|
| 50 | 25.6 | x 2.109 | x 0.474 |
| 130 | 66.6 | x 0.730 | x 1.370 |
| 150 | 76.8 | x 0.604 | x 1.654 |

The HUD keeps its size. At 150 % also look at the edges for missing objects or shadows, at a map marker staying on its
place, and at the bow's aim hitting the reticle. A line that says 130 % with an unchanged picture would mean the sites are
wrong; no line would mean the row is still not read.
