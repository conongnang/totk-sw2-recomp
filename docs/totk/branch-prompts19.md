# fix/prompts19: the button prompts (issue 19)

The Controls page's **Button prompts** row (Auto, Switch, Xbox, PlayStation 4, PlayStation 5, Steam Deck, Keyboard) did
nothing in Tears of the Kingdom: the prompts were made for Ocarina of Time's files alone. They are now made from TotK's own.
What follows was read from the game's files, from the build's output on the real dump, and from tests. **Run on 2026-12-24**: Xbox,
PlayStation 4 and 5, keyboard and the Switch's own are right in the save list, the inventory, the map and its guides, and with Xbox,
PlayStation 5 and keyboard in the action prompt (`p19-grab-*`: Ultrahand's Grab); Xbox at 3440x1440 too. Not seen: a dialogue's icons,
a real controller, the Steam Deck's. The field of view half of issue 19 is not looked at here.

## Where TotK has its button icons

- **The button font**, `scft/External.bfotf`, the same 12,264 bytes in each of the four `Font/Font*.Nin_Ounce_NVN2.bfarc.zs`
  (OpenType CFF, 1000 units, XORed as Ocarina of Time's). Its codes are that game's: A B X Y U+E040-E043, L R ZL ZR
  E044-E047, + - E04B E04C, the sticks E050-E05F, the d-pad's E060-E065. 37 layouts of the Common archive draw text in it (HUD,
  menus, guides, tabs), from `StaticMsg/GuideKeyIcon.msbt` and `LayoutMsg`. The icons inside texts (message tag group 1 type 4)
  are said by TotK Recomp to be this font too; not seen on the Switch 2 Edition yet.
- **Images**, `Nt_KeyTexA/B/X/Y/L/ZL_00` and `LSt_00/01` in `timg/__Combined.bntx` of
  `UI/LayoutArchive/Common.Product.140.Nin_Ounce_NVN2.blarc.zs`: R8, 108x108, 16,384 bytes each, laid out in the Switch 1's GOBs
  (platform `NX`). Only `blyt/DoCommand_00.bflyt`, the action prompt, shows them.
- **Letters**, the A B X Y round that button (`T_<letter>_<n>`, 15 of them): the layout's own text and, over it, the messages
  `LayoutMsg/DoCommand_00.msbt` of each language (15 `Mals/*.Product.142.sarc.zs`).
- **The size table** has an entry for each font archive with 272 to 280 bytes to spare, so a larger font needs a larger entry.

## How it works

- **The build** (`builder/crates/build-assets/src/prompts/totk.rs`, for build id `6fc84352` only) draws every face's icons into one
  button font (58,688 bytes; each icon keeps the advance of the game's own) and writes `prompts/totk.bin`: 158 images, each face's
  and key's letter, and every place to write with what the game has there now. Under a second. A file that is not as known is
  logged (`prompts_totk`), no prompts are made and the build goes on.
- **The host** (`host/prompts_totk.c`, behind `hos_game_is_totk`) serves the changed files from `cache/prompts/` as the game opens
  them: the font archives with the bound font, the size table with their entries raised (by 58,752 to 58,880 bytes), the
  messages, the Common archive. For a picture that is not 16:9, `host/totk_layout.c` puts the same changes into the archive it
  rewrites. A place that holds anything else than the build read is left alone; without room in the size table no font archive is
  served. Files are kept until the face, the controls or the build change.
- **The controls.** Each Switch button shows the icon of the pad input or key bound to it. The Layout preset's Auto lays A B X Y out
  by the controller, which the game's first frame did after the font was read: the start now waits for a controller (at most 1.5 s,
  as Auto's face did) and lays them out first (`game_binds_follow_pad`). The action
  prompt's diamond has each button on the side it is bound to, in any order (below).
- **Mods.** A mod's own font archive, layouts or messages are served as they are; its size table gets the font archives' entries
  (`content::restbl::fit`, or the merge in `prompts_totk.c`).
- The Switch's face on the default controls serves the game's own files. `HOS_TOTK_PROMPTS=0` does so always.

## The diamond's sides (after 0.5.1)

- Up to 0.5.1 the diamond moved only when all four buttons were as on an Xbox pad. With A and B alone swapped it kept the
  Switch's sides, so PlayStation icons showed Cross at the right and Circle at the bottom (issue 19).
- Now `totk.bin` (version 3) has the bytes of every button on every other side, 12 sets, and `prompts_totk.c`
  `diamond_sides` takes those of the sides the four are bound to: all 24 orders. A button bound to no face button keeps its
  Switch side if that is free, else takes one left over. The bar and its text reach to the left on the left side, so a button
  that goes there or leaves it takes the bar's place, turn and text side from the one the Switch has there.
- [SavageWindRecomp](https://github.com/Revivedx/SavageWindRecomp) (MIT, BotW's Switch version) was the reference: its
  `glyphs_hud_positions` places the diamond by the bindings in any order, and its Button layout setting has fixed layouts
  (Nintendo, Swap A/B, Xbox, Swap X/Y, GameCube). No code of it is copied. Ours has no setting apart from the bindings: the
  picture is always what the pad does. Its other rule, that a changed binding moves the prompt in play, is not here: a new
  layout's pictures show at the next start.
- Seen in the Grab prompt with PlayStation 5 icons, right in each: the Switch's sides, A/B swapped, X/Y swapped, both, A at the
  left (the bar reaches to the left), and GameCube's (A bottom, B left, X right, Y top).
- Controls page: **A and B** and **X and Y**, each Keep or Swap (`face_ab`, `face_xy`; Custom when the pair is elsewhere).
  They show what the bindings are and bind the pair when changed; Layout preset then says which preset that makes, or Custom.
  "Swap Face" is called Swap A/B now; a file with the old name is still read.

## Checked

- The build step on the real dump: the icon sheets and images looked at for each face and the keyboard.
- `prompts_totk.c`, compiled into the test's program, over that dump's unpacked files: the images read back from the changed Common
  archive show the PlayStation's and the keys' icons; only the intended places differ; the diamond's 164 changed bytes are the
  same as TotK Recomp's own `bflyt_xbox_diamond` writes. The font was bound by `game_core::prompts::bind_font` for each face: 16
  buttons on the pads.
- `tests/test_totk_prompts.py` (made-up files), `cargo test -p build-assets -p build-driver -p content -p longshot-game -p host-sys`.

## Not done, not known

- Not run: whether the game takes the larger font archive and table, how the icons sit in the HUD, menus and texts, and what the
  first start costs (it writes the 48 MB Common archive, up to 25 MB of font and 6 to 12 MB of messages once per face and controls).
- A new face or controls show at the next start (the row says so). A controller plugged in after the start does not change them.
- The pictures of a controller in the tutorials (`Controller_fix_*`) stay the Switch's, and so does the stick on pads.
- The keyboard's stick shows W A S D only when those are the movement keys.

## Run recipe

Build this branch (`scripts\totk_build.ps1`); the build log should say `prompts: 6 faces, a font of 58688 bytes`. No controller is
needed: a named face and layout are used as they are. The values are the options' places in the row (0 Auto, 1 Switch, 2 Xbox,
3 PlayStation 4, 4 PlayStation 5, 5 Steam Deck, 6 Keyboard; layout 0 Nintendo, 1 Xbox / PC):

```powershell
$in = '21:A,23.5:A,25.5:A,27.5:A,29.5:A,75:PLUS,80:R,84:B,88:MINUS'
foreach ($r in @(@('xbox',2,1), @('ps5',4,1), @('ps4sw',3,0), @('keys',6,0), @('switch',1,0))) {
  & D:\git\totk-sw2-recomp\scripts\totk_run.ps1 -Root <checkout> -Name "p19-$($r[0])" -Profile profile-totk -Pristine -Shots `
    -Seconds 170 -FastUntil 1250 -Env @{ HOS_INPUT_FRAME_CLOCK='1'; HOS_INPUT_SCRIPT=$in
      LONGSHOT_SET="system/controls:button_prompts=$($r[1]),system/controls:layout_preset=$($r[2])" }
}
```

By hand, the same in the profile's `settings\settings.toml` with the game closed: under `["system/controls"]`,
`button_prompts = "Xbox"` and `layout_preset = "Xbox / PC"`. For the 21:9 path add `system/graphics:output_res=3440x1440`.

Log lines (`work\run-p19-<name>.err`): `prompts: xbox icons, 16 buttons on these pad's controls`; `prompts:
System/Resource/ResourceSizeTable...: the font archives' entries raised`; `prompts: Font/Font.Nin_Ounce_NVN2.bfarc.zs: the button
font replaced`; `prompts: Mals/USen...` and `prompts: UI/LayoutArchive/Common...: the action prompt's buttons changed`; on a second
start `as made before`. `switch`: `the Switch's icons on the default controls: the game's own files` and none of the others.

Look at: the title's and the save list's guides at the bottom; the HUD's d-pad and buttons at Lookout Landing; the inventory
(PLUS) with its tabs' L R and the guide; the map (MINUS); a prompt in play (stand by a person, an item or a ladder: the button's
image, the three letters round it, and with `xbox` the button at the bottom and the bar on its right side); a tip or a dialogue
with an icon in the text. Wrong would be: empty boxes, an icon over its text, or a stop at the start (the size table): then
compare with `HOS_TOTK_PROMPTS=0`. In `ps4sw`, A is on the right and shows a circle.
