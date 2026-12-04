# fix/bloodmoon: Blood Moons far too often, especially after teleporting

Branch `fix/bloodmoon` (worktree `D:\git\totk-sw2-wt\bloodmoon`), 2026-12-04. The user reported, from their own play on
main's build, that Blood Moons came "way too often, especially teleporting to different places". They were TotK's
**panic Blood Moon**. The game starts one when its resource memory runs short during a load, to unload the world. It ran
short because the host never gave back the room of the blocks the game freed. One fix in `host/hos_mem.c`.

## The cause

TotK's resource memory is a virtual address heap ("Resource Memory" thread; the HeapDef's `VirtualAddressMemory`). It
takes memory from the system by pages, outside the main heap:

- **A large block** is an address region plus pages: `nn::os::AllocateAddressRegion`, then `AllocateMemoryPages` over
  all of it (main+0x36b0cc / +0x36b0dc in the Switch 2 Edition, the laid-out image's `0x8038b0cc`).
- **Freeing a large block** calls `nn::os::FreeAddressRegion` and nothing else: there is no `FreeMemoryPages` first
  (main+0x354054, image `0x80374054`; the block's size then leaves the heap's own count at +0x108). On the console,
  freeing the region takes its pages with it.
- **The room it may still map** is total - used, read from `nn::os::QueryMemoryInfo` before each allocation (image
  `0x8037ada4` and `0x8037ae18`: `(total - used) & ~0xfff`, less a page).

The host counts the pages the game maps (`mapped_bytes`, since Longshot 11-13, so that a game cannot map without
limit). It added a block's pages to the used memory it reports (`hos_used_memory`) and took them off only in
`FreeMemoryPages`. `hos_region_free` discarded the region's pages but left them counted. So every large block the game
loaded and freed stayed "used". After a few loads, total - used read 0 while the game held far less. Its resource
system then raised its memory shortage flag, and the sequence node `SeqExecuteRequestBloodyMoonIfMemoryShortage` asked
for a Blood Moon. The node reads the reason bits at +0x218 of a world-manager component (image `0x8208ffb0`). The
Blood Moon unloads and loads the world again, which frees and maps again. With the free room still read as 0, the next
load ran short too: a Blood Moon at every load, and on the Lookout Landing slot a loop of them.

How much room there is: the game sets its heap to `align_down(total - used, 2 MB) - 0x43400000` (1076 MiB kept back;
image `0x80cc712c..0x80cc7310`). With the host's 9,809 MB total that is a heap of 8,638 MB and about 1,077 MB for the
resource memory's pages. This is the console's arrangement (the same code, the same total), and it is unchanged here.
The HeapDef's own `VirtualAddressMemory` reads 2,125,824 KiB (2,076 MiB), against 1,101,824 KiB on Switch 1, but the
code keeps back 1076 MiB whatever the table says. Room was never the problem: the lost frees were.

## The evidence

- **The game says why.** The function that sets the shortage bits prints them through the game's own log
  (`nn::diag`): "MSF" then a letter for each new bit (image `0x82086650..0x82086768`; bits 0..11 are B, Bp, A, R, Rf,
  P, T, Ph, Rb, Cs, Bd, Rr). Every Blood Moon here came right after `game: MSF` / `game: R`. R is bit 3, set from bit 7
  at +0x10 of the resource system's object (`[[[[GOT 0x83acfb70]]+0x20]+0x38]`, read at image `0x82086304`). The
  user's own play log (`work\play-profile-play.err` on main) holds four `MSF R`, each followed by the Blood Moon movie
  (`video: a movie of 520 pictures`).
- **The count.** Before the fix the log's `mem: the game's mapped pages` only ever went up, to 1,024 MB, and never
  came down, not even through a Blood Moon that unloads the world. After the fix it goes up and down (683 MB peak at the
  title and Lookout Landing, then about 1,000 to 1,068 MB through three loads). The game keeps its resource memory nearly
  full as a cache and evicts, as on the console.
- **The free path.** Static: the large block's free at image `0x80374050` is `bl FreeAddressRegion` (PLT `0x82cb98f0`)
  with no `FreeMemoryPages` (PLT `0x82cb9900`). Run bm-3's first `FreeAddressRegion` with pages in it held 388 KB, at the
  title.

## The fix (commit bdedb4b9)

`host/hos_mem.c` `region_free_unmap_locked`, called from `hos_region_free`: the pages still mapped in a region being
freed leave the count of mapped pages, and so the used memory `QueryMemoryInfo` and `svcGetInfo` report. This is what
`FreeAddressRegion` does on the console. Pages freed with `FreeMemoryPages` first are not taken off twice: the count is
by 4 KB page bits. The log says it once: `mem: a freed address region held N KB of mapped pages: unmapped with it`.
The fix is generic, not gated on TotK: it is the system's behaviour, and every game that frees a region with pages in it
was charged the same way.

Test: `tests/test_region_free_unmaps.py` (commit f970c1d7). It compiles the actual page count, `hos_used_memory`,
`region_free_unmap_locked` and `hos_region_free`. It checks that a region freed with its pages mapped gives them back,
that pages freed first are not taken off twice, that another region's pages stay counted, and that 64 loads of 128 MB
leave the used memory where it was. It fails on main ("a region freed with its pages mapped takes them off the count").
`tests/test_vcore_region_free.py` got a stand-in for the new function.

## Runs

All from the test save (`profile-totk`, `-Pristine`), `HOS_INPUT_FRAME_CLOCK=1`. The Lookout Landing slot is the quick
repro that fix/qa found (`22:A,26:A,29:B` then three `DOWN/300`, `A`, `UP`, `A`; in-game 1:00 PM).

| Run | Build | What | Showed |
|---|---|---|---|
| bm-1, 150 s | main's code | Lookout Landing slot loaded from the title | mapped pages 390 → 1,024 MB, never down; then `MSF R` and a Blood Moon movie 5 times in 100 s (log lines 1730, 2517, 3059, 3457, 3785), the red sky and the Blood Moon's monsters at frame 3600: **the panic loop** |
| bm-3, 150 s | the fix | the same | **no `MSF`, no movie**; Lookout Landing at 1:00 PM in daylight to the end (frame 8400, 2:30 PM); mapped pages up and down (peak 683, then 1,024 at the load) |
| bm-4, 180 s | the fix | Lookout Landing, then System > Load of Kakariko (7:15 PM), then System > Load of Hyrule Field (6:25 PM) | three loads, **no `MSF`, no Blood Moon**; mapped pages 1,006 to 1,068 MB, coming back down after each load |
| bm-5, 157 s | the fix, `HOS_FPS_MAX=120` (main's run script, `-AfterPresents 17000`) | Lookout Landing at a cap of 120 | 120.0 fps, `speed 1.000`; **no `MSF`, no Blood Moon**; the clock below |

A run with 1,000 MB more after the heap (`HOS_TOTK_VAM_EXTRA_MB`, a test switch, not kept) was planned to check the
room hypothesis. It was dropped when the static read of the free path found the lost frees.

## The other hypothesis: the game clock (ruled out)

TotK's clock runs 1 in-game minute a real second (a 24-minute day). Run bm-3's HUD clock against presents at 60 fps:
1:00 PM at frame 3000, 1:10 at 3600, 1:30 at 4800, 1:50 at 6000, 2:10 at 7200, 2:30 at 8400. That is 10 in-game
minutes per 600 presents (10 s): the right rate. The `totk:` lines say `60.0 fps, speed 1.000`. At a cap of 120 (bm-5): 1:15 PM at frame 7200, 1:25 at 8400, 1:45 at 10800, 2:10 at 13200, 2:30 at 15600,
2:40 at 16800. That is 85 in-game minutes in 9,600 presents (80 s at 120 fps), within the HUD's 5-minute steps of 80:
the same rate as at 60. The clock does not follow the frame rate. The real-time step (`host/totk_frame.c`, fix/realtime2's) was not changed.

## What is left

- **A scheduled Blood Moon** (the one on its timer, at midnight) was not seen in a run: no slot of the test save reaches
  midnight within a run's few minutes. The fix does not touch it. It changes only what a free of an address region gives
  back, and the scheduled path (`QueryIsBloodyMoonDay`, `IsForbidNormalBloodyMoon`, the world manager's timer) reads no
  memory figure. A panic Blood Moon can still happen where the console would start one (a real shortage).
- **Teleporting** itself (the map, a travel point, confirm) was not scripted: picking a travel point needs the map's
  cursor moved to it. The System > Load loads in bm-4 stream a whole new area in as a teleport does.
- **The user's own play** should now see a Blood Moon only on its schedule. If one comes at a load again, look in the
  log for `game: MSF` and the letters after it: another reason than R is another cause.
- The resource memory runs nearly full (1,068 of about 1,077 MB at peak in bm-4) by design. If a reason R comes back
  with frees counted, compare the console's figure for "used" at boot (the host says program + 16 MB, 93.5 MB).
