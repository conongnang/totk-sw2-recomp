# The Cheats tab, cheats that change the game's code, and files made for 1.4.3

Asked for: TotK Recomp's cheat engine, which takes Atmosphere cheat files, and the Switch 1 1.4.3 files usable with the
Switch 2 Edition; then, since there is one game to support, the cheats built into the Insert (F1) menu, one row a thing with its
value adjustable instead of an entry for x2 and one for x3.

## The Cheats tab

`system/cheats`' rows `cheat_*` (46; `game/mods/cheats/mod.toml`), on the menu's tab `totk_cheats`, shown for TotK's build
alone. The cheats behind them are `cheat-code/src/builtin.rs`: a list in the cheat files' own format, made by the
program, each named `<row>=<value>`. The build compiles its 98 code cheats into every game; the mod switches on the one
of each row's value. A row is kept in the options file; Blood moon is a press, its cheat on for 30 frames.

- Adjustable: Damage dealt (1 to 30), Dash speed (1 to 10, B held), Glider speed (1 to 4, A held), Moon jump (0 to 30 m/s, X
  held), Item count (100, 500, 999), Time speed (stopped to 30x).
- A code value is an instruction's immediate, so each step is a cheat with its flag. Glider speed and Moon jump are data.
- The 1.4.3 file calls the clock's step 1.0 "2x longer days"; here 1.0 is the game's own speed (25 game minutes in about 27 s,
  the same as with no cheat), so Time speed's factors are the values themselves.
- The sticks' directions reach the cheats now (`ModApi::pad_hid`, bits 16 to 23): Wind the clock, and a file's cheats, need them.
- Glider speed changes a constant (1/30) that about 40 places of the code read, while A is held: another effect is possible.

Checked in the game on copies of a save: the tab and its rows drawn; Infinite health against a fall (3 hearts lost without it,
none with it), Moon jump, Dash speed, Glider speed (from the 1.4.3 file), Infinite stamina, Time speed (stopped and 10x), Wind the
clock both ways, map icons, one Blood moon for one press; rows changed in the menu still on after a restart. 46 of the
file's cheats on at once, and then 59, ran at 60 fps. **Not checked one by one**: the weapon, bow and companion rows, the inventory's
rows, amiibo, the horse, gloom and temperature, Damage dealt's effect on enemies, and most of the map's rows.

**Immune to gloom left the hearts in the middle of the picture** (2026-12-23, reported from play; fixed). Gloom's contact
raises bit 6 of Link's life component's `+6504`; from it the HUD's manager (`f_80767760`) sets bit 41 of its state `+1624`,
which holds the heart gauge over Link, and only the gauge's own animation of a heart breaking clears that bit. With no
heart broken it stayed set until the inventory made the HUD anew. The contact is still marked, as before; the
HUD's read of it (main+74A774) goes through a cave that takes it only when there are hearts to break (`+6384`). The row's edit
at main+1A7A64 is now a plain zero as well: it gave 4, so a gloom attack still broke one heart (read in the code).
Checked by raising the contact flag from outside for some seconds, on a copy of a save: before, the hearts stayed in the middle
after it ended; now they stay in the corner with the life full; with the row off, hearts break and mend as in the game. In real
gloom (the Depths, x 1317, z 2460) the hearts are over Link while he stands in it, the game's own warning (`+1780`), no heart
breaks, and they go back to the corner when he leaves. Not checked: a gloom attack in play. Infinite health was not the cause.

**Clear fog** (`host/totk_fog.c`, `system/graphics`' `fog_clarity`, on the Graphics tab after Sharpness: it changes how the
game looks, not how it plays; a value saved while it was on the Cheats tab is read still) replaced the 1.4.3 file's "Disable Fog", which changed nothing to be seen. The idea and the
three presets' names are [TotK Clarity Patcher](https://github.com/TromptZ/Zelda-Tears-of-the-Kingdom-Clarity-Patcher)'s. The
patcher writes factors into copies of the environment palettes; here wrappers around the five functions that read the loaded
palettes multiply the values, so no file is made and the row changes at once. Its code is AGPL-3.0 and is not used.

With the patcher's own factors Crystal Clear was hardly to be seen (the user's report). Each value set to its extreme alone showed why:

- `FogStart` is -50 in Hyrule Field: a factor above 1 brings the fog nearer. It is divided now when below zero.
- `FogEnd` times 5 leaves most of the distance fog; times 1000 leaves none.
- The blue haze over far land is agl::sky's scatter fog, whose density (id 21, 0.85) the patcher does not change. At 0 the far
  cliffs have their own colours and the sky stays blue. The sky's Rayleigh and Mie amplifiers (ids 12 and 14) clear the haze too
  but turn the sky grey. The aerial fog (5, 6) and `SfParam_density` (17) change little.

Checked: a hilltop by day, all three presets against the game's fog; Lookout Landing and the Central Hyrule Depths with Crystal
Clear. The caves' volume mask and bloom (ids 57 and 62) were not asked for there: not seen working. One run in about thirty (the
game's own fog) ended within seconds without a crash report; the same run again was right, and the cause was not found.

**Seen on the way, not a cheat's doing**: the Blood Moon cutscene takes about 15 s at a cap of 30 and about 8 s at 60: it steps a
frame at a time, so it played twice as fast at 60 fps. Fixed 2026-12-23 with issue #13 ([progress.md](progress.md)): the game
holds itself at 30 fps for the scene, and the pacing now keeps to that.

## Cheat files

A mod folder `mods/<name>/cheats/` may hold either file:

- `6FC84352F8FF2990.txt`, made for the Switch 2 Edition;
- `277178B7DBA1B6D4.txt`, made for 1.4.3 on the Switch 1. Its addresses are brought over cheat by cheat. The Switch 2
  Edition's own file wins when a mod has both.

Data cheats run as before (`system/cheats`, the dmnt VM). Cheats that write code need the game built once with the
file in the profile; then each is switched in the Mods tab at once, like any other. All are off until switched on.

With a developer's build: `LONGSHOT_PROFILE=<profile> scripts/build_linux.sh <game.nup> [out]`, or `dev build
--profile <dir>`. The launcher's build takes the profile's cheats by itself.

## How

The code is compiled ahead of time, so nothing can be patched while the game runs.

1. The read stage (`game-files/src/cheats.rs`) reads every mod's cheat file, on or off, brings 1.4.3 addresses over
   (`cheat-code/src/port.rs`) and turns each cheat into the instructions to run at each place
   (`cheat-code/src/convert.rs`). A cheat that jumps to a code cave gets the cave's instructions at the place itself.
2. The lift (`lift/src/whole/cheats.rs`, `Builder::cheated`) compiles them beside the game's own instruction: "if
   `hos_cheat_on[n]`, the cheat's, else the game's". Of two cheats on at one place the later in the file wins. A cheat
   goes in whole or not at all; one that does not fit never stops the build.
3. The game folder's `cheat_code.txt` lists them. The cheats mod finds a cheat there by a hash of its words and sets
   its flag each frame, with the buttons of an "if held" cheat tested in the mod.

An x86 load, a compare and a branch are added at each place, for each cheat there. A build of another game has none.

## The 1.4.3 table

`cheat-code/src/port_277178b7dba1b6d4.txt`: for each address the 1.4.3 files write, the Switch 2 Edition's, and the
instruction there in both. The two mains are compiled apart, so there is no fixed distance between them: each place was
found by the instructions around it and read side by side. At two places the compiler chose another register
(68C15C: s9, here s8; A77B40: w3, here w2), and the cheat's instruction is changed to match. The build checks the
instructions before it uses the table.

Not brought over, each said in the Mods tab:

- the handheld and docked resolution cheats: the object they write was not checked here, and the port has its own
  resolution setting;
- "Add 60 Seconds To Mission Timer": it mixes code writes with other operations;
- a file that writes an address the table does not have: that cheat alone is refused.
- "restore" cheats ("Time Resume", "ReEnable Fog") are listed as not needed: switching the cheat off does it.
