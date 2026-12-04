# fix/dlss: NVN's DLSS procs, HDR, and the hdr mod's gate

What the branch `fix/dlss` (2026-12-04) found and changed about upscaling through the game's own NVN DLSS calls and
about HDR, with the runs. The PC here has an AMD RX 9070 XT and an SDR display (Windows' HDR is off for it), so nothing
of NVIDIA's DLSS and nothing of a real HDR10 picture could be seen here: see "Not checked".

## Findings

### TotK does not use NVN's DLSS

TotK's Switch 2 Edition (main `6fc84352`) never calls one of NVN 2's 58 DLSS procs, and never asks whether DLSS can run.

- **Statically.** Each NVN proc is loaded once, by name, in `nvnLoadCProcs` (main `0x80c30000..0x80c37000`: `adrp x1`
  the name, `blr x19` (nvnDeviceGetProcAddress), the result stored through a GOT slot to an exported `pfnc_nvn*`
  variable). For every DLSS proc (`nvnCommandBufferEvaluateDlss`: GOT `0x83ad4578`, variable `0x83b915e0`; the network,
  builder and parameters procs: GOT `0x83ad4580..0x83ad4740`, variables `0x83b915e8..0x83b917a8`), no code in main
  loads the GOT slot or the variable outside the loader, no other word in the image points at the variables, the proc
  names are referenced only by the loader, and main imports no NVN function but `nvnBootstrapLoader` and `nvnPrivate0`.
  The same check finds the users of a proc the game does call (`nvnWindowSetPresentInterval`, GOT `0x83ad3978`: 4 sites).
  The variables are exported for the Zelda Notes module (`libPorterDll`), which the host does not load. The same holds
  for the 10 window HDR procs (`nvnWindowBuilderSetColorSpace`, GOT `0x83ad38e8`, and the 8 metadata getters and
  setters, `0x83ad3930..0x83ad39c0`): loaded, never called. The script (`ana/dlss3.py` in the session's scratch, not
  kept) is 40 lines over `work\build\image\image.bin`: the string's `adrp`+`add`, the next `blr`, the `adrp`+`ldr` of the
  GOT slot after it, then every `adrp`+`ldr`/`add` of the slot and of the variable.
- **At run time.** A missing proc logs its first call (`nvn: ... is not implemented`); no run of main (`v-cont`,
  `pace2`, the play log) or of this branch (`dlss-1`..`dlss-3`) has a line for a DLSS or window HDR proc.
- **What TotK draws instead** (run `dlss-2`, frame dump of present 3000 in Yamiyo Shrine, `RX_VK_DUMP_NOPNG=1`): its
  window textures are 3840x2160 (RGBA8, `nvn: window of 2 textures ... 3840x2160 format 0x25`) with a crop of 2560x1440
  (`nvn: window crop 0,0 2560x1440`): the console's docked 4K mode draws 1440p and the display scales it. The 3D is drawn
  at 2560x1440 with full-size viewports (195 of the frame's draw states have viewport 2560x1440): the G-buffer is RGBA8,
  RGBA8 sRGB, RGBA8, R11G11B10F (the light) and R32F, with a D32F depth, as TotK Recomp describes the Switch 1 frame
  (`runtime/vk_dlaa.c`, "where DLAA runs in TotK's frame"). There is no motion-vector target (no RG16F or RG16 target in
  the frame) and no temporal pass: no TAA, no TAAU. The bloom chain, tone map and HUD follow at 1280x720 .. 20x11 and
  2560x1440, and the last draw (program `eb82536303a461dd`) copies the 2560x1440 picture into the window texture.
  Dynamic resolution was not seen in the shrine; the open world was not looked at.

So there are no game inputs (colour, depth, motion vectors, jitter, exposure) to hand to the PC's upscaler through
NVN, and the route the task asked for does not exist in this build. Longshot's temporal chain (`gpu/vk/vk_temporal.cpp`)
takes Ocarina of Time's upscale network by its program key, which TotK has none of, so the Insert menu's Upscaler row
does nothing for TotK. What does apply to TotK as it is: the **Window scaling filter** (`opts.upscale`: Catmull-Rom or
Lanczos for the 2560x1440 crop to the window; `framegen_scale`), and the sharpness row.

### TotK's HDR path

Every frame (main `0x803b5370`, the frame function progress.md describes) TotK asks, when its HDR feature is on (frame
object `+0x20e`): `QueryDisplayHdrStatus(&on (+0x20d), &format, &peak (+0x210))`, then `QueryDisplayHdrPaperWhite`
(`+0x214`), and keeps `+0x216 = min(peak, its own limit +0x212)` and `+0x218 = paper white * +0x21c` (a float scale, likely
its brightness setting). Its present (`0x828b94c0`) then, with HDR on, switches the window's format (`[obj+0x168]+0x68`)
from RGBA8 (`0x25`) to RGB10A2 (`0x3d`, or RGBA16F `0x29` when `+0x20f` is set; what sets `+0x20f` was not found), marks
the window to be made again (`+0xc8`), and sets the layer's metadata: `SetLayerNextHdrStandardContentLuminanceRangeMetadata(layer,
0, +0x218)`, `...ExtendedContentLuminanceRange(layer, 0, +0x216)`, `...ContentGamut(layer, +0x220 == 0)`,
`...ToSdrToneMapping(layer, 0)`. With HDR off it goes back to RGBA8.

Longshot already tells the game HDR10 when the Insert menu's HDR is Native and the swapchain is HDR10
(`host/nn_vi.c`, `vk_replay.cpp` `renderer_status` `hdr_native`), and presents an RGB10A2 window picture as PQ on the
HDR10 swapchain (`present_native_pq`), scaling it in RGB10A2 (`fg_scale_pq`). Run `dlss-2` shows TotK takes that path:
told HDR10, it made a new window of RGB10A2 textures (`nvn: window of 2 textures (2 active), 3840x2160 format 0x3d`, then
`vk: present: 3840x2160, format 64`) and set its metadata (`standard content luminance's maximum 200`, `extended ...
700`, `content gamut 0`, `tone mapping 0`: the menu's paper white 200 and peak 1000, which TotK caps at 700). So Native
HDR should work for TotK on an HDR display with no TotK-specific code. TotK caps its peak at 700 nits whatever the
menu's peak is above that.

TotK Recomp's `vk_hdr.c` makes HDR for the Switch 1 build, which has none: an inverse tone map of the SDR picture with
its own peak, game and HUD brightness. The Switch 2 build draws its own HDR, so none of that is needed; Longshot's
Expanded mode is the counterpart for a player who wants the SDR picture expanded instead.

## What changed

| Commit | What |
|---|---|
| hdr mod gate | `game/mods/hdr/src/lib.rs`: the PsychoV35 curve patch and its RGBA16F scene are asked for in Ocarina of Time's build alone (`patches_in`, `Plan::of`'s new argument); the mod logs `hdr: the PsychoV35 tone mapper is not applied: its curve patch is made for another game build` elsewhere (seen in `dlss-1`). Test `the_curve_patch_is_for_ocarina_of_times_build_alone` |
| NVN DLSS and window HDR procs | `host/nvn_dlss_hdr.c`, taken into `nvn_native_proc`'s table: `nvnDlssNetworkInitialize`, `nvnDlssNetworkResize` and `nvnDlssNetworkBuilderGetOptimalSettings` answer 0 (no network can be made), `nvnCommandBufferEvaluateDlss` records nothing, `nvnDlssNetworkFinalize` does nothing; `nvnWindowBuilderSetColorSpace`/`GetColorSpace` keep a builder's colour space (host-side, by its address: the builder's 64 bytes are all used); the four HDR metadata setters are accepted and log their first call with the first eight words given. Before, the generic answer said 1 to `nvnDlssNetworkInitialize` (every `*Initialize` succeeds), so a game asking would have evaluated a network into an output nothing wrote. Test `tests/test_nvn_dlss_hdr.py` |
| nn::vi metadata, `HOS_VI_HDR_REPORT` | `host/nn_vi.c`: the four `SetLayerNextHdr*Metadata` imports (logging stubs before) keep the values, log them when they change, and `hos_vi_game_hdr` reads them. `HOS_VI_HDR_REPORT=1` (diag) tells the game HDR10 on any display, to see its HDR path where no HDR10 swapchain exists (the picture is then PQ codes shown washed out) |

The build says `the host's functions: 666 HLE, 22 NVN functions routed, 55 OS-facing imports stubbed` (662 / 59 before).

## Runs

All from the pristine test save, Continue (`HOS_INPUT_SCRIPT=22:A,26:A,30:A`, `HOS_INPUT_FRAME_CLOCK=1`).

| Run | Switches | What it showed |
|---|---|---|
| `dlss-1`, 110 s | `LONGSHOT_SET=system/hdr:hdr=2` | `vk: HDR: the display (mm) lists no HDR10 surface (HDR is off for this display in Windows' display settings): SDR`; `QueryDisplayHdrStatus -> SDR`; the title and "Load save data?" right in SDR. The first start translated its shaders, so it stopped at 2,040 presents, before the shrine. No DLSS or window HDR proc called |
| `dlss-2`, 160 s | `HOS_VI_HDR_REPORT=1`, `RX_VK_DUMP=3000`, `RX_VK_DUMP_NOPNG=1` | told HDR10, TotK made RGB10A2 window textures and set its metadata (above); presented as format 64; the shrine at 2,400 drawn with PQ codes on the SDR swapchain (washed out, as expected); 60.0 fps, about 4,300 draws a frame. The frame dump above |
| `dlss-3`, 120 s | `LONGSHOT_SET=system/hdr:hdr=2` | the SDR check with the HDR path present: told SDR (no HDR10 surface), RGBA8 window, the shrine drawn right in SDR from 2,400 presents on (Link, shield, HUD), 60.0 fps to 6,960 presents, about 4,300 draws a frame; the hdr mod held its curve patch; no fatal, no DLSS or window HDR proc called |

## Not checked

- **Anything on NVIDIA hardware.** DLSS cannot run on this PC. Nothing of the branch touches `vk_dlss.cpp` or NGX; the
  DLSS procs only answer "no network". A game that called NVN's DLSS would need the parameters object's layout read from
  its code before its inputs could reach the chain.
- **A real HDR10 picture.** This display has Windows' HDR off (and changing the user's display settings is not an
  agent's call). The path is checked up to the game's RGB10A2 PQ picture reaching the present (`dlss-2`); the HDR10
  swapchain and `present_native_pq` are Longshot's, unchanged and used by Ocarina of Time. Check on an HDR display: HDR
  Native, the `vk: present: ..., format 64 ...: the game's PQ picture (Native)` line, the picture, and the
  `vi: the game's HDR metadata` lines.
- The open world (dynamic resolution, if TotK has one there), and what sets `+0x20f` (an RGBA16F window instead of
  RGB10A2, which Longshot would present as SDR).
- Ocarina of Time: the hdr mod's gate keeps OoT's behaviour by its build id (unit test only).

## What is left, and where to look

1. **A temporal upscaler or DLAA/FSR native AA for TotK** needs what TotK Recomp built for the Switch 1 frame, since the
   game has no motion vectors or jitter of its own: (a) the scene found by its pass shapes (the five-target G-buffer
   with D32F, the R11G11B10F light target, the first pass narrower than a quarter of the scene starting the bloom:
   `runtime/vk_dlaa.c` "where DLAA runs in TotK's frame", which matches the dump above); (b) motion vectors from the
   camera's reprojection (its camera block in a uniform buffer, `vk_dlaa.c` "motion vectors", `vk_mvprev.c`,
   `vk_mvsurvey.c`) and a per-object pass; (c) jitter put into the game's camera at a site in the Switch 2 main (TotK
   Recomp's 1.4.3 site, "jitter in the game's camera", found again by its shape); (d) for upscaling, the 3D drawn
   smaller: TotK's own resolution (TotK Recomp `runtime/resolution.c`, set `fixres`). Longshot's chain
   (`gpu/vk/vk_temporal.h`: `TemporalFrame`, the engines) can take such a frame; its entry today is OoT's network
   dispatch (`temporal_upscale`) and OoT's camera (`temporal_note_scene_draw`, uniform buffer 3), so TotK needs its own
   entry at the bloom's first pass, behind `hos_game_is_totk()` / the renderer's `game_build`.
2. **HDR on an HDR display**: the check above. If the picture is right, nothing more is needed; TotK's peak limit
   (`+0x212`, 700) could be raised with the menu's peak if players want brighter highlights.
3. **The swapchain's HDR metadata** (`VK_EXT_hdr_metadata`) is not set by the renderer for any game; `hos_vi_game_hdr`
   holds TotK's values if that is added.
