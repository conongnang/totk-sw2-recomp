# fix/port-gpu: six upstream fixes in the renderer (2026-12-24)

From [upstream-2026-12-24.md](upstream-2026-12-24.md). T: TotK Recomp, L: Longshot. Each fault was found in this fork's code
first. The game was not run here.

| Item | Fault here | Change | Test |
|---|---|---|---|
| T d276e191, the recorder's stores | `Recorder::loop` published `R` with a plain store, which on x86 may be seen before the write-combined stores of the commands just recorded; a thread that saw it could end or submit an unfinished command buffer. `post_part` handed a part over the same way after uploads into mapped memory | `store_fence` (SFENCE) in `publish_run`, the only way the loop publishes `R` (3 places), and in `post_part` before the part is published | `test_recorder_parts.py`, case `fence`, 2 controls |
| L be0b22e2c, the queue's lock | `movie_upscale_prewarm_dispatch` submitted and waited on `dev.queue` with no lock, while the start-up screen presents on it | under `dev.present_mu`, held submits sent first | `test_movie_upscale_prewarm_lock.py` (Longshot's) |
| L 2ad7e80a5, a translation's pools | `~Translation` allocates; refused, the exception left a destructor and ended the process | caught; those pools are freed | `test_translation_pools.py`, `refused` cases |
| T 5634209c, an icon's last pass | a full-screen pass into one colour target an earlier icon had used was taken for a cube map's face and could be left out | `begin_pass` marks the depth target of an icon-shaped pass (`icon_frame`); a square D32 pass with a depth target marked in the same frame gets its pipeline | `test_no_stutter.py` replays the capture, 1 control |
| L d69514ca9, the header only | `GpuWriteHistoryBTree::publish` cut a leaf's first span and left `min_lo` | `min_lo` follows, both places | `test_vk_tex_btree_get_fast.py`, 2 controls |
| T 06f29fe7, FSR 4 only | AMD's library does not check `vkAllocateMemory`; its context without memory was used | `fsr4_memory.h`: refusals counted, such a context destroyed, FSR 4 off for the run and the frame drawn without it; AMD's device-coherent memory types masked where others are left | `test_fsr4_memory.py`, 1 control |

## Notes

- **Other places that publish or submit.** `parts_done` and the queue's lock are locked instructions, which drain the
  write-combining buffers. `Recorder::start` stores `R` with no recorder running. `flush` of a part's chunk needs no fence:
  the recorder submits only at the part's packet, after `post_part`'s. Without the recorder thread's hand-off by part the
  producer submits itself, after `R`.
- **Cost of the fence**: one SFENCE each time the recorder catches up, each 64 KB of packets, and each part, never one a packet;
  tens of cycles with nothing to drain (reasoned, not measured). The stats line's "batches over frames" bounds the count.
- **Cost of `min_lo`**: a compare, and at most a store, only where a write cuts a span's start; nothing on a lookup.
- **Other submits without the lock.** `vk_coopmat.cpp` and `vk_pcie_link.cpp` submit while the device is made, and FSR 4's
  preparation in the setup's `--prepare-shaders` run, which has no window: no other thread uses the queue then. Every other
  submit, present, bind and queue wait was read and holds its queue's lock, but for the `RX_VK_BENCH` diagnosis.
- **The icon's condition** (square, D32, two colours or more, then the same depth target in the same frame) is the Switch 1
  game's, as the rule before it was. No size is in it. The Switch 2 Edition's own icon passes were not looked at: with another
  depth format or a pass that is not square, neither the old rule nor this one would see them.
- **FSR 4**: a crash inside AMD's own creation (it may map memory it did not get) is not prevented. This renderer does not
  enable the device-coherent memory feature, so a driver should not offer those types at all; the mask is a guard.
- Not taken: the font cache's retry of d69514ca9; the audio, Intel, DirectInput and staging parts of 06f29fe7.
