# Branch fix/host: the host calls TotK needs before a save loads, cores, movies

Work of the `fix/host` branch (worktree `D:\git\totk-sw2-wt\host`), from `main` at `eda24663`, 2026-12-03. The plan it
follows is `notes-host-plan.md` (sections 4, 5, 11, 12). progress.md is left to the merge.

## What changed (commits on fix/host)

| Commit | What |
|---|---|
| `6006af5e` | `host/nn_fs.c`: HLE `nn::fs::GetSaveDataSize`, `GetSaveDataSizeMax` (both answer 0x6760000 bytes, journal 0x2c000) and `ExtendSaveData` (raises the size told). They were lifted SDK code, which reaches the file-system proxy and aborts on the empty reply. |
| `94587cb3` | `host/mkw_glue.c` `hos_game_cores`: 6 for TotK's build (main.npdm cores 0-5), so `GetThreadAvailableCoreMask` is 0x3f; log `threads: 6 cores, the ones TotK's main.npdm allows (0-5)`. `host/nn_applet.c` `GetCurrentGraphicsScale`: tier 0 for TotK (log `oe: GetCurrentGraphicsScale -> 1.00, tier 0`). |
| `eae3113b` | `host/nn_video.c`: the SDK 20.5.22 `nn::codec` names TotK's movie shim (subsdk0 `multimedia_compat_nx`) calls, for VP9, VP8 and AV1: `InitializeXDecoder` (both forms, no output mode), `CalculateXDecoderWorkBuffer`, `GetXDecoderSubmissionReadyEvent(SystemEventType**, decoder)`, `MakeDecodeImagePreference(..., CodecMode)`, `InitializeDecoderImagePool(..., CodecMode)`, `GetDecoderImagePoolNativeImageHandle`. |
| `e09e63db` | `host/nn_video.c`: an SDK 20 preference (tagged `PREF_SDK20`) sizes a non-RGBA pool as its NV12 picture (w*h*3/2), not 4 bytes a pixel; `HOS_VIDEO_LOG` says each preference, pool size, finalized decoder and ready event. OoT's SDK 22 path is unchanged. |
| `c0c16872` | `builder/crates/build-driver/src/hle.rs` `KEEP_LIFTED`: `nn::movie::Initialize`, `IsInitialized`, `Finalize` are no longer stubbed (the SDK's code runs; it allocates the movie library's TLS slot). Unit test `kept_lifted_names_are_os_facing`; `cargo test -p build-driver --lib hle` passes (2 tests). |

## How the runs drive the game (input)

- Longshot has scripted input: `HOS_INPUT_SCRIPT="<s>:<button>[/<ms>],..."` (host/nn_hid.c), and with
  `HOS_INPUT_FRAME_CLOCK=1` its seconds are the game's presents / 60, so a script holds across load-time differences.
  Scripted presses count with the window in the background.
- **Continue from the test save**: `HOS_INPUT_SCRIPT=22:A,26:A,30:A` with `HOS_INPUT_FRAME_CLOCK=1`. The title menu
  is up by ~1200 presents; A on Continue opens "Select save data to load" with the newest slot highlighted (Yamiyo
  Shrine, 12/03/2026 6:24 PM = `slot_05`), A on it asks "Load save data?", A on Load loads. The world is up at
  ~2160-2400 presents (36-40 s).
- `HOS_INPUT_LIVE=<file>` (lines appended while the game runs are presses, timed from when read) only works when the
  file is in a folder the sandbox grants: the game runs confined (AppContainer) and HOS_INPUT_LIVE's path is not
  granted (`build-core/src/files_rules.rs` SWITCH_DIRS/SWITCH_FILES). Put it in the shots folder:
  `-Env @{HOS_INPUT_LIVE='...\work\shots-<run>\live.txt'}` with `-Shots`. Steer by the newest `vk_*.png`.
- `scripts\totk_run.ps1 -Env @{...}` takes a hashtable only when the script is called with `&` from PowerShell, not
  through `powershell -File`.
- Menu paths found (from the loaded save): PLUS opens the inventory (Weapons; Armor is the leftmost tab, R moves right,
  System is the rightmost with Save, Load, Options...). MINUS opens the map; L once is the Adventure Log; LEFT then
  DOWN x4 is Memories; RIGHT, DOWN, A opens "View Memory" (it picked memory 04 "An Unfamiliar World",
  `Event/Movie/Dm_ZE_0004_PreRender.webm`); A plays it. As one script:
  `22:A,26:A,30:A,46:MINUS,49:L,51:LEFT,52:DOWN,52.5:DOWN,53:DOWN,53.5:DOWN,56:RIGHT,57:DOWN,58.5:A,61:A`
  (the movie's decoder is made at ~3600 presents).

## Runs (profile `work\profile-totk`, pristine save put back before each; logs `work\run-h*.err`)

| Run | Build | Result |
|---|---|---|
| h1, 120 s | fs + cores + scale | Continue loads `slot_05` (Yamiyo Shrine, Link in the shrine at 4500 presents). No `GetSaveDataSize` call, no abort, no IPC line. 4516 presents: the worktree's game folder had no program cache, so the first start translated every shader; 40 "ran without a core after 2000 ms" lines while Presentation Thread held core 1 doing it. |
| h2, stopped at ~60 s | same | `threads: 6 cores ...`, tier 0; 60 fps; **0** "ran without a core" (warm cache): the h1 stalls were the first start, not the six cores. HOS_INPUT_LIVE outside the granted folders was never read (no `hid: live input` line). |
| h3, 300 s | + codec overloads | Live steering to Memories. `video: VP9 decoder ready on vp9 (1920x1080)`, then the decoder was finalized and the game crashed: write to guest 0x198 at main 0x82c46ae0 (player+0x6f8 NULL). |
| h4, h5 | same, scripted, + video log | Same crash, reproduced by the script alone. The log showed the shim's Configure failing after the ready event and before any pool. |
| h6 | + NV12 pool sizes | Configure succeeds: 8 pools of 1920x1080 NV12 (0x2f8000 each) registered, 8 acquires; no crash at start. The screen is the memory's pale loading screen; ~25 s later a crash, read of guest 0x8 (lr 0x8290f474). |
| h7, h8, 110/100 s | + nn::movie lifted | No crash to the cap. `StartVp9Decoder` is called (HOS_HLE_STATS), `MediaExtractorWorker` opens `content:/Event/Movie/Dm_ZE_0004_PreRender.webm` (HOS_FS_TRACE), but **no input is ever submitted** (no `SubmitVp9DecoderInputBuffer`), so no picture; the loading screen stays. |
| h9, stopped at ~100 s | same | Manual save: PLUS, R x10 to System, A on Save, UP, A: `gmd::SaveDataMgr` wrote `slot_01` and `fs: save: published 4 files`, no abort, no `GetSaveDataSize`. |

## Findings

- **GetSaveDataSize / GetSaveDataSizeMax / ExtendSaveData are not reached** by Continue (h1-h9), by a manual save
  (h9) or by a new game's first saves (main's run m2a). Their only callers are in main+0x207ed68 (0x8209ed68), which
  is slot 0x110 of the vtable at 0x8384a9b0 (installed at 0x80f00d64, an object of 0x28 bytes), a flow or AI node
  class registered by hash 0xe3ff6789 (0x80f00de0) with outputs "Success" and "Failed". It first creates the "savc"
  cache storage at 0x6760000 bytes (0x821163d4: Unmount savc, DeleteCacheStorage, CreateCacheStorage), then compares
  the save's size with its maximum, and on a difference unmounts "save", calls `ExtendSaveData(uid, max, journal)` and
  mounts it again. Which flow runs the node (an upgrade from a Switch 1 save, the upgrade pack's first start, Zelda
  Notes) is not known. The HLEs are in the image (`image.json` hooks) and answer equal sizes, so the node takes its
  Success path without extending, whenever it runs.
- **Six cores**: the build-id gate holds when `hos_cores()` first runs (the `threads: 6 cores` line, from MainThread,
  is in every run since h2). Havok's `hkHardwareInfo` (main+0x11bff28) stores popcount(mask) = 6.
- **GetCurrentGraphicsScale**: TotK stores w0 at its oe state +0xc (main+0xc0c2ac) and on notification 300
  (main+0x2c1de78, object +0x2dc), then maps 1 and 2 to a byte of its render settings and anything else to 0
  (main+0x2c1dd98). It now gets 0 whatever output size is chosen.
- **TotK's movies**: main's player (0x82c4470c) makes a 0xaa00000-byte heap, a `movie::Extractor` and, per video
  track ("video/x-vnd.on2.vp9" is type 3), `movie::Decoder(3, format 4, mode 1)`; RegisterClientEvents, then Configure
  (`movie::detail::DecoderAdapterImpl<VideoDecoder, VideoFrame>`, subsdk0 0x83c5ba78). A failed Configure deletes the
  decoder, and main does not check: it writes through the renderer it never made (the 0x198 crash). The adapter's
  Configure sizes the decoder's memory from `CalculateDecoderImagePoolBuffer` (2 calls, count 1) and the work buffer,
  then allocates input buffers of "max-input-size" = w*h*3/2 from the same heap; at 4 bytes a pixel they did not fit
  (result 17). The pictures are read back with `ReadDecoderOutputImageNv12` (format 3); the native-image handle path
  (`VideoFrame` pixel storage 3) is not taken.
- **What is left for the movie**: after `Start`, nothing feeds the decoder. The client gets an input buffer only when
  the adapter's count at +0x528 is above 0 (`DecoderAdapterImpl::AcquireInputBufferIndex`, 0x83c5c2c0); the adapter
  thread (`ExecuteDecoderAdapterThreadBody`, WaitAny at 0x83c5a4b8) adds one each time the holder at +0x330 fires: the
  holder made from `VideoDecoder::GetInputReadyEvent`, i.e. our submission-ready event (`hos_system_event_init(event,
  0)`, signalled at creation, at guest address 0x11a2200 in h7/h8). Next: log in `nn_os_sync.c` `wait_any` which holder
  wakes for that multiwait, and whether main's player asks for input (`movie::Decoder::AcquireInputBufferIndex`, vtable
  +0x48) and reads samples from `movie::Extractor` (the extractor thread opened the file). HOS_HLE_STATS in h8 showed
  no codec call after Start other than the 8 acquires.
- `nn::movie::Initialize` as a stub allocated no TLS slot, and the SDK's MediaExtractor then used slot 0 (its global
  read at 0x841d5914 was never set); with the SDK's own code (c0c16872) the h6 crash ~25 s after the movie began did
  not come back in two runs to the cap (h7, h8).

## Tools used (under work\dis\, not committed: they read the main checkout's `work\build\image\image.bin`)

- `dis.sh <addr> [bytes]`: a slice of image.bin wrapped by `llvm-objcopy -I binary -O elf64-littleaarch64` and
  disassembled with `llvm-objdump --adjust-vma` (MSYS2 UCRT64's llvm tools).
- `plt.py <addr>...`: the symbol a PLT stub reaches (its GOT slot's value named from image.json's exports and hooks);
  `modplt.py <module> [filter]`: every PLT stub of a module and its bl callers; `callers.py`, `callers_mod.py`: bl/b
  sites and data words that reach an address; `adrp_page.py`, `xref_global.py`: adrp references to a page.

## Left to do

1. The movie's input (above), then check pictures and the sound against the memory.
2. Find the flow that runs node 0xe3ff6789 to see the save size path in a run.
3. The OS-facing stubs TotK still calls at a memory: none left in the movie path; `nn::vi::Finalize` is a logging stub
   (harmless).
