# fix/view: grass and scenery drawn further (2026-12-24)

Two rows on Graphics > Detail. Nothing here was seen in the game: no run was made. Both rows stand at the game's own by
default.

## 1. Grass distance moves the grass (`e526dec9d`)

**Gap**: the row scaled the near grass map alone. Every kind of grass divides its distances by the view's detail factor
(`[view + 0x4c]`, tan(fov / 2), held at 0.2454 or more), which nothing touched, so 200 % drew no more (runs sq-g200,
sq-hf200) and took 28 MiB.

**Change**: 22 inline rules (`game/sites/sites.toml`, `totk.grassBlade` to `totk.grassRingEnd`), TotK Recomp's 3a44f29b,
254c87a7 and 131d914b found again. The matches are one to one by code shape, constants and the class names in the vtables:
sure. Added to theirs: the turf blades' two loads, without which the turf would have a gap where the crossed turf takes over.
The far ring's fade-out is changed where the scene's constructor makes it, so the shader and the CPU's cull agree.

**What holds a value back**: grass is drawn from three grids of 32 x 32 cells round the camera (`f_8069df54`), 62.5, 125 and
250 m across. Past a grid nothing is loaded, and grass not yet faded out there would end in a line. So:

| Grass | Fades out at (50 degrees) | Grid's edge | At 200 % |
|---|---|---|---|
| Tall blades | 25 m | 31.25 m | 31.25 m (x1.25, from 125 % on) |
| Turf blades, flowers | 12.6 m | 31.25 m | 24 m (the factor's floor stops it at x1.9) |
| Crossed turf | 40 m | 125 m | 76 m (the same floor) |
| Nearer far ring | 50.8 m | 125 m | 101.6 m |
| Outer ring, cover | 120 m, 122 m | 125 m | the game's |

The row ends at 200 % (was 400): the floor leaves nothing to gain. The lists of cells are bounded by the game (0x400, a
whole grid) and filled without the factor, so a smaller one walks further into a list and cannot overflow it. The command
memory more draws take was not measured; the drawing code asks for more when it runs out. The near map follows the blades
(125 % at most): 6 MiB more in the grass heap.

**Switch**: `HOS_TOTK_GRASS_REACH=0` leaves every distance the game's (the map still grows, to 125 % at most).

**Checked**: `tests/test_totk_quality.py` (each site's instruction, value and register; no kind past its grid; off with the
switch or one site missing; fails on main: no such sites), `test_drawn_writeback.py` (the cut map's side).

## 2. Draw distance (new row: Game's, 120, 135, 150 %)

**Finding**: TotK Recomp's 00f2d1d4 changes files, not code, and the Switch 2 Edition has the same files:
`RSDB/ActorInfo.Product.143.rstbl.byml.zs` is the base game's (the upgrade pack does not replace it) and holds a
DisplayRadius and LoadRadius for each of 15,376 kinds of actor. So the radii are the console's 1.4.3 ones.

**Change**: `host/totk_distance.c` serves the table rewritten from the game folder's `cache/totk-distance/`, made at each
start from the player's own game, as the HeapDef and the layouts are: the scenery's DisplayRadius times the setting, to
1000 m at most. On the real table 8,505 kinds change. `ActorInstanceHeap` and `Actor` grow by 32 MiB (120 %) or 64 MiB
(135, 150 %); if they were not grown the radii stay the game's.

**The memory, from the game's placement files** (map, caves, sky, castle; a 200 m grid at four heights; every actor counted,
also those of other points of the story, so rather too many): more instance heap than today at 120 / 135 / 150 %: median
1.2 / 4.3 / 7.8 MiB, 99th percentile 5.9 / 16 / 27 MiB, worst 14 / 35 / 44 MiB (1,825 more actors, near -4400, 2600). The
Depths' and dungeons' own files are not in the count. Actors within their drawn range, estimated:

| Place | Game's | 120 % | 135 % | 150 % |
|---|---|---|---|---|
| Lookout Landing | 5,471 | 5,793 | 5,975 | 6,203 |
| Hyrule Field | 4,108 | 4,306 | 4,459 | 4,649 |
| Kakariko | 4,995 | 5,305 | 5,680 | 5,989 |

**Left out**: `AreaMiddle0DistanceScale` in `Pack/ResidentCommon.pack.zs` (5 to 6, 7, 8 in TotK Recomp). The fields beside it
say how often a distant actor is computed (CalcSkip, ClothSkip, ForbidPushJob); by name it is not a drawing distance, and it
would cost processor time. Not traced in the code. The terrain's own detail is in neither.

**Checked**: `tests/test_totk_distance.py` (new: a table and a HeapDef built there; cut or foreign tables refused; nothing
without the grown heaps or in another game). **Not proven**: that more is seen, any limit on the number of actors besides
the heap, the cost.

## What a run would have to show

`RX_VK_DRAW_STATS=<folder>` and an empty `<folder>/draw_stats.now` made while standing still write one frame's primitives by
program: compare the sums, and the grass's programs, between two runs at the same place and time of day.
