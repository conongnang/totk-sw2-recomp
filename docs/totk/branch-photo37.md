# Branch fix/photo37: the Purah Pad's camera names its subject (issue #37)

## Cause (shown)

The viewfinder names a subject only when its box on the screen is large enough, averaged over the last frames. The game
finds the subject on the GPU and reads three 4x4 targets back: the object, its box, its depth. It has two sets of them, used
in turn.

- The object always came back right, and the game knew the horse (`GameRomHorse`).
- In one set the box and the depth (`0x1192d7db00`, `0x1192d7dd00`, 0x200 bytes each) share a 4 KB page with a buffer the CPU
  writes each frame. `flush_finish` leaves out what the CPU wrote since the drawing, which it knew by the page alone: it left
  both textures out whole. Every other box was zero, the average was too small, and the subject was never named.
- Where the game puts these targets decides whether it fails. The reporter's log was not matched to these addresses.

## Change

- `gpu/vk/shared_page.h`: for a texture of at most 4 KB that shares its page, its memory is copied when a drawing is
  recorded. At the write-back, words that still hold that copy were not written by the CPU, so the GPU's texels go in. Words
  the CPU changed stay the CPU's, as before. `RX_VK_SHARED_PAGE=0` gives the old behaviour.
- A limit: a CPU write of the same value as before is not seen, and the texels go over it.
- `HOS_TOTK_PICK_LOG=1` also logs the subject's box, the viewfinder's frame, and whether it is named.
- `tests/test_shared_page_writeback.py`: the rule, with no game.

## Seen in the game (2026-12-31)

| Run | Settings | What |
|---|---|---|
| d1, d2 | defaults, 1440p, before | the horse is never named; every other box is zero |
| f1 | defaults, 1440p | "Horse" named, its photo added to the Compendium; the same for a dropped Gloom Sword; the camera opened and closed 15 times; Ultrahand picked and moved a board; Recall picked it and showed its path; no crash |
| f2 | the user's | "Stalkoblin" named; Link was hit before the photo |
| f3 | the user's | no subject was found; nothing shown either way |

The log of f1 names both textures as written back beside the CPU's writes. d2 and f1 both held 60 fps, the cap of those settings:
that is not a measurement of the cost.

## Left

- Not checked, left to the user: an enemy's photo in the Compendium, an animal other than the horse, an NPC, the horse with the user's
  settings, the frame rate and the picture compared side by side.
- An ultrawide photo is still squeezed into 16:9 (branch-issues-0629.md).
- `tests/test_bc_storage_views.py` fails here; the line it looks for is not in main's `vk_texture.cpp` either.
