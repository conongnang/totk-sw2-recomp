# fix/hostfeat: TotK Recomp's host features in the Switch 2 port

Branch `fix/hostfeat` (worktree `D:\git\totk-sw2-wt\hostfeat`), 2026-12-04. What of TotK Recomp's player-facing host
features (those that need no patch site in the game's code) works in the Switch 2 port, what was added, the runs, and
what is left. Longshot already had most of them in a generic form; the work was to check each against TotK's Switch 2
build and fix what did not fit.

## What changed

| Feature | Longshot had | Changed here |
|---|---|---|
| RomFS mods, TKMM output | file mods (layers, pack members, typed patches, merged archives), a size table fit | the fit serves TotK's Switch 2 table, sizes pack members, estimates by TotK's measurements; a 1.4.3 mod's Switch 1 platform files are named |
| RESTBL | ported from TotK Recomp already (`game/crates/content/src/restbl.rs`), tuned for Ocarina of Time | see below |
| Texture heap for HD packs | none | not needed: said in the log (below) |
| `.ips` / `.pchtxt` | built in at build time, other builds refused as "other" | the refusal names the build the file was made for, and a TotK 1.4.3 Switch 1 patch says so |
| Amiibo | `host/nn_nfp.c`: tags from the NFC folder, the Insert menu's NFC tab, a Switch 2 Pro Controller's reader | `AttachActivateEvent` and `AttachDeactivateEvent` (TotK imports them; they were stubs), `HOS_NFP_TAP` for scripted runs |
| Play time | none | `host/playtime.c`, after TotK Recomp's |
| Cheats | `system/cheats`, a dmnt VM | nothing: checked (below) |
| Discord | `system/discord` | nothing: checked (below) |
| Quick save / load | none | not done: needs game sites (below) |

### The resource size table (`game/crates/content/src/restbl.rs`)

- **Two tables in the RomFS.** The Switch 2 Edition's `System/Resource/` holds the Switch 1 game's
  `ResourceSizeTable.Product.143.Nin_NX_NVN.rsizetable.zs` and its own `...Product.143.Nin_Ounce_NVN2...`. The fit took
  "the first of the folder's listing", the Switch 1 one, and served the fitted table where the game never reads it.
  `pick_game_table` now takes the `Nin_Ounce_NVN2` table when there are several. Run hostfeat-1 (HOS_FS_TRACE): the
  game opens `content:/System/Resource/ResourceSizeTable.Product.143.Nin_Ounce_NVN2.rsizetable.zs`, which the layers
  now serve from `modcache\rsizetable.zs`.
- **Pack members** (`fit_members`). TotK's table lists every member of its packs (`AI/...`, `Component/...`,
  `Phive/...`), and loads each member in a heap its own entry sizes; Longshot's fit sized packs whole (Ocarina of Time's
  table lists no member). Each member of a pack the layers serve now gets its entry grown from the game's copy of the
  pack, as a file's is; a member new to the pack is estimated when the game's table lists that pack's members; a 1.4.3
  mod's own table (at the Switch 1 path) gives a floor for its members and the entry of a member the game does not
  list. From TotK Recomp's `restbl_pack_raise`.
- **Estimates** (`Estimates::Totk`, by main's build id): TotK Recomp's factors from the 1.4.3 table (bfres 1.5,
  bgyml 3.85, ...) instead of Ocarina of Time's (bfres 10.7), which would have sized a new TotK model's heap at seven
  times TotK's own entry for a model of that size.
- The log line `mods: resource size table: ...` now ends with the members raised, the packs, and the table's path.
- Tests: `restbl::tests::the_switch_2_table_is_the_games_when_there_are_two`, `totks_estimates_are_its_own`,
  `a_packs_grown_member_gets_its_entry_where_the_game_lists_members`,
  `a_pack_whose_members_the_game_does_not_list_is_sized_whole`, `a_switch_1_mods_table_gives_its_packs_members`.

### Switch 1 platform files and the texture heap (`game/crates/content/src/switch1.rs`)

The upgrade pack carries a Switch 2 copy of every platform file (`.Nin_NX_NVN.` becomes `.Nin_Ounce_NVN2.`: the heap
table, the size table, UI layout archives, shaders, effects), and the game reads that copy. A 1.4.3 mod's Switch 1
platform file is served at a path the game never opens. `switch1::report` (called after the fit) logs, a line a mod,
how many such files a mod ships and the Switch 2 file the game reads instead. Nothing is moved to the Switch 2 name: the
two differ (layouts and fonts rebuilt, shaders and effects for NVN 2). If players want a 1.4.3 layout mod in the Switch
2 game, serving `Nin_NX_NVN` blarcs at the `Nin_Ounce_NVN2` path behind a switch is the next step to try; it was not
tried.

**Texture heap.** HD packs for emulators grow `TextureHeap` in their Switch 1 heap table, from 1.4.3's 506,880 KiB to
about 3.8 GiB. The Switch 2 Edition reads its own table (run hostfeat-1: `fs: OpenFile(content:/System/HeapSize/
Product.Nin_Ounce_NVN2.HeapDef.byml.zs)`), whose `TextureHeap` is 4,587,520 KiB (4.375 GiB; its parent `ゲームグラフィックス`
4,699,136 KiB), larger than any such pack asks. So no growth is needed and none is done: the report says "nothing to
grow", or, for a table asking for more than the Switch 2 Edition's, that it is not grown. Growing past 4.375 GiB would
need the host heap raised too (the host gives TotK 8,638 MB, about what the Switch 2 heap table adds up to): left.
`tools/switch2_textures.py`'s heap edit is for the Switch 1 build and has no counterpart to port. 1.4.3 HD packs'
`TexToGo/*.txtg` replace the upgrade pack's same-named files (same format, the Switch 1 GOB, which the renderer reads
for TotK since fix/textures); their entries are grown where a pack's file is larger than the Switch 2 one.

### ExeFS patches (`builder/crates/game-files/src/patches.rs`, `game/crates/api/src/loader/exefs.rs`)

Longshot already applied only files whose build id (an IPS file's name, a pchtxt's `@nsobid`) is main's, at build time,
and listed others as "for another game version: not used". A file for another build now carries a note: `made for build
<id>, not this game's 6fc84352: not applied`; for TotK 1.4.3's Switch 1 main (`277178b7`, docs of TotK Recomp
`switch2-edition.md`): `its offsets are that game's code, not the Switch 2 Edition's (6fc84352); not applied`; a pchtxt
with no `@nsobid`: says it names none. The build log line (`exefs: other ...`), the game's log line and the Mods tab's
note show it. A patch made for `6fc84352` applies as any patch did (the mechanism is unchanged; not run with a real
patch here). Test: `patches::tests::writes_are_classified_against_main`.

### Amiibo (`host/nn_nfp.c`)

Longshot's `nn::nfp` (tags from `%LOCALAPPDATA%\Longshot\nfc`, `.bin` or Flipper `.nfc`, held to the reader from the
Insert menu's NFC tab; application areas kept beside the saves) covers TotK's imports but two:
`AttachActivateEvent` and `AttachDeactivateEvent` were stubs, so a game waiting on the activate event for a tag never
woke. Now each makes the game's event (auto-clear, unsignalled), and the reader signals activate when a tag comes
(the tab, the controller's reader, a detection started with a tag held) and deactivate when it leaves or detection
stops. `HOS_NFP_TAP=<name>` (a test's, in `gpu/vk/switches.def` and `docs/dev/reference/nfc.md`) holds the named tag to
the reader each time the game starts looking, so a scripted run reaches the game's tag path.

### Play time (`host/playtime.c`)

After TotK Recomp's `playtime.c`: a host thread adds each second the game presented a frame with its window in front
(at most 2 s a wake), the total in `<profile>/saves/modstore/playtime.txt` (`total_seconds <n>`; of the profile the confined game
writes only `saves/save`, `save-work` and `modstore`), written to a `.tmp` file and moved over the old one every 30 s; a file that does not read
is kept as `.bad` and the count starts from 0, and when that fails nothing is counted (an unread total is never written
over). No profile, no count. `HOS_PLAYTIME_BACKGROUND=1` (a test's) counts with the window in the background, as the
agents' runs keep it. The log says the total at the start and every 10 minutes (`playtime: <h> h <mm> min played
in this profile`). It is not shown in the Insert menu yet: that needs a row in a menu mod reading
`hos_playtime_seconds` through host-sys (left). Test: `tests/test_playtime.py`.

### Cheats (checked, nothing changed)

(Since [branch-cheats.md](branch-cheats.md), cheats that write code and files made for 1.4.3 work too.)

`system/cheats` runs Atmosphere cheat files `cheats/<first 16 hex digits of the build id>.txt` of the mods that are on:
for TotK `cheats/6FC84352F8FF2990.txt`. Region 0 (main) is main's base in guest memory, `hos_main_base`
(`0x80020000` for TotK), so `[main+offset]` addresses and pointer chains through the game's memory mean what they mean
on the console; region 1 is the guest heap's base, which is not the console's address, so heap-relative constants
(rare; most cheats walk pointers from main) may differ. Cheats that write code are listed as not supported (the code
is compiled ahead of time: an ExeFS patch can do it). Cheats made for TotK 1.4.3 (Switch 1) are another file name and
are not read, rightly: their offsets are another build's. The Debug tab's tools (heart protection, teleports, switching
age, the pouch) are Ocarina of Time's and do nothing useful in TotK.

### Discord (checked, nothing changed)

`system/discord` starts for TotK (run logs: `mods: system/discord 0.4.0: starts at the first frame`); it needs an
application id in its settings to connect. Its fields (the place, age, hearts, rupees) are read through Ocarina of
Time's game state, so for TotK they stay empty and the status shows the template's no-location form (the version). A
TotK status (the region, hearts) needs TotK's state read through sites: left for fix/realtime's site table.

## Runs

Profile `work\profile-mod`: a copy of `profile-m1` (the opening's save: the title shows Continue) with hand-made test
mods under `mods\`, made by a script from the dump (never committed): `hostfeat-text` (a plain RomFS replacement of
`Mals/USen.Product.142.sarc.zs`, every title menu text prefixed "HF ", recompressed with the game's dictionary, and
`cheats/6FC84352F8FF2990.txt` with one read-only cheat) and `hostfeat-pack` (`Pack/Actor/Enemy_Bokoblin_Junior.pack.zs`
with a member added, and the game's own Switch 1 heap table as an HD pack would ship one). A hand-made 540-byte tag
`Hostfeat Test.bin` (a made-up UID, the amiibo capability bytes, model 0000000000000002) in
`work\localappdata\Longshot\nfc`.

| Run | What it showed |
|---|---|
| hostfeat-1, 60 s, `HOS_FS_TRACE=1` | both mods loaded (`local/hostfeat-pack: 1 RomFS files`, `local/hostfeat-text: 1 RomFS files`); `mods: resource size table: ... 2 entries raised for mod files ..., 1 for the members of 1 packs, served from modcache ... (system/resource/resourcesizetable.product.143.nin_ounce_nvn2.rsizetable.zs)`; the game opened that table (served from `modcache\rsizetable.zs`), the Switch 2 heap table, and the mod's `Mals/USen.Product.142.sarc.zs`. The first start translated 44,807 shader programs, so only 120 presents in 60 s: no title picture |
| hostfeat-2, 110 s, `HOS_INPUT_SCRIPT=24:DOWN,25:DOWN,26:DOWN,28:A,...` | **the title menu reads "HF Continue", "HF New Game", "HF Options", "HF amiibo", "HF ZELDA NOTES Setting"** (presents 1,440 on): the plain RomFS replacement of a `.zs` archive, recompressed with the game's dictionary, is what the game shows. The log: `mods: a Switch 1 heap table asks for a texture heap of 506880 KiB; the Switch 2 Edition's own has 4587520 KiB: nothing to grow` and the Switch 1 platform file line for `hostfeat-pack`; `cheats: 6FC84352F8FF2990.txt in 1 mods: 1 cheats, 0 on; 1 data`; the Discord mod connected (the PC's Discord was running) and set the status `v3.2.0 / -`. The amiibo item with the opening's save: "You cannot use amiibo until you've reached a certain point in the game" |
| hostfeat-3, 90 s, `profile-totk` (pristine), the same input, `HOS_NFP_TAP` | the amiibo item with the test save is the game's amiibo setting ("Your current settings allow the use of the amiibo functionality. Would you like to disable...?"), not a scan: the game calls `nfp::Initialize` (`nfp: the game uses NFC tags`) and no detection. The tag path itself (the in-game amiibo ability) was not reached: the test save's newest slot is a shrine, where amiibo cannot be used. `playtime: 0 h 00 min played in this profile`, and no file: the runs keep the window in the background, which does not count (by design) |
| hostfeat-4, 75 s, `HOS_PLAYTIME_BACKGROUND=1` | the seconds counted, but `playtime: ...\saves\playtime.txt could not be written`: the sandbox lets the confined game write only `saves/save`, `save-work` and `modstore` of a profile. The file moved to `saves/modstore/` |
| hostfeat-5, 75 s, `HOS_PLAYTIME_BACKGROUND=1` | `work\profile-mod\saves\modstore\playtime.txt` holds `total_seconds 59` (written through `playtime.txt.tmp`; the game presented from about 15 s on) |

## What is left, and where to look

- **Quick save and quick load** (TotK Recomp `runtime/quicksave.c`). Not done: it calls the game's own functions,
  so it needs TotK's Switch 2 addresses, and its quick load drives the load menu with presses. Quick save asks the
  AutoSaveMgr (component 10 of the game's root) for an autosave as the sequence node
  `OneShotAutoSaveMgrRequestAutoSave` does (1.4.3: root `main+0x395dc70`, component getter `+0x89f9b0`, "can autosave"
  `+0x513ab8`, request `+0x1f8ed24` with kind 4), then copies the slot the commit wrote. In the Switch 2 image the node's
  name is at image offset `0x2d23bc0` (`0x82d23bc0`); its registration (name and factory pointer, likely in relocated
  data rather than by `adrp`) leads to its execute function and so to the two calls. Quick load: the press sequence
  (Plus, R to System, Load, the first save, Load) needs `HOS_INPUT_SCRIPT`-like injection from the host
  (`host/nn_hid.c`, fix/input's) and a redirect of the slot reads in `host/nn_fs.c` (`fs_save_read_from` in TotK
  Recomp's `fs_host.c`), which is this branch's file. Write through temporary files and rename, as play time does.
- **Play time in the Insert menu**: a row reading `hos_playtime_seconds()`.
- **Switch 1 layout mods** in the Switch 2 game: serving a `Nin_NX_NVN` blarc at its `Nin_Ounce_NVN2` path behind a
  switch, then a run that shows whether the Switch 2 game takes a 1.4.3 layout.
- **A texture heap past 4.375 GiB**: a rewritten Switch 2 heap table and the host heap raised by the same amount.
- **Discord for TotK** and the cheats mod's Debug tab: TotK state through sites (fix/realtime's site table).
- `GetSaveDataSize`/`ExtendSaveData` and the rest of `nn_fs.c` were not touched.

## Decisions to note

- `gpu/vk/switches.def` (outside this branch's files) got one row, `HOS_NFP_TAP`, which the switch table test needs.
- `host/hos_main.c` got one call, `hos_playtime_start()`, after the window is made.
- The Switch 1 platform files are reported, not served at the Switch 2 path.
- Ocarina of Time is no longer supported by this fork (the user's decision, 2026-12-04): nothing was checked on it. The
  size table's changes keep its old behaviour by construction (its table lists no pack member; its build takes the old
  estimates).
