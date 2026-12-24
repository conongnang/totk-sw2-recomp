# fix/icons: the button pictures while the game runs, and the keyboard's layout

Nothing here was run in the game. What is said of the game's code was read from its main (`6fc84352`); what is said of ours is
from the tests named.

## 1. The game's button pictures follow the device in use

**The gap.** `host/prompts_totk.c` replaced the button font, the action prompt's images, letters and panes as the game opened the
files, for the face and the controls of the start. A controller picked up later, another Button prompts row, or A and B swapped
showed at the next start only.

**The change** (`host/totk_prompts_live.c`, after TotK Recomp's 12eac022; `HOS_TOTK_PROMPTS_LIVE=0` gives the old behaviour,
the files as they were too):

- **The font.** It has every face's and key's glyph already. The game asks `nn::fontll::ScalableFontEngine` by code
  (`CheckGlyphExist`, `GetAdvance`, `AcquireGlyphmap`): at these three U+E040 to E06F becomes the code of the glyph the button has
  now. The action prompt's letters are served as U+A760 to A763 and become the letter now. The game keeps the glyphs it has
  drawn in a tree by code, size and font; the two functions that look there and add there (sites `totk.glyphFind` and
  `totk.glyphAdd`) get the shown glyph's code too, so each picture has an entry of its own. At a change the font manager's count
  of new glyphs goes up by one, and once more 150 ms later (site `totk.fontFrame`): the texts then ask for their glyphs again.
  Until 2026-12-24 the manager's reset flag was set in place of this. That drops every glyph the game has, and all text was
  gone for two frames at each change, three times as a menu with the mouse's buttons opened.
- **The images** are written in the Common archive where the game has it (found as `DoCommand_00` is built, site
  `totk.layoutBuild`), each only over bytes that are the game's own or were put there by this code.
- **The four buttons.** Before a `DoCommand_00` is calculated (site `totk.layoutCalc`) each value of its panes that is one of the
  four sides' becomes that of the side the button is bound to; a value an animation has set stays. `totk.bin` is version 4: it
  lists the panes with their values on the four sides, and the game's own images.
- **Auto** (`host/prompts_used.h`): the keyboard's pictures while a key or the mouse was used last, else the first
  controller's. A stick counts from half its way, the mouse from 40 counts in a quarter of a second, and no change comes within
  half a second of another. What is held as the looking starts does not count, nor does anything while the Insert menu is open.
  With Mouse camera Off the mouse does not count.
- The menu asks for no restart after a change of Button prompts while the pictures are live. The keyboard in use does not change
  the names the menu gives a controller's buttons.
- A mod's own button font has none of our glyphs: the pictures then stay the start's, and the menu asks for the restart.

**How sure the places are.** Three of the sites and the panes' offsets were matched by the code's shape against the Switch 1
places, one match each, and the two of the tree were read from the callers of the font functions; the build checks each site's words. The three font functions are the SDK's, by name.

**Checked.** `tests/test_totk_prompts.py` (the live part over a made-up archive, font manager and layout: codes, both askings and no reset, images,
all 24 arrangements of the four buttons, an animated value and a foreign image kept, a mod's font),
`tests/test_prompt_used_device.py`, `game-core`'s `the_codes_shown_are_the_glyphs_bound`, `build-assets`'
`the_panes_followed_hold_what_the_bytes_say`. They test code that was not there before, so there is no failure on main to show
but its absence.

**Not proven without a run:** that the renderer reads the images in place in the archive (else the big picture stays the start's
while the letters change); that the texts take U+A760 to A763 (else the four letters are empty boxes, from the start on); that
the request flag redraws a text already on screen; how all of it looks.

The log says each step, once or at each change: `prompts: the game asks its fonts for ...`, `the game's texts ask for their glyphs again`,
`the action prompt's layout ..., its archive at ...`, `N of the action prompt's images written where the game has them`,
`A B X Y on sides ...`, `now the ... icons on these controls`. `is not in its archive`, `has N of its M panes`, `is no longer at`
and `the others hold something else` name what failed.

## 2. The default keys by their place on other keyboards

**The gap.** Windows names a letter key by the letter on it, and the default keys were the US keyboard's: on AZERTY, W A S D lie
scattered. (Linux reads the keys by their place.)

**The change** (Longshot's b7f6fdeab, the part needed here): a **Keyboard layout** row on the Controls page, Windows only: Auto,
QWERTY, AZERTY, QWERTZ, Dvorak, Colemak. A key at its default moves to the same place on that keyboard; M keeps its letter; a key
that is not its control's default stays; a default whose new key a player's key has is left empty, and comes back with a layout
where it is free. Auto is the layout of the game's window, read once that is in front. The file gets `key_layout` and only the keys
the next start would read otherwise. QWERTY gives the old behaviour. The key pictures read the same table, so they name the
key that is pressed.

**Left out:** the Insert menu's own W A S D, Q and E keep their letters (the arrows work on any keyboard).

**Limits.** A default key the player bound by hand (W to move, on AZERTY) cannot be told from the default, and moves once. The one
picture of all four movement keys exists for W A S D only; on another layout the stick is shown.

**Checked.** `binds` (each layout's places, a player's key, a taken key, Reset, Sprint), `longshot-game` (Auto owed until the
window is in front, a choice kept over a restart, what is written), `tests/test_keyboard_layout_detect.py`. Not checked: a real
AZERTY, QWERTZ, Dvorak or Colemak keyboard. The log says `game: the default keys laid out for keyboard N`.
