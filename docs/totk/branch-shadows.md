# fix/shadows: TotK drew no shadows

Reported: in full sun nothing cast a shadow. At Lookout Landing at 2:10 PM (run bm-3) Link, the buildings, the poles
and the stairs were all flat-lit.

## What was wrong

Two things, one of them the cause.

**The cause: the sun shadow compares read the wrong registers.** TotK renders its sun shadow cascades into D16 2D
arrays of four layers (1024 x 1024, 1136 x 1136, 568 x 568 and so on, `class 0x1007c` in the log). The cascades were
right: a frame dump (`RX_VK_DUMP`, run sh-4) showed Link, the walls and the ground from the sun in layer 0. The draws
that read them (the half-resolution light passes `c1d76b73f938da8b`, `3bd946f763bb712d`, the 320 x 180 pass
`2241d520c34f5688` and others) bind them with depth-compare samplers on depth views, so Vulkan compares them as it
should. But the program's IR (`RX_VK_IR`, run sh-6) showed every compare as
`ImageSampleDrefExplicitLod(coords, dref = float(int(select(c, -1, b - a))), lod = <a texture coordinate>)`: the
reference was an integer LOD, the LOD a coordinate left in the next register. The native instruction is
`TEX.LL.DC.ARRAY_2D` with five values: the layer, x and y in Ra..Ra+2, the LOD and the reference in Rb, Rb+1. The
Ampere-to-Maxwell lowering (`gpu/vk/eden/shader_recompiler/frontend/ampere/lower_to_maxwell.h`, `general_tex`) packs
every list of five values or more as four in Ra and the rest in Rb, so it read Ra+3 as the LOD and Rb (the LOD) as
the reference. With a reference of 0 or -1, every LEQUAL compare passed: everything lit.

**The lead in the report: a guard that bound nothing.** The log said, eight times, `vk: sampled image: element 0 of
program 026cd61b6f4ec08d has view format 100 without depth comparison support`. That program samples a 4 x 4
R32_SFLOAT texture through a compare sampler (the game's compare function 8, ALWAYS, from what the sampler log says:
a stand-in "no shadow" map, not the cascades). NVN compares single-channel colour formats; Vulkan compares only formats
with `SAMPLED_IMAGE_DEPTH_COMPARISON`, which this AMD RX 9070 XT gives depth formats alone. The renderer's guard
(`gpu/vk/vk_draw.cpp` `guard_depth_comparison`) then nulled the view and the shader read a null descriptor (0, which
an ALWAYS compare on the console never returns). It was not what hid the sun shadows, but it was a wrong read too.

## The fix

1. **The lowering** (`general_tex`): a depth compare with a LOD and five values or more keeps its coordinates in Ra,
   the LOD and the reference in Rb (`dc_keeps_a`). Lists of four values or fewer (2D.LL.DC: x, y | LOD, reference)
   and five values without a compare keep the packing they had. Test: `tests/test_lower_tex_ll_dc_array.py` (fails on
   main: the reference is read from the LOD's register).
2. **Depth twins** (option (a) of the task, the approach of TotK Recomp and Savage Wind Recomp): an R32_SFLOAT or
   R16_UNORM texture read through a compare sampler where the device cannot compare its format gets a depth twin
   (`gpu/vk/depth_twin.h`; `vk_texture.cpp` `depth_twin_make`, `texture_depth_twin_sync`), a D32_SFLOAT or D16_UNORM
   image of the same size, levels and layers, copied from the colour image through a buffer whenever the colour image
   was written since the last copy (`Texture::write_seq`, counted by `texture_written` and by uploads). The sampler
   reads the twin's view (`vk_draw.cpp` `bind_depth_compare` asks `texture_view` for it with the depth format as
   `force_format`, `depth_twin_view`; any other format still goes to `guard_depth_comparison`). Draws copy outside their pass (the
   pass ends, the next draw begins it again); dispatches copy after their descriptors. A program that samples a twin
   builds its descriptors at each draw (`Program::samples_twin`) and the descriptor memo keeps no twin binding, so no
   reuse skips a copy. The colour image itself, and every draw that reads it without a compare, are unchanged; the
   pass that writes it still writes the same storage. The twin goes with the texture (`destroy_later`,
   `depth_twin_retire`). `RX_VK_DEPTH_TWIN=0` turns it off (the guard as before). Test: `tests/test_depth_twin.py`;
   the fixtures of `test_dummy_views`, `test_image_view_retry`, `test_handle_table_arrays`, `test_drawn_page_map`,
   `test_target_image_reuse` and `test_readback_timeout_source` got the new names and fields.

Eden's own texture cache keeps the depth image and makes the depth view for shadow samplers; Longshot's cache shares
images by format class (a colour R32 class, a depth class per format), and Vulkan has no colour view of a depth image
or depth view of a colour image, hence the copy. The R32_SFLOAT bits copied into D32_SFLOAT keep their value.

## Runs

All Lookout Landing runs: the test save (`profile-totk`, `-Pristine`), `HOS_INPUT_FRAME_CLOCK=1`,
`22:A,26:A,29:B,32:DOWN/300,33:DOWN/300,34:DOWN/300,36:A,38:UP,40:A` (bm-3's recipe; with `-FastUntil 1250` the
first A was missed twice, sh-2 and sh-3, and the presses ended in the amiibo menu), the frame compared at 7,200 presents
(2:10 PM in the game, as bm-3's).

| Run | Build | What it showed |
|---|---|---|
| sh-1 | depth twins only | the guard's line gone; `depth twin of texture #234 4x4 x1 (vk 100) made as vk 126`, copied once; **still no shadows** at 7,200 (the twin is the 4 x 4 stand-in, not the cascades) |
| sh-4, sh-5 | the same, frame dumps at 7,000 | the cascades rendered (D16 1024 x 1024 x 4); the passes that read them, and the compare samplers on D16 views |
| sh-6 | the same, `RX_VK_NO_PROGRAM_CACHE`, `RX_VK_IR` (a local logging change, not kept) | the compares' reference an integer LOD, their LOD a coordinate |
| sh-7 | + the reference read before the LOD from Ra+3 (a first guess, not kept) | no shadows: Ra+3 holds a coordinate |
| **sh-8** | **+ the lowering fix as committed** | **shadows**: 60.0 fps, `speed 1.000`, no guard line, no fatal |
| **sh-9** | **the committed code** (the twin code moved into helpers for the tests' fixtures) | the same shadows at 7,200; 60.0 fps; the twin made and copied once; no guard line |
| sh-shrine | the fix, slot_05 by Continue (`22:A,26:A,30:A`) | Yamiyo Shrine right, now with Link's shadow on the floor; 60.0 fps |
| sh-open | the fix, `profile-nosave` (empty) | the opening right: Zelda in the tunnels at 3,600, the first gameplay (Link in the cave, Move / Controls / Camera) at 6,000; 60.0 fps |

**Before (sh-1, 7,200, 2:10 PM)**: Lookout Landing in full sun, every surface lit the same; no shadow under Link on
the tower's platform, none from the stairs on the grass, the fences, the poles or the buildings.

**After (sh-8, 7,200, 2:10 PM)**: the same view with shadows: Link's shadow falls on the platform to his left, the
stairs and the walkway throw striped shadows on the grass under them, the palisade darkens the ground along the far
wall, the lamp posts and the buildings on the right cast long shadows across the grass, and the undersides of the
walkways are in shade.

## Checks

`run_all --changed main` (6 at once): 273 passed, 0 failed, 7 skipped (the Linux-only and spirv-val ones).

## What is left

- The lowering fix covers depth compares with a LOD and five values or more (ARRAY_2D, 3D or CUBE with a LOD;
  2D with a LOD and offsets). The order inside Rb (LOD, then offsets, then the reference, Maxwell's) is from this
  one program; a depth compare with a LOD and offsets was not seen in a run.
- Other five-value forms (no compare) keep the 4 + n packing; whether NVIDIA packs those as coordinates | rest too was
  not checked.
- The twin is copied whole each time its colour image was written: fine for the 4 x 4 stand-in (one copy in a run); a
  large R32F map compared every frame would cost two copies of its size a frame.
- Shadow quality (cascade size changes, soft shadows, TotK Recomp's `shadow_res` and PCSS) was not looked at.
