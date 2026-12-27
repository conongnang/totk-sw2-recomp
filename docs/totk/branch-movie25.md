# fix/movie25: movies with a picture where their networks are left out (issue 25)

Branch `fix/movie25` (worktree `D:\git\totk-sw2-wt\movie25`, from `b1ad4b5`), 2026-12-28. On AMD's RX 6000 and older the movies
played sound and subtitles over black. Merged; seen in the game on an RX 6800, at a 1920x1080 and a 3840x2160 output.

## Why they were black

A movie's frame, read from the movie library's programs (`Lib/Rouleau`), a frame dump at present 4000 and the reporter's log.
All of it is RGBA16F until the last pass:

| Pass | Reads | Writes |
|---|---|---|
| `32649ae795e930f9`, no network | the decoded planes | `0x10001428600`, 1920x1080: the picture, right in the dump |
| eight networks from `5342bd5d1a146fa1` | the picture | storage buffers |
| `716ebbb2bb599f67`, a network | the picture (slot 4) | `0x10000348400`, 1920x1080: the picture cleaned |
| `6ed1fc014dc947c5`, a network | that image (slot 0) | `0x10001428600`, 3840x2160, in image slot 1 |
| `1afdbe0f53c0184f`, no network | the 3840x2160 image (slot 1), two noise textures | the RGB10A2 image drawn, rounded to 8 bits with dither |

- `networks_left_out` leaves the ten networks to `upscale_stub`, which turned both image networks away: `716ebbb2bb599f67`
  because its output is no larger than its input, `6ed1fc014dc947c5` because its only texture is also in its image slot 0
  (a binding left from the pass before). The dither then read an image nothing had written. Its result in the dump, at most
  1/255, is the dither over zeros.
- An RX 9070 XT runs the networks, so its movies had a picture. This is a difference between cards, not a regression.
- `RX_VK_NETWORK_KEEP=all` was black for another reason: `716ebbb2bb599f67` and `6ed1fc014dc947c5` were still compiling when
  the runs ended (`not run since`, `12.0 draws left out (not ready)`). It says nothing about what they compute.

## What changed

- `upscale_stub` knows the two programs, and `bf441a181af6af68`, the library's only other program of the last one's shape
  (`totk_movie_network`). The first is stood in for by a copy, the second by a linear upscale; `1afdbe0f53c0184f` runs as it is, so
  the colours and the dither are the game's own.
- `movie_upscale.comp` has an RGBA16F build for them; without push descriptors it is the blit.
- A movie is not offered to the temporal upscaler, the mods' depth test or frame generation.
- Only programs left out reach this: where the networks run, the frame is as before. One small pipeline more is made at the start.

`tests/test_totk_movie_stand_in.py` replays the frame, stale bindings included, through the two functions; it fails without the fix.

## Left

- Seen (runs `i25-fix1080`, `i25-fix4k`, the memory "The Awakening", 1,700 presents of it): the picture at both outputs, the subtitles over
  it, and the two lines `vk: the movie network ... is left out on this card`. Its colours look right; they were not measured against an RX 9070 XT's.
- Not seen: a card of Intel's or an NVIDIA or RDNA 4 card with this change (there the networks run and this code is not reached).
- The library holds six more chains whose last pass has no texture (`a95fc35c66fe5e48` is one of them, a network). No run has
  dispatched one; if a movie did, it would need its own stand-in.
