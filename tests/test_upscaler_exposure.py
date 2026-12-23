"""The Fixed upscaler exposure row (gpu/vk/upscaler_exposure.h, fix/quality; TotK Recomp's dlss_fixed_exposure, efb8962):
DLSS, FSR 4 and XeSS made for HDR colour take the exposure as 1 instead of their own (AutoExposure) only when they are
fed TotK's linear light before its bloom and the row is on. The C++ part checks the rule's table; the Python part that the
three engines use it as described: each flag of its own exposure left out when fixed, the fixed state part of what makes
a feature or context again (so the row changes at once), the row read from the settings snapshot, off by default, TotK's
alone, with its key saved. No game, GPU or vendor SDK required.

python -I -B tests/test_upscaler_exposure.py [--cxx g++]
"""
import argparse
import subprocess
import sys
import tempfile
import tomllib
from pathlib import Path

RUN_ALL_ARGS = ["--cxx", "{cxx}"]

ROOT = Path(__file__).resolve().parents[1]

FIXTURE = r'''
#include <cassert>
#include "upscaler_exposure.h"
int main() {
    using upscaler_exposure::fixed;
    assert(fixed(true, true, 1));                  // (TotK's linear input, row on: no auto exposure)
    assert(!fixed(true, true, 0));                 // (row off, the default: the vendor's own, as before)
    assert(!fixed(true, false, 1));                // (the game's native HDR after its tone map keeps it)
    assert(!fixed(false, true, 1) && !fixed(false, false, 1));   // (an LDR feature has no auto exposure to leave out)
    assert(fixed(true, true, 2));                  // (any non-zero value of the row)
    return 0;
}
'''


def check_sources():
    vk = ROOT / "gpu" / "vk"
    dlss = (vk / "vk_dlss.cpp").read_text(encoding="utf-8")
    fsr4 = (vk / "vk_fsr4.cpp").read_text(encoding="utf-8")
    xess = (vk / "vk_xess.cpp").read_text(encoding="utf-8")
    rule = "upscaler_exposure::fixed(hdr, temporal_hdr_input(), opts.upscaler_fixed_exposure)"
    # (TotK's scene before its bloom goes to a context made for HDR colour alone, whatever the game presents: DLSS's, FSR 4's
    # and XeSS's each ask temporal_hdr_input beside the native HDR; without it FSR 4 and XeSS never drew in SDR)
    for name, text in (("vk_dlss.cpp", dlss), ("vk_fsr4.cpp", fsr4), ("vk_xess.cpp", xess)):
        assert "present_native_pq.load(std::memory_order_relaxed) || temporal_hdr_input()" in text, \
            f"{name}: an HDR context for TotK's scene before its bloom"
    # (FSR 4: in make_context, which makes the context, and in prepare, which makes it again when it changes)
    for name, text, n in (("vk_dlss.cpp", dlss, 1), ("vk_fsr4.cpp", fsr4, 2), ("vk_xess.cpp", xess, 1)):
        assert text.count(rule) == n, f"{name}: the fixed state from the rule where it is made"
        assert '#include "upscaler_exposure.h"' in text, name
    # (DLSS: AutoExposure only without fixed; the fixed state remakes the feature and keys its refusal)
    assert "(hdr && !fixed ? NVSDK_NGX_DLSS_Feature_Flags_AutoExposure : 0)" in dlss, "vk_dlss.cpp: AutoExposure unless fixed"
    assert "NVSDK_NGX_DLSS_Feature_Flags_IsHDR | NVSDK_NGX_DLSS_Feature_Flags_AutoExposure" not in dlss, \
        "vk_dlss.cpp: no AutoExposure set with IsHDR regardless of the row"
    assert "s.feature_fixed == fixed" in dlss and "s.feature_fixed = fixed;" in dlss, "vk_dlss.cpp: the row remakes the feature"
    assert "(fixed ? 1ull << 62 : 0)" in dlss, "vk_dlss.cpp: the fixed state in the refusal's key"
    # (FSR 4: FFX_UPSCALE_ENABLE_AUTO_EXPOSURE only without fixed; a context of the other state is made again)
    assert "(fixed ? 0u : (uint32_t)FFX_UPSCALE_ENABLE_AUTO_EXPOSURE)" in fsr4, "vk_fsr4.cpp: auto exposure unless fixed"
    assert "s.context->fixed != fixed" in fsr4 and "s.context->fixed == fixed" in fsr4, "vk_fsr4.cpp: remade"
    assert "c->fixed = fixed" in fsr4, "vk_fsr4.cpp: the context keeps its state"
    # (XeSS: XESS_INIT_FLAG_ENABLE_AUTOEXPOSURE only without fixed)
    assert "(fixed ? 0u : (uint32_t)XESS_INIT_FLAG_ENABLE_AUTOEXPOSURE)" in xess, "vk_xess.cpp: auto exposure unless fixed"
    assert "c->fixed == fixed" in xess and "make_context(ow, oh, preset, ranges[preset], hdr, fixed)" in xess, "vk_xess.cpp: remade"
    # (the row: read from the snapshot, off by default, TotK's alone, its key saved)
    options = (vk / "settings" / "options.h").read_text(encoding="utf-8")
    assert "int upscaler_fixed_exposure = 0;" in options, "options.h: off by default"
    module = (vk / "settings" / "upscaler.cpp").read_text(encoding="utf-8")
    assert '"upscaler_fixed_exposure") {' in module and \
        "take_setting(opts.upscaler_fixed_exposure, now.upscaler_fixed_exposure);" in module, "settings/upscaler.cpp: taken"
    graphics = tomllib.loads((ROOT / "game/mods/graphics/mod.toml").read_text(encoding="utf-8"))
    rows = [s for s in graphics["settings"] if s["id"] == "upscaler_fixed_exposure"]
    assert len(rows) == 1, "graphics/mod.toml: one Fixed upscaler exposure row"
    row = rows[0]
    assert row["type"] == "toggle" and row["default"] is False and row["hideWhen"] == "!game.totk", row
    assert row["abi"] == ["renderer"] and row["store"] == "options", row
    assert sorted(row["shownIn"]) == [1, 2, 4, 5, 7, 8], "shown with DLSS, DLAA, FSR 4 (and its AA), XeSS (and its AA)"
    assert "upscaler_fixed_exposure" in (ROOT / "game/settings_abi.h").read_text(encoding="utf-8"), "schema-gen run"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default="g++")
    args = parser.parse_args()
    check_sources()
    with tempfile.TemporaryDirectory(prefix="upscaler-exposure-") as tmp:
        src = Path(tmp) / "fixture.cpp"
        exe = Path(tmp) / "fixture.exe"
        src.write_text(FIXTURE, encoding="utf-8")
        subprocess.run([args.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "gpu" / "vk"), str(src),
                        "-o", str(exe)], check=True)
        r = subprocess.run([str(exe)])
        if r.returncode:
            sys.exit("FAIL: upscaler_exposure::fixed")
    print("PASS: the Fixed upscaler exposure row leaves out DLSS's, FSR 4's and XeSS's own exposure only on TotK's linear input")


if __name__ == "__main__":
    main()
