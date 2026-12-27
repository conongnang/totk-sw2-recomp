# fix/atlas: a WriteTexels marks only what it wrote, and a ReadTexels waits only for the GPU's own writes

## What was found

In a walk through Akkala Highlands by day (RX 6800, i7-13700, 40-100 s of the run, main at `a6508d7`) about 30 frames in a row took
21-35 ms. In each, the render thread uploaded one texture whole: `0x1084ce8000`, 5120x5120, 7 levels, NVN 0x49 (BC4), 17,386 KB,
3-10 ms of uploads. It is TotK's terrain roughness atlas: the game reads the material textures of new terrain back with ReadTexels
and writes them, a cell at a time, into the atlas with WriteTexels.

- `texture_texels_written` stamped all of the texture as written, however small the region was. The upload takes what is stamped,
  so each cell loaded 17 MB again.
- `read_texels` waited for the render thread and all GPU work before it (`finish`) also where the GPU never wrote the texture:
  up to 8 such waits in 600 presents, up to 24.4 ms each.

## What changed

- `RX_VK_TEXELS_PART` (on): `texture_read_texels` gives the storage it wrote as runs (whole blocks of a block linear texture, rows
  of a linear one), and only those are stamped. A 256x256 cell of the atlas is 64 KB. The whole texture as before where the GPU drew
  it, in a virtual pool, and where the runs are not known.
- `RX_VK_READ_TEXELS_NO_WAIT` (on): a ReadTexels of a texture the GPU never drew, with no page ever written back from a mirror,
  reads the game's memory at once. The others wait as before.

`tests/test_write_texels_no_wait.py` checks both, with nine new ways to get them wrong.

## Measured

In Hyrule Field, three runs each way in turn on one build, every run on the same route (progress.md has the table and how it was timed):
1% low 54.5, 57.0 and 54.9 fps as it is; 42.0, 47.8 and 45.6 with both switches at 0. Frames over 16.7 ms: 35, 25, 29 against 115, 60,
78. Frames with over 2 ms of uploads: 2, 3, 3 against 56, 36, 35. The log names the atlas uploaded with 96 to 224 KB, once 5,738 KB,
where it was 17,386 KB each time.

An earlier comparison in the Akkala Highlands is not used: enemies' hits took some runs off the route, and the runs that kept to it
did not agree on a gain (51.4 and 54.1 fps with the fix, 43.5 to 51.2 without).
