// (TotK NS2E, fix/quality) Whether an upscaler made for HDR colour takes the exposure as 1 instead of working it out from
// each frame (NVIDIA DLSS's AutoExposure, AMD FSR 4's FFX_UPSCALE_ENABLE_AUTO_EXPOSURE, Intel XeSS's
// XESS_INIT_FLAG_ENABLE_AUTOEXPOSURE). TotK Recomp's dlss_fixed_exposure (efb8962, fd08b5c; MIT, Copyright (c) 2026
// Valiantsin Dzerakh): before TotK's bloom the scene is linear light already exposed by the game, and in the Depths, where
// the whole scene is dark, DLSS's own estimate moved with the camera, so large fogged blocks far off turned darker or
// lighter for a frame (a flat patch read 30.09-30.79 of 255 frame to frame with it, 30.4-30.7 steady without). Off by
// default there and here (the Fixed upscaler exposure row): the vendors' own exposure as before. Plain code with no Vulkan
// calls: tests/test_upscaler_exposure.py compiles it alone.
#pragma once

namespace upscaler_exposure {

/// Whether the feature or context is made without its own exposure: made for HDR colour (hdr), fed the scene's linear
/// light before the game's bloom (pre_bloom: vk_temporal.cpp temporal_hdr_input), and the row on (row: opts.upscaler_fixed_exposure).
/// The game's native HDR picture after its tone map (pre_bloom false) keeps the vendor's exposure
inline bool fixed(bool hdr, bool pre_bloom, int row) {
    return hdr && pre_bloom && row != 0;
}

}  // namespace upscaler_exposure
