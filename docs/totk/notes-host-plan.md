# Host work plan: booting TotK Switch 2 on Longshot's host

The Horizon OS / `nn::` work needed to boot TotK Switch 2 (main build `6fc84352`, SDK 20.5.22) on Longshot's `host/`. The
items are in the order the game reaches them. This note comes from reading the code only: no build and no run. Offsets
are in TotK's main (`main+0x...`, module-relative, before the image base), found by disassembling the extracted ExeFS
with capstone. The symbols are main's imports, as listed in `docs/totk/data/`.

Main's 745 imports split three ways. 353 have a host HLE, 98 get generated logging stubs (`[a64] unimplemented import
<sym> (lr ...)`, return 0, `host/hos_hostcall.c` `a64_unimplemented`), and 294 run as lifted SDK code. The lifted ones
that matter here are the 7 `nn::fs` functions below, `nn::diag::detail::AbortImpl(Result const*)`,
`nn::time::StandardNetworkSystemClock::now` and the `nn::hid` vibration classes. Lifted SDK code that reaches a service
gets an empty CMIF success (`host/hos_svc.c` svc 0x21: `ipc: handle %#x command %u (...): answered empty`, the first 64
logged). Longshot notes that the SDK's fs client aborts on that reply (`host/nn_fs.c` above `MountRom(char const*)`).
Unresolved imports (29 `porter::global::*`, 8 `glslc*`) bind to trampolines at 0x07000000
(`builder/crates/image/src/build.rs` `trampoline`). `builder/crates/lift/src/whole/files.rs` `imports_c` gives every
hook the host lacks a logging stub, these included, so a Porter call also logs once and returns 0. It does not stop the
game, as `longshot-coverage.md` says. A zero return is still a NULL `instance()` that main then dereferences (section 9).

## 0. What comes before the host (blocking, not host work)

| Item | Where | Note |
|---|---|---|
| Two-package NUP | `builder/crates/game-files` NUP reader, `read.rs read_exefs` | Take ExeFS and RomFS from package 0. Package 0's RomFS holds all 15,654 add-on files at the same sizes (checked against the extracted trees), so package 1 can be ignored for the RomFS index (`host/romfs_index.c`). |
| Build gate | `checks.rs SUPPORTED_BUILD`, `hos_main.c hos_game_is_*` | Add `hos_game_is_totk2()`: `hos_main_build_id` == `6fc84352f8ff29908d3e708f11be183a9593c8e6`. Every TotK change below goes behind it. |
| Boot entries | `lift/src/whole/files.rs` (by symbol) | TotK's sdk exports `_init_libc0/1/2`, `nnosInitialize`, `nninitInitializeSdkModule`, `nvnBootstrapLoaderInternal`; main exports `nninitStartup` (main+0xca7110) and `nnMain` (main+0xc0b0d0). Nothing to change. |
| NPDM | `main.npdm` | Main thread: priority 44, core 0, stack 1 MiB. Thread caps: priorities 28-59, cores 0-5. System resource size 0x4800000, 39-bit address space, program id 0400F2C0115B6001. `hos_thread.c hos_boot_main_thread` hard-codes priority 44 and core 0, which already match. |

## 1. Process start, before nnMain

| Step (TotK) | Longshot now | To do | Log that shows it |
|---|---|---|---|
| `_init_libc0`, `nnosInitialize` (lifted SDK 20.5.22): svcGetInfo | `hos_svc.c get_info` answers ids 0-38, including the Switch 2 ids 24-38 | Nothing, unless an id is missing | `svcGetInfo: unknown id %#x/%#llx (lr ...)` |
| `nninitInitializeSdkModule` | Not run (`hos_main.c`, after `_init_libc1`) | Nothing | none |
| `nninitStartup` main+0xca7110: `oe::SetCpuBoostMode(1)`, `os::QueryMemoryInfo`, `os::SetMemoryHeapSize`, `os::AllocateMemoryBlock`, `mem::StandardAllocator` over 60 MiB (`malloc`), `os::SetMemoryAllocatorForThreadLocal` (lifted, pure SDK) | All HLE (`nn_applet.c`, `hos_mem.c`) | See section 2 for the heap size | `game: [Memory Profile] ProgramSize : ..., Total Available Memory : ..., Total Used Memory : ...` (TotK's own line through `diag::detail::PutImpl`, `nn_diag.c`), then `heap: N MB at 0x1000000000` (`hos_mem.c SetMemoryHeapSize`) |
| Each module's `DT_INIT` (`_init` main+0x1101040): `__nnmusl_init_dso`, then `nn::ro::ProtectRelro` (main+0x1101160, also imported by subsdk0), then `init_array` | `ProtectRelro` is a generated stub returning 0 | HLE returning 0 (section 9) so the log stays clean | `[a64] unimplemented import _ZN2nn2ro12ProtectRelro...` at boot |

## 2. Memory

- **What TotK asks for.** `nninitStartup` calls main+0xca7218, which computes the heap as `align_down(info.total_available - info.total_used, 2 MiB) - 0x43400000` (1076 MiB). The 1076 MiB reserve is the Switch 1 `VirtualAddressMemory` value: the call also passes 2076 MiB (the Switch 2 table's value) and 5940 MiB in other registers, which the function ignores. The `VirtualAddressMemory` heap (main+0x7ee8c: `QueryMemoryInfo`, `AllocateAddressRegion` 64 KiB, `AllocateMemoryPages`) then takes `total - used` at that moment, which after the heap is about the 1076 MiB reserve.
- **What Longshot gives an unknown build.** `hos_mem.c hos_mem_init` sets `hos_total_memory` = 9809 MB for every native build (the OoT build id only gates the output preview). `QueryMemoryInfo` reports used = program + 16 MB + heap + mapped pages. TotK's image is rtld 0x20000 + main 0x3c30000 + subsdk0 0x140000 + sdk 0xff0000 (about 78 MiB). TotK will ask for about 9809 - 94 - 1076 = **about 8.6 GiB of heap**, which leaves about 1 GiB for `VirtualAddressMemory`.
- **The Switch 2 HeapDef** (`System/HeapSize/Product.Nin_Ounce_NVN2.HeapDef`): 87 heaps. The largest is GameGraphics (ゲームグラフィックス), 4589 MiB, which contains TextureHeap 4480 MiB. `VirtualAddressMemory` is 2076 MiB, against 1076 MiB on Switch 1. Whether 8.6 GiB holds every top-level heap, and whether a 2076 MiB `VirtualAddressMemory` is ever reached, is open.
  - Measure: TotK's `[Memory Profile]` line and the `heap:` line, then a sead heap creation failure if one comes (`game: ...` assert text, or a fatal in sead `ExpHeap::create`).
  - Lever: `system/memory-settings:memory_mb` (`HOS_MEMORY_MB`) raises the total. Don't change TotK's reserve.
- `svcGetInfo` 16/17 (system resource size, total and used) return 0, against the NPDM's 72 MiB. TotK does not read it (no SVC in main). Leave it.
- Windows commit: the heap is committed on touch (`hos_mem.c` comment in `SetMemoryHeapSize`), so an 8.6 GiB heap is not charged up front. Keep that.

## 3. nnMain's boot order (main+0xc0b0e0)

| # | TotK (call site) | Imports reached | Longshot | Section |
|---|---|---|---|---|
| a | main+0xc0bbac | `oe::SetCpuBoostMode` | HLE no-op | |
| b | main+0xc0b12c | `oe::SetFocusHandlingMode(2)` | HLE no-op | |
| c | main+0xc0b5f0 → main+0xc0e1b4 → main+0xc0e39c → main+0xc0e49c → main+0xc0ec24 | `oe::Set*NotificationEnabled` ×4, `fs::QueryMountRomCacheSize`, `fs::MountRom("content", buf, n)`, `fs::GetEntryType("content:/System/AddressTable")` | HLE | 4 |
| d | main+0xc0c434 (only if flag main+0x3c178a8 is set) | `fs::QueryMountAddOnContentCacheSize`, `fs::MountAddOnContent("aocup", 1, ...)`, `err::ShowUnacceptableAddOnContentForUpgradeVersionError` | lifted / stub | 4 |
| e | main+0xc0c880 | RomConfig (`System/GameRomConfig/...`): `fs::OpenFile`, `GetEntryType`, `CreateFile`, `SetFileSize`, `FlushFile` | HLE | |
| f | main+0xc0c12c → main+0xc0c280 | `oe::GetOperationMode`, `GetPerformanceMode`, `GetCurrentFocusState`, `GetCurrentGraphicsScale` | HLE | 5 |
| g | main+0xc10430 | `nv::SetGraphicsAllocator`, `nv::InitializeGraphics(NULL, 0)` (lifted), `vi::Initialize`, `OpenDefaultDisplay`, `CreateLayer`, `GetDisplayVsyncEvent`, `nvnBootstrapLoader` ×2, `nvnLoadCProcs` (729 names), `vi::GetNativeWindow` | HLE | 6 |
| h | main+0xc0b3a0 | `oe::SetGraphicsTargetFrameRate(60)` | stub | 5 |
| i | main+0xc0ba0c, main+0xc0b830 | `account::Initialize`, `oe::GetPreviousProgramIndex`, `account::PopOpenUsers` or `TryOpenPreselectedUser` | HLE / stub | 7 |
| j | later systems, through vtables, in the first frames | hid setup (main+0xc7b1e4), audio renderer (main+0x7c2cc, main+0x801d8), nfp (main+0xca6258), Porter manager (section 9), save (main+0x207ed68, main+0x8cd50c), cache storage (main+0xa07ec), prequel save (main+0xa5920), display HDR/VRR (main+0x395370) | | 8-12 |

The NVN device check in step g: TotK requires API major 231 and minor 30 or more. Longshot reports 231.40 (`nvn_native.c`), which passes.

## 4. nn::fs

| TotK calls | Longshot now | To implement | Log |
|---|---|---|---|
| `QueryMountRomCacheSize(size_t*)`, `MountRom(const char*, void*, size_t)` with "content" (main+0xc0ec44, main+0xc0ec70) | HLE (`nn_fs.c`): 0x10000, then `mount(name, hos_romfs_dir)` | Nothing; the mount name is free (`romfs_rel` works on host paths) | `fs: MountRom but no RomFS folder given (--romfs)` (fatal) |
| `GetEntryType("content:/System/AddressTable")` (main+0xc0ec8c). On 0x202 (not found), TotK mounts "conorig" | HLE; the folder exists in package 0's RomFS | Nothing | A wrong answer shows up as an `ipc: ... answered empty` burst from the lifted overloads below |
| `QueryMountRomCacheSize(size_t*, int)`, `MountRom(const char*, int, void*, size_t)` with "conorig", index 0 (main+0xc0ecb4, main+0xc0ece0). Only when `AddressTable` is missing; success sets the byte at main+0x3c178a8 | Lifted → fs proxy IPC (abort) | HLE both as aliases of the cacheless pair, ignoring the int (cheap insurance) | `ipc: handle ... answered empty` then an abort |
| `QueryMountAddOnContentCacheSize(size_t*, int)`, `MountAddOnContent("aocup", 1, buf, n)` (main+0xc0c474, main+0xc0c4a4). Gated by main+0x3c178a8, so **not reached with package 0's RomFS**. TotK then reads `aocup:/System/AoCUpgradeVersion.txt` (main+0x2c5189c), parses a decimal and requires it above 10, else `err::ShowUnacceptableAddOnContentForUpgradeVersionError` (stub) | Lifted / stub | Alias "aocup" to `hos_romfs_dir`: the base RomFS has the 2-byte file. Make the error call `hos_fatal` with a clear text | `[a64] unimplemented import _ZN2nn3err50ShowUnacceptable...` |
| `MountSaveData("save", uid)` (main+0x207ee80, main+0x8cda74), `Commit`, file calls | HLE (`nn_fs.c save_mount`, journalled commit) | Nothing | `fs: save: published N files` |
| `GetSaveDataSize(long*, long*, Uid const&)`, `GetSaveDataSizeMax(long*, long*)`, `ExtendSaveData(Uid const&, long, long)` (main+0x207edf0, main+0x207edfc, main+0x207ee70). TotK compares size against max, and on a difference unmounts "save", extends and mounts again. Reached when the save is set up | **Lifted** → fs proxy IPC → abort | HLE: both size queries write the same pair (say 64 MiB data, 64 MiB journal) so TotK never extends; `ExtendSaveData` returns 0 | `ipc: ... answered empty` then `svcBreak`/abort right after the first save mount |
| `IsSaveDataExisting(ApplicationId 0x01007EF00011E000, uid)`, `MountSaveDataReadOnly("prsv", 0x01007EF00011E000, uid)` (main+0xa5984, main+0xa59e4): TotK reads **BotW's save** (the prequel bonus) | HLE, but **the ApplicationId is ignored**: TotK's own save folder is mounted as "prsv" | Answer false for any id other than TotK's own (TotK Recomp `runtime/fs_host.c` does this, see its `IsSaveDataExisting` test). Optionally map a `prequel/` folder the player fills | A wrong answer shows only as BotW bonuses or odd prequel flags |
| `MountCacheStorage`, `CreateCacheStorage`, cache list (main+0xa07ec, main+0x20f63d4), `MountTemporaryStorage` (main+0xa0370) | HLE | Nothing | none |

The NUP's RomFS index decodes NUP-level zstd files whole when opened (`romfs.c`). TotK's large packs make that memory
visible: `romfs: N MB of the .nup's zstd-stored files decoded in memory, the most so far`.

## 5. nn::oe

| TotK calls | Longshot now | To implement |
|---|---|---|
| `GetCurrentGraphicsScale` (main+0xc0c2ac, and the GraphicsScaleChanged notification 300 at main+0x2c1de78): TotK stores **w0 as an int** (main+0x3c28400 state +0xc; +0x2dc) | HLE, OoT-tuned: s0 = 1.0, w0 = `output_mode() ? 0 : 1` (a tier, "1 for 2048x1152 and the handheld profile") | Return 0 for TotK (full scale). The tier is OoT's sizing |
| `SetGraphicsTargetFrameRate(60)` (main+0xc0b3a0, once, before the account step) | stub (logs) | HLE no-op (log the value once) |
| `GetPreviousProgramIndex` (main+0xc0b844): -1 → `TryOpenPreselectedUser`, else `PopOpenUsers` | stub returns 0, so TotK takes the `PopOpenUsers` path (also a stub; count stays 0) and falls back to `TryOpenPreselectedUser`. It works by luck | HLE returning -1 |
| `TryPopLaunchParameter` (main+0xc7ae54) | stub (false) | HLE false |
| `SetUserInactivityDetectionTimeExtendedUnsafe` (main+0x4701e0) | stub | HLE no-op |
| `GetOperationMode`, `GetPerformanceMode` (docked 1 / handheld 0), `GetCurrentFocusState`, notifications, `TryPopNotificationMessage` | HLE | Nothing. TotK's handler (main+0x2c1de40) takes messages 0x10, 0x1e, 0x5d and 0x12c |
| `SetPerformanceConfiguration`, `pl::IsRunningOnOunce` | not imported any more (findings.md) | none |

## 6. nn::vi

| TotK calls | Longshot now | Note |
|---|---|---|
| `Initialize`, `OpenDefaultDisplay`, `CreateLayer`, `GetDisplayVsyncEvent`, `GetNativeWindow` (main+0xc10490 ff.) | HLE (`nn_vi.c`); 60 Hz vsync thread | `vi: GetNativeWindow -> 0x...` |
| `QueryDisplayHdrStatus`, `QueryDisplayHdrPaperWhite` (main+0x3953e0, main+0x395400; TotK SW2 has native HDR output) | HLE from the renderer's status (`rx_status()->hdr_native`) | `vi: QueryDisplayHdrStatus -> SDR` / `HDR10` |
| `SetLayerNextHdr{StandardContentLuminanceRange,ExtendedContentLuminanceRange,ContentGamut,ToSdrToneMapping}Metadata` (main+0x28995f8 ff., per frame in HDR) | stubs (log once each) | HLE no-op, or pass max luminance and tone mapping to the renderer later |
| `QueryDisplayVrrSupported` (main+0x3954d4) → if true and the target is 40 fps or more: `SetDisplayVrrCapability(true)` + `SetLayerExtendedSwapInterval(layer, 1, fps)`. Under 40 fps: `SetDisplayVrrCapability(false)`, `ClearLayerExtendedSwapInterval`, present interval ceil(60/fps) (main+0x7c8534, main+0x2c1e358) | HLE: VRR "unsupported", the rest no-ops | Keep VRR off; TotK then paces with `nvnWindowSetPresentInterval`. Turning it on needs the host to pace to `fps` |

## 7. nn::account, nn::nifm, nn::prepo, nn::time, nn::settings (offline answers)

| TotK calls | Longshot now | To implement |
|---|---|---|
| `account::Initialize`, `TryOpenPreselectedUser`, `GetUserId`, `GetNickname`, `GetUserExistence` ×8 (main+0xa6980), `CloseUser` | HLE: one user, offline | Nothing |
| `account::PopOpenUsers` | stub (count untouched) | HLE: count 0 |
| `account::EnsureNetworkServiceAccountAvailable` (main+0x1d8aec4, Porter manager only) | HLE 0x7C7C (error) | Nothing |
| `nifm::Initialize` (Porter init main+0x1d89db4), `IsNetworkAvailable` (false), `CancelNetworkRequest`, `HandleNetworkRequestErrorResult` (5 network-UI sites) | stubs | HLE with the same answers (Initialize no-op, IsNetworkAvailable false) |
| `prepo::PlayReport` builders (lifted, pure), `Save`, `Send`, `AsyncContext` | HLE (dropped) | `AddInternetConnectionStatus`, `RequestImmediateTransmission`: stubs → HLE returning 0 |
| `time::*` (`StandardSteadyClock::now` returns seconds in x0, which TotK uses as such at main+0xa0760) | HLE (`nn_applet.c`) | `StandardNetworkSystemClock::now` (lifted; Porter manager main+0x1d8cb84 only): HLE as the user clock |
| `nn::settings` | not imported by main | Watch `ipc: ... answered empty` for SDK-internal callers |
| `err::ShowError` (11 sites, network UI) | HLE (logs) | Nothing. `err: the game shows error %#x (module %u, description %u)` |
| `web::ShowWebPage`, `swkbd::*` | stubs | HLE: web → "closed"; swkbd → cancelled (TotK Recomp `runtime/swkbd.c` for a real keyboard) |
| `pl::GetSharedFont*` (main+0x109fb40) | HLE: empty font of size 0 | TotK asks only for CJK text. Copy TotK Recomp `runtime/ov_system.c` shared fonts (MIT) when CJK matters; the Switch 2 RomFS also rebuilt `Font/*` for Chinese and Korean |

## 8. nn::hid

- `InitializeNpad`, `SetSupportedNpadIdType` with 9 ids, `SetSupportedNpadStyleSet(0x1F)` (main+0xc7b330: FullKey,
  Handheld, JoyDual, JoyLeft, JoyRight, **no Switch 2-only style bit**), `SetNpadJoyHoldType`, `GetNpadStyleSet`
  (main+0x1e8c10), `Get{SixAxisSensor,VibrationDevice}Handles`.
- Longshot (`nn_hid.c`): FullKey on No.1 (`GetNpadStyleSet`), every `GetNpadStates` variant answered by `npad_states`.
  That is a Pro Controller, which TotK takes. Joy-Con 2 needs nothing more: TotK reads them as the classic styles.
- Vibration: `VibrationPlayer`, `Mixer`, `Node`, `Target`, `Writer` are lifted SDK classes that end in
  `hid::SendVibrationValue` (HLE). `IsOunceVibrationDeviceMounted` is HLE (1).
- `GetMouseStates`, `GetKeyboardState` (main+0x2c0ab54) are stubs: zero states, harmless. Longshot's keyboard and mouse
  already feed the npad.
- Log: none at boot. Bad input shows as no reaction; `HOS_HLE_STATS=1` counts calls.

## 9. nn::ro and Porter (Zelda Notes)

**How TotK starts Porter.** The Porter manager is a ksys system: constructor near main+0xd3df18 (state word +0x30 = 1),
vtable around main+0x37d5748, job handler main+0x1d8d5d8, update main+0x1d89fe0 (returns while the state byte is 0).

1. Init (vtable slot, main+0x1d89d5c): `nifm::Initialize`, then it waits for the `.nrr/AllDll.Nin_Ounce_NVN2.nrr`
   resource.
   - If the resource loaded: `ro::RegisterModuleInfo` (main+0x1d89ed0), **aborting on failure**
     (`diag::detail::AbortImpl(Result const*)`, main+0x1d89f40). Then it creates the "Porter" heap (0x1e00000, matching
     the HeapDef's 31,744 KiB) and stores it at +0x28.
   - If the resource did not load: the state byte is cleared and Porter stays off for the run.
2. Update, state 1: reads a GameData enum (hash 0x7914fbae, main+0x1d90070, the Zelda Notes setting). Value 1 → state
   0x102 (with messaging); otherwise → 2. **Either way** state 2 → 3, and the update posts job 1.
3. Job 1 at state 3 (worker thread): main+0x1d8d968 calls `ro::GetBufferSize`, allocates from the Porter heap, then
   `ro::LoadModule(module, ".nro/libPorterDll.Nin_Ounce_NVN2.nro" image, buf, size, 1)`. **It aborts if either fails**
   (main+0x1d8da74). Then `Environment::createInstance(heap)` and `Environment::initialize(heap, UserHandle, 1, "1",
   creds, NULL)` (main+0x1d8da78), and `initializeMessaging` with the 0x100 bit. State becomes 4.
4. State 4 and up: `Environment::instance()->isAuthenticated()` each update. Returning 0 (16-bit, low byte the flag)
   means not authenticated, and the manager stays there.

So the module is **loaded in the first frames regardless of the Zelda Notes setting**. Main also reads fields of the
returned objects directly:

- `Environment::instance()` at +0x90 (acquire load) and +0xb8 (main+0x1d8ae70, main+0x1d8c428).
- `Messaging::instance()` at +0xa0, +0xa8, +0xc0 (-1 means none), +0xc4..+0xd4 and +0x130. The sites are in the manager
  (main+0x1d8b15c ff.) and a UI animation (main+0x223244c).

A NULL `instance()` from the current stubs is therefore a guest null dereference as soon as one of those paths runs.

**What Longshot does now.** All six `nn::ro` functions are stubs returning 0. `GetBufferSize` leaves its output
unwritten, so the heap allocation size is stack garbage. The 29 Porter imports log once and return 0.

**Plan** (Porter off, game on). New `host/totk_porter.c`, gated on the build id:

- `nn::ro`: `Initialize`, `RegisterModuleInfo`, `UnloadModule` and `ProtectRelro` return 0. `GetBufferSize` writes
  0x1000 and returns 0. `LoadModule` zeroes the Module and returns 0. No code is loaded: every main→Porter call is HLE'd,
  so the module never runs, and its callbacks into main's exports (`pfnc_nvn*`, the `porter::global` API) never happen.
- The 29 `porter::global::*` (HLE is allowed: they are symbols in main's table, `hle.rs hle_set`):
  - `Environment::instance` and `Messaging::instance` return two zeroed objects of 0x200 bytes from `hos_sys_alloc`,
    Messaging +0xc0 = -1.
  - `isAuthenticated` returns 0, `isVirtualAmiiboTarget` false, `getCredentials` zero.
  - `createInstance`, `initialize`, `connect`, `*Messaging`, `invoke*` and `send*` do nothing.
  - `Ugcstore::*` returns failure (0 or false) and writes zero outputs. `ForEachVoiceMemory` calls nothing.
- Lighter alternative: a hook site at main+0x1d89fe0 that returns while the manager is in state 1. That keeps the state
  machine idle. It needs a `game/sites` entry, because Longshot does not splice `ENTRY_HOOK` addresses.
- **Can TotK run with Zelda Notes off?** Yes on hardware: offline, the manager sits unauthenticated. The setting only
  chooses messaging. `Environment::initialize` needs a UserHandle (from `TryOpenPreselectedUser`) and network.
  `isAuthenticated` false stands in for both.

Logs that tell it is Porter:

- `[a64] unimplemented import _ZN2nn2ro13GetBufferSize...` or `..._ZN6porter6global11Environment8instanceEv`.
- An access violation at a small address with lr in main+0x1d8a000..0x1d8f600 or main+0x223244c.
- `svcBreak(...)` or an abort right after `ro::LoadModule`.

## 10. nn::audio

- TotK's sound engine opens one renderer (main+0x7c2cc, `InitializeAudioRendererParameter`; main+0x801d8 `Open`):
  48 kHz, 240 samples, 30 mix buffers. The renderer revision is the SDK's, set inside the HLE'd
  `InitializeAudioRendererParameter`. Longshot's API-level mixer (`nn_audio.c`) does not depend on it.
- HLE (118 of 183): voices, sub and final mixes, splitters, device sink, memory pools, I3DL2 reverb (main+0xaf4254) and
  Aux (main+0xaf401c), processed. The `Is*Removable` checks answer 1.
- **Stubs (65)**, all from the audio toolkit's effect wrappers at main+0x29821d4..0x29833xx:
  - `AddDelay` / `RemoveDelay` / `SetDelay*`
  - `AddReverb` / `SetReverb*` (the standard reverb, not I3DL2)
  - `AddBiquadFilter` / `SetBiquadFilter*` and `SetVoiceBiquadFilterParameter`
  - `AddLightLimiter` / `SetLightLimiter{AttackTime,ReleaseTime,LookAheadTime,ProcessingMode,InputOutput}`
  - `AddBufferMixer` / `SetBufferMixer*`
  - `RemoveI3dl2Reverb`, `SetDeviceOutputVolumeAutoTuneModeEnabled`

  The `Add*` stubs return 0 without taking a handle, so the mixer simply leaves those effects out: sound is dry, with no
  voice biquad (muffling) and no limiter. It does not break.
- To implement: give the effect types `AU_MAGIC` handles and process them in the sub-mix pass. TotK Recomp
  `runtime/audio_effects.c` (delay, standard reverb, compressor/limiter) and `audio_reverb.c` (MIT, after Ryujinx) carry
  the DSP, and its `audren.c` the biquad wire layouts. A buffer mixer is a matrix of volumes.
- Logs: `HOS_AUDIO_TRACE`-style `audio: ...` lines (`AUT`), and the stubs' `[a64] unimplemented import _ZN2nn5audio8AddDelay...`.

## 11. Movies (`.webm`): multimedia_compat_nx and nn_video.c

- The chain:
  1. Main calls 16 `movie::*` (Extractor, Decoder, MediaData, Buffer).
  2. **subsdk0 defines them**: `multimedia_compat_nx`, a shim of the Switch 1 `movie::` API over the sdk's new
     `nn::movie` (76 imports) and `nn::codec` (87). It also uses `nvnNativeImage*` and
     `nvnTextureInitializeFromNativeImage`, which `nvn_native.c` implements.
  3. Movie audio is Opus through main's own `codec::HardwareOpusDecoder` calls (HLE, `nn_codec.c`).
- The gap is SDK 20.5.22's codec signatures against Longshot's SDK-22 names. The shim imports, for VP9 and also VP8 and
  AV1:
  - `InitializeVp9Decoder(Vp9DecoderType*, unsigned long, ...)` and `(…, void*, size_t, size_t, ...)`. Longshot has
    `InitializeVp9DecoderByRemoteMemory` / `ByTransferMemory`.
  - `GetVp9DecoderSubmissionReadyEvent(SystemEventType**, Vp9DecoderType*)`, an out-pointer. Longshot returns the event.
  - `MakeDecodeImagePreference(…, CodecMode)` and `InitializeDecoderImagePool(…, unsigned, CodecMode)`. Longshot's take
    `ImageTilingMode` and no mode.
  - `CalculateVp9DecoderWorkBuffer` and `GetDecoderImagePoolNativeImageHandle`, which Longshot does not have.

  These currently run as lifted SDK code → `ipc: ... answered empty` → no frames or an abort.
- To implement: add those overloads in `nn_video.c` as thin wrappers over `dec_init` / `ready_event` / pool code. For
  `GetDecoderImagePoolNativeImageHandle`, a handle `nvnNativeImageBuilderSetNativeImageHandle` can resolve to the pool's
  picture. H.264, the AAC decoder and the H.264 encoder imports are for other containers; TotK's movies are WebM (VP9).
- Logs: `ipc: handle ... command ...` lines from the shim's thread when the opening movie should play; FFmpeg errors
  from `nn_video.c`.

## 12. Threads and cores

- NPDM: priorities 28-59, **cores 0-5** (six application cores). Switch 1 TotK used three, which is TotK Recomp's model
  (`runtime/kernel.c`, 3 virtual cores).
- TotK creates threads through `sead::Thread` (`os::CreateThread` five-argument form; 3 sites: main+0xe6504,
  main+0x2c2533c, main+0x2c253d0). It sets affinity with `SetThreadCoreMask(t, -1, mask)`, where the mask comes from its
  own tables. Per-core worker pools use `1 << core` (main+0xbe9644).
- 15 of the 16 `GetThreadAvailableCoreMask` results are discarded (they sit inside the `sead::Thread` affinity
  setters). The 16th, Havok's `hkHardwareInfo` (main+0x11bff28), counts the mask's bits as its thread count.
  `GetCurrentCoreNumber` has 213 call sites: per-core data, as on Switch 1.
- Longshot: virtual cores on (`hos_thread.c`, `HOS_VCORES`). `hos_cores()` is 6, or 8 on PCs with 8 or more logical
  processors (`host_cores` setting). `hos_game_cores()` is a stub returning 0 (`mkw_glue.c`).
- To implement: `hos_game_cores()` returns 6 for build `6fc84352` (cores 0-5, as the NPDM allows). Then
  `GetThreadAvailableCoreMask` answers 0x3F, so Havok's `hkHardwareInfo` counts 6 threads rather than 8, and
  `GetCurrentCoreNumber` never answers 6 or 7 to a thread that has no mask.
- Spin waits: findings.md counts 857 in main (TotK Recomp `tools/spin_waits.py`, `rt_spin_gate` in `runtime/kernel.c`).
  Under virtual cores a spinning thread keeps its core until the 2 s escape. They need the same treatment: checkpoints
  through hook sites or the lifter.
- Logs: `vcores: ...` every 5 s, `vcores: <name> (priority N) waited X ms for a core` and `... ran without a core`.
  `HOS_TLS_TRACE=1` logs each thread's ideal core, mask and priority, the way to read TotK's real core layout.

## 13. From TotK Recomp's runtime (MIT, copy with the copyright line)

| What | File | Use here |
|---|---|---|
| Native zstd for the RomFS | `runtime/ov_zstd.c` (1.4.3: `ZSTD_decompressMultiFrame` main+0x3a1f0, `ZSTD_decompress_usingDDict` main+0x3a1e0) | In the Switch 2 main the same pair is at **main+0x388de0** (MultiFrame: the 0xFD2FB528 and skippable-frame constants, 6 callers) and **main+0x388dc0** (`mov x7, x5; mov x5, xzr; mov x6, xzr; b main+0x388de0`, 3 callers). Longshot's `host/hos_zstd.c hos_zstd_frames` already does this decode for OoT through the `zstd.frames` site (`game/sites/sites.toml`); add `builds.6fc84352` entries. Check with a both-ways compare like `TOTK_ZSTD_CHECK=1` |
| Resource size table | `runtime/restbl.c` | Already in Longshot (`host/restbl.c`); the Switch 2 RomFS ships its own `ResourceSizeTable` |
| BotW save gate | `runtime/fs_host.c` (`IsSaveDataExisting`) | Section 4 |
| Shared fonts (CJK) | `runtime/ov_system.c` | Section 7 |
| Audio effects | `runtime/audio_effects.c`, `audio_reverb.c` | Section 10 |
| Uniform snapshot | `runtime/vk_usnap.c` | Renderer (`gpu/`): TotK rewrites per-object uniforms after submit. Check Longshot's deferred constant-pool records in `nvn_native.c` |
| Occlusion queries | `runtime/vk_exec_xfer.c` ("occlusion counts") | Renderer: `nvnCommandBufferReportCounter` (`nvn_native.c`); results must not block the frame |
| Frame pacing | `runtime/frame_rate.c` | `nn_vi.c` already follows it (1/15 s floor) |

## Order of work (smallest set to reach the first NVN calls, then the first frames)

1. Build gate `hos_game_is_totk2()`, `hos_game_cores()` = 6.
2. `nn::ro` HLE plus the 29 Porter HLEs (section 9). Without them the first frames dereference NULL or abort.
3. `nn::fs`: `GetSaveDataSize`, `GetSaveDataSizeMax`, `ExtendSaveData` HLE; the BotW `ApplicationId` gate; the "conorig"
   and "aocup" aliases.
4. `nn::oe`: `GetCurrentGraphicsScale` w0 = 0, `GetPreviousProgramIndex` -1, `SetGraphicsTargetFrameRate` no-op.
5. The remaining stubs given real no-op HLEs (nifm, prepo, account `PopOpenUsers`, vi HDR metadata, swkbd, web), so the
   log shows only real gaps.
6. Movies: SDK-20 `nn::codec` overloads.
7. zstd sites for `6fc84352`.
8. Audio effects.
9. CJK shared fonts.
