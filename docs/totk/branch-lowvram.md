# Branch fix/lowvram: cards with 2, 3 and 4 GB

Asked for: the work that is wasted when video memory is short, and the freezes there, without a smaller or blurrier picture. Done 2027-01-01 on this
PC's RX 9070 XT (16 GB, 16 lanes, resizable BAR), which plays the small card.

## How a small card is played

`RX_VK_TEST_VRAM_MB=2048` alone bounds what the renderer's rules see. The allocator still saw 16 GB and the driver refused nothing, so a walk
through Lookout Landing "on 2 GB" held 3,042 MB, which no such card has. New: `RX_VK_TEST_VRAM_REFUSE=1` tells the allocator the small card's
budget too and refuses what goes past it, as a full card's driver does. "A full 2 GB card" below is both.

The runs: the test save, 1280x720 at 100 %, `HOS_ASPECT=1.7778` (else the picture follows the screen's shape, and sides of two shapes do not
compare), the walk `42:LUP/20000` and on, and Hyrule Field at night (the load list's fourth entry) at a run. **Times of the GPU count only from runs
alone on the PC with the frame rate uncapped**: at 60 fps, or beside another game, the same scene took 2.2 to 3.3 ms.

## What was found

- **It starts, loads and runs at 2, 3 and 4 GB**, before this branch too: no lost device, no draw left out, no picture missing.
- **3 and 4 GB are enough** at 1280x720 in Lookout Landing: 2.8 and 3.4 GB used, no frame over 33 ms in the walk.
- **2 GB are not.** About 950 MB of textures are in use at a time there, beside 440 MB of the driver's own, 200 MB of mirrors, 180 MB of other
  buffers and the free space in the blocks. 16,000 to 29,000 allocations were refused in 75 s, and 170 to 300 MB of textures stood in system memory at
  the walk's end (390 MB at 1920x1080).
- **The worst of it is the sun's shadow map** (2048 x 2048, 4 layers, 33 MB). The game makes it when its textures have taken the last of the
  memory, so it went to system memory and stayed there, drawn and read over PCIe in every frame. That alone, with all else in video memory:
  **150.0 fps in place of 199.7**, the GPU's frame 4.5 ms in place of 2.6 (two rounds, no overlap). An old card's link is a fifth to a tenth of this one's.
- **A pool refused a mirror was taken through the whole attempt again** at each part of each frame: 336 times a frame, 3.3 million in
  a minute, all refused.
- **Stutter** is not where a 2 GB card hurts here: walking, 0 to 8 frames over 33 ms a run on either side, no more than runs differ.

## What changed

| Commit | What | Measured |
|---|---|---|
| A refused mirror's size is kept (`mirror_retry.h`, ours) | While the mirror would still not fit, that is the answer | 10 attempts a frame, not 336. Together with the next two rows, against main at 2 GB without the refusals, 4 cores: 138.4, 146.8 and 146.4 fps against 134.6, 141.2 and 140.6: 3.7 % more, ahead in each round, but the rounds overlap. At 1560x720, where the first two rounds drew: 139.0 and 136.2 against 132.0 and 131.1, no overlap |
| Blocks of half the size up to 3.5 GB (`low_vram.h`) | Textures 16 MB (Longshot fb771f309), VMA's default 16, render targets 8 | Free space in the blocks of a full card: 219-243 MB, now 128-196 |
| The targets' pool keeps 48 MB past 97 % (after Longshot 3426d51fb) | It kept nothing there, so each transient target was destroyed and made again a frame later | Targets made new in the walk: 5,044, now 1,545 (reused: 1,150, now 3,933) |
| Textures come back (`vram_return.h`, ours) | Those in use in system memory are copied back on the GPU, at most 32 MB every 10 frames, while there is room | 120 to 310 MB in a walk |
| Targets before textures (`vram_spill_retry.h`, from Longshot 5c98ac7c7) | A target gets memory of its own, then the room of images on their way out, pooled targets and idle staging. The last 64 MB of a card up to 4.5 GB are the targets' alone (ours) | Refused allocations in a run: 8, not 22,000. The shadow map still missed it at the load |
| A target in system memory takes a texture's place (ours) | A sampled texture with memory of its own, the smallest that is large enough, goes to system memory and the target comes | The last three rows on and off (`RX_VK_VRAM_RETURN=0 RX_VK_TARGET_VRAM_RETRY=0`), a full 2 GB card, standing, 8 cores, three rounds: **165.0, 163.4 and 167.6 fps against 123.8, 122.0 and 123.8** (34 % more), 1% low 127.6, 122.3 and 126.7 against 107.2, 101.6 and 106.5. Without this row they gave 4.7 % |

What it costs: 50 MB more textures stand in system memory (330-390 MB at the walk's end). They are only read, and in part.

**No change makes the picture worse**: no level is left out, no texture is smaller, none has another format than before. Compared by eye at the same
frames of the walk, in Hyrule Field, on the map and in the inventory at 2 GB, and of the walk at 4 GB. (Clouds, their shade and birds differ from run to run.)

**The last build**: a full 2 GB card in the walk and in the menus, a full 4 GB card in Hyrule Field, and no limit in the walk: 0 skipped draws, no
FATAL, no lost device, the pictures right. At 2 GB the swap shows in the log: `texture 0x1076a37000 4000x3200 x1 to system memory: its VRAM is for
render target 0x100016cda00 2048x2048 x4`. With no limit and at 4 GB nothing of it runs. The checks that read the files touched: 270 passed, 0 failed.

## Would have traded picture for memory: not in this branch

- **TotK's map and icon sheet as BC**: four 3000 x 3000 images and one of 4000 x 3200 stay RGBA8, as they are wider than the encoder's 2048.
  Encoded in strips they took 180 MB less, and the map looked the same by eye, but BC is a loss where main has none. Built, run, taken out.
- **Textures at most 512 wide** (`RX_VK_TEX_MAX_DIM=512`): 300 MB less. Dotted lines on the ground in the one picture looked at.

## Looked at and left out

- **fb771f309's texture floor** (45 % of the allowance, not 1,800 MB): 216 MB of textures in system memory with it, 176 without: nothing gained. Its
  smaller pool and staging minimums do what the pressure rules do already, and blocks made at the start are filled by the textures anyway.
- **7feb6b176** (pools and target reuse below 4 GB): what was missing was the 48 MB above. Its mips below 3 GB would cost picture.
- **65c7fd0d6**: compactions that give nothing do happen (54 in a run standing still), but they move nothing, and no cost was seen. Its eviction over
  several frames is for bursts at the size of the budget; the walk showed no long frame from one.
- **e206dd67f**: no written binding of TotK's is over 1 MB ("0 bindings followed"), and 1.3 MB a frame are written back in all.
- **764aa8687**: about 21 copies a frame go into the write-back shadows, a few pages each. Nothing to win.
- **65e544b3c, the faster BC3 encoder**: the same blocks out (1,152,000 blocks of the game's pictures: none differs, 35.5391 dB both; of a million of
  noise 8 differ). But the GPU's time for an array went from 695 to 684 us and is 0.03 ms a frame at the load. Not worth a change; no shader of the
  game's is prepared again for it.
- **The spare block near the limit** (TotK Recomp 57067b85): it does not happen here. At a full 2 GB the spare block was let go 6 times in a run and
  18 made, with the mend 5 and 17; at 3 GB 4 and 29, with it 4 and 33. VMA keeps the emptied block. Not changed.

## The top levels main leaves out at 2 to 4 GB

In Lookout Landing there are none to give back: the one texture with a level left out (the ground's, 2048 x 2048 x 121) loses it with 16 GB too, by
`RX_VK_TEX_MAX_MB`, and `RX_VK_LOW_VRAM_MIPS=0` at 4 GB changed nothing. What a card under 8.5 GB does lose is RGBA8 for the finer ASTC textures
(`astc_bc_policy.h`). A 4 GB card had 650 MB to spare here; whether that holds elsewhere or at 1920x1080 was not measured.

## Not tested, and left

- No old card: what 4 lanes of PCIe 3 make of it, a card without resizable BAR, NVIDIA's refusals and an integrated GPU with 8 GB are unknown.
- With 2 GB some 330 MB of textures still do not fit in Lookout Landing, and which ones stay out is by chance.
- The mirrors get 256 MB on a card up to 4.5 GB (`mirror_budget.h`, another branch's file), with 650 MB free on a 4 GB one.
- An allowance within 16 MB of the count is taken for one past it (AMD's way of saying so): a card just full is treated as 10 % over.
- `test_bc_storage_views` fails on main too (the text it looks for is gone; it asks for a GPU and is skipped in a whole run); `test_driver_env_choose`,
  `test_sandbox_linux` and `test_udmabuf_limit_unreadable` are for Linux.
- `longshot_romfs.idx` was read as damaged on 2027-01-01 at 17:34, unchanged since its build and good an hour before; made again, it was fine. That looks
  like this PC's known fault of wrong bytes in cached files (2026-12-24), once more.
