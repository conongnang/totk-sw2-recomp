//! HDR, a system mod: the HDR settings, and RenoDX's PsychoV35 tone map for the game's own HDR (#2434; it was the
//! renderer's `ir_opt/scene_tonemap_pass.h` and `psychov35.h`, and its Tone mapper row).
//!
//! **HDR**, **paper white**, **peak brightness** and **contrast** (`hdr`, `hdr_paper_white`, `hdr_peak_brightness`,
//! `hdr_contrast`): declared here, their keys as players' option files hold them; their effect is the renderer's, which
//! reads them from the settings snapshot (`"abi"`): the HDR10 swapchain, the paper white and the peak the game is told,
//! the Expanded picture's grade. Nothing of them is this crate's code.
//!
//! **HDR tone mapper** (`hdr_tone_mapper`): with HDR on Native and an HDR display (the renderer's `hdr`), PsychoV35.
//! The mod puts it in the game's scene mapping programs as a curve patch (`gfx.programs.patchCurve`, [`psychov35`]):
//! the renderer finds them by their Narkowicz fit's constants and channels and emits the curve in place of the fit,
//! knowing neither. And it asks for the scene buffer in RGBA16F (`game_core::render::want_scene_rgba16f`, the hook site
//! `render.sceneFormat`), for the curve's highlights past 1; the host takes it with Native HDR alone, and the
//! upscalers take that scene. Vanilla keeps the game's own fit and its R11G11B10F scene.
//!
//! **TotK's HDR tone mapper** (`hdr_totk_tone_mapper`): the same with TotK's program and RenoDX's tone map for that game
//! ([`renodx_totk`]). TotK draws its own HDR10 (Native): this takes the place of the curve in it, so the HUD, the text and
//! the menus stay at the paper white, and the game's own encoding, menus and movies stay as they are. Two more patches
//! lift the limit its scaler puts on the picture (700 nits at a paper white of 200) to the display's peak. TotK's scene
//! needs no other format. The peak and the paper white are in the patches: a change of either makes them again, once the
//! slider has rested ([`SETTLE`]), as each makes the renderer translate the programs again.

pub mod psychov35;
pub mod renodx_totk;

use api::journal::Live;
use api::mods::{Mod, ModCx, ModError};
use api::settings::{Publish, SettingValue};
use api::value::Handle;

/// The mod's id.
pub const ID: &str = "system/hdr";

/// HDR's key: 0 Off, 1 Expanded, 2 Native.
pub const HDR: &str = "hdr";
/// The tone mapper's key: 0 Vanilla, 1 PsychoV35.
pub const TONE_MAPPER: &str = "hdr_tone_mapper";
/// TotK's tone mapper's key: 0 Vanilla, 1 RenoDX.
pub const TOTK_TONE_MAPPER: &str = "hdr_totk_tone_mapper";
/// The peak's key, nits.
pub const PEAK: &str = "hdr_peak_brightness";
/// The paper white's key, nits.
pub const PAPER_WHITE: &str = "hdr_paper_white";
/// TotK's tone mapper's RenoDX.
pub const RENODX: i64 = 1;
/// The frames the peak and the paper white must rest before RenoDX's patches are made again for them.
pub const SETTLE: u32 = 30;
/// HDR's Native.
pub const NATIVE: i64 = 2;
/// The tone mapper's PsychoV35.
pub const PSYCHOV35: i64 = 1;
/// The game build whose scene mapping programs the curve patch was made for: Ocarina of Time's (its Narkowicz fit's
/// constants and channels). Another game's programs may hold the same fit for some other use, so the patch is asked
/// for in this build alone.
pub const BUILD: &str = "e0f3ccfaf50065ae4ea01eb5aeb13b1a45da3348";

/// TotK's build (the Switch 2 Edition, 1.4.3), which RenoDX's tone map for it was made for.
pub const TOTK_BUILD: &str = "6fc84352f8ff29908d3e708f11be183a9593c8e6";

/// Whether the curve patch and its RGBA16F scene belong to the game build `build_id` (hex): [`BUILD`] alone.
#[must_use]
pub fn patches_in(build_id: &str) -> bool {
    build_id.eq_ignore_ascii_case(BUILD)
}

/// What the mod asks of the renderer and the host for a choice of the settings.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub struct Plan {
    /// PsychoV35 in the scene mapping programs (the curve patch).
    pub curve: bool,
    /// The scene buffer RGBA16F.
    pub rgba16f_scene: bool,
    /// RenoDX's tone map in TotK's programs, for this peak and paper white (nits).
    pub renodx: Option<(i64, i64)>,
}

impl Plan {
    /// The plan for HDR `hdr`, the tone mapper `tone`, whether the display is HDR (`display_hdr`: the renderer's
    /// HDR10 swapchain; without one, Native shows the game's SDR picture and its fit stays) and whether the game is the
    /// build the patch is for (`patch_build`, [`patches_in`]; in another, Native HDR is the game's own, untouched).
    #[must_use]
    pub fn of(hdr: i64, tone: i64, display_hdr: bool, patch_build: bool) -> Plan {
        let on = hdr == NATIVE && tone == PSYCHOV35 && display_hdr && patch_build;
        Plan { curve: on, rgba16f_scene: on, renodx: None }
    }

    /// The plan in TotK, for HDR `hdr`, its tone mapper `tone`, whether the display is HDR and the sliders' `nits` (the
    /// peak, the paper white).
    #[must_use]
    pub fn of_totk(hdr: i64, tone: i64, display_hdr: bool, nits: (i64, i64)) -> Plan {
        let on = hdr == NATIVE && tone == RENODX && display_hdr;
        Plan { renodx: on.then_some(nits), ..Plan::default() }
    }

    /// The patches it asks for.
    fn patches(self) -> Vec<api::services::gfx_programs::CurvePatch> {
        let mut v = Vec::new();
        if self.curve {
            v.push(psychov35::patch());
        }
        if let Some((peak, white)) = self.renodx {
            v.extend(renodx_totk::patches(peak, white));
        }
        v
    }

    /// Whether `to` differs from this in RenoDX's nits alone: a slider on the move, which may rest first.
    fn only_nits(self, to: Plan) -> bool {
        self.renodx.is_some() && to.renodx.is_some() && self != to
    }
}

/// HDR, as a native system mod.
#[derive(Debug, Default)]
pub struct Hdr {
    hooks: Vec<Handle>,
    /// Whether the game is [`BUILD`] (read at the start).
    patch_build: bool,
    /// Whether it is [`TOTK_BUILD`].
    totk: bool,
    applied: Option<Plan>,
    /// The plan waited for while a slider moves, and the frames it has rested.
    waiting: Option<(Plan, u32)>,
    /// HDR and the tone mapper as last read: at the start and when either changes, not each frame.
    hdr: i64,
    tone: i64,
    /// The peak and the paper white, nits.
    nits: (i64, i64),
    /// `HOS_VI_HDR_REPORT=1`: the game is told HDR10 on any display (host/nn_vi.c), so its tone map is to be seen there too.
    reported: bool,
}

fn setting_i64(cx: &mut ModCx<'_>, key: &str) -> i64 {
    cx.settings().get(key).map_or(0, |v: SettingValue| i64::of_value(&v))
}

/// Says the scene buffer is wanted RGBA16F, or no more (the host's word: `game_core::render`).
fn want_scene(on: bool) {
    game_core::render::want_scene_rgba16f(on);
}

impl Hdr {
    /// The two settings read again (at the start and when one changed).
    fn read(&mut self, cx: &mut ModCx<'_>) {
        self.hdr = setting_i64(cx, HDR);
        self.tone = setting_i64(cx, if self.totk { TOTK_TONE_MAPPER } else { TONE_MAPPER });
        self.nits = (setting_i64(cx, PEAK), setting_i64(cx, PAPER_WHITE));
    }

    /// The plan of the settings and the renderer now, applied when it changed.
    fn follow(&mut self, cx: &mut ModCx<'_>) {
        let display_hdr = cx.api.gfx().renderer().hdr;
        let plan = if self.totk {
            Plan::of_totk(self.hdr, self.tone, display_hdr || self.reported, self.nits)
        } else {
            Plan::of(self.hdr, self.tone, display_hdr, self.patch_build)
        };
        if self.applied == Some(plan) {
            self.waiting = None;
            return;
        }
        if self.applied.is_some_and(|a| a.only_nits(plan)) {
            let rested = match self.waiting {
                Some((p, n)) if p == plan => n + 1,
                _ => 0,
            };
            self.waiting = Some((plan, rested));
            if rested < SETTLE {
                return;
            }
        }
        self.waiting = None;
        for h in self.hooks.drain(..) {
            cx.api.gfx().release_hook(h);
        }
        for p in plan.patches() {
            match cx.api.gfx().patch_curve(&p) {
                Ok(h) => self.hooks.push(h),
                Err(e) => cx.api.log(api::services::LogLevel::Warn, &format!("hdr: the tone map's curve patch: {e}")),
            }
        }
        want_scene(plan.rgba16f_scene);
        self.applied = Some(plan);
    }
}

impl Mod for Hdr {
    fn start(&mut self, cx: &mut ModCx<'_>) -> Result<(), ModError> {
        cx.journal()
            .live(Live { what: "the RGBA16F scene asked for".to_owned(), undo: Box::new(|_, _| want_scene(false)) });
        self.patch_build = patches_in(&cx.api.build_id());
        self.totk = cx.api.build_id().eq_ignore_ascii_case(TOTK_BUILD);
        self.reported = std::env::var("HOS_VI_HDR_REPORT").is_ok_and(|v| v == "1");
        if !self.patch_build && !self.totk {
            cx.api.log(
                api::services::LogLevel::Info,
                "hdr: the PsychoV35 tone mapper is not applied: its curve patch is made for another game build",
            );
        }
        self.read(cx);
        self.follow(cx);
        Ok(())
    }

    fn frame(&mut self, cx: &mut ModCx<'_>) {
        // (the renderer's HDR10 swapchain comes and goes with the display: its state is read each frame; the settings
        // only when they change)
        self.follow(cx);
    }

    fn setting_changed(&mut self, cx: &mut ModCx<'_>, key: &str) {
        if [HDR, TONE_MAPPER, TOTK_TONE_MAPPER, PEAK, PAPER_WHITE].contains(&key) {
            self.read(cx);
            self.follow(cx);
        }
    }

    fn stop(&mut self, _cx: &mut ModCx<'_>) {
        // (the journal releases the curve patch and takes the RGBA16F scene back after this)
        self.hooks.clear();
        self.waiting = None;
        self.applied = None;
    }
}

api::native_mod!(Hdr::default(), keys: [HDR, TONE_MAPPER, TOTK_TONE_MAPPER, PEAK, PAPER_WHITE]);

#[cfg(test)]
mod reference;
#[cfg(test)]
mod renodx_totk_reference;

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_manifest_keeps_the_options_files_keys() {
        let m = crate::manifest();
        assert_eq!(m.id, ID);
        assert_eq!(m.permissions.as_ref(), ["gfx.curve"]);
        let keys: Vec<&str> = m.settings.iter().map(|s| s.key.as_ref()).collect();
        assert_eq!(
            keys,
            [
                "hdr",
                "hdr_paper_white",
                "hdr_peak_brightness",
                "hdr_contrast",
                "hdr_tone_mapper",
                "hdr_totk_tone_mapper"
            ]
        );
        for s in m.settings.iter() {
            assert!(matches!(s.store, api::settings::Store::Options), "{}", s.key);
        }
        // (HDR off, and RenoDX in TotK once a player picks Native)
        let default = |key: &str| m.settings.iter().find(|s| s.key == key).map(|s| i64::of_value(&s.default));
        assert_eq!((default(HDR), default(TONE_MAPPER), default(TOTK_TONE_MAPPER)), (Some(0), Some(0), Some(RENODX)));
    }

    #[test]
    fn each_setting_has_its_plan() {
        for hdr in 0..=2 {
            for tone in 0..=1 {
                for display in [false, true] {
                    for build in [false, true] {
                        let p = Plan::of(hdr, tone, display, build);
                        let on = hdr == 2 && tone == 1 && display && build;
                        assert_eq!(
                            p,
                            Plan { curve: on, rgba16f_scene: on, renodx: None },
                            "hdr {hdr}, tone {tone}, display {display}, build {build}"
                        );
                    }
                }
            }
        }
    }

    #[test]
    fn renodx_is_totks_with_native_hdr_on_an_hdr_display_alone() {
        for hdr in 0..=2 {
            for tone in 0..=1 {
                for display in [false, true] {
                    let p = Plan::of_totk(hdr, tone, display, (1000, 200));
                    let on = hdr == 2 && tone == 1 && display;
                    assert_eq!(p.renodx, on.then_some((1000, 200)), "hdr {hdr}, tone {tone}, display {display}");
                    // (nothing asked of the renderer or the host otherwise: each other choice stays as it was)
                    assert_eq!(p.patches().len(), if on { 3 } else { 0 });
                    assert!(!p.curve && !p.rgba16f_scene);
                }
            }
        }
        let at = |peak, white| Plan::of_totk(2, 1, true, (peak, white));
        assert!(at(1000, 200).only_nits(at(1100, 200)) && at(1000, 200).only_nits(at(1000, 210)));
        assert!(!at(1000, 200).only_nits(at(1000, 200)) && !at(1000, 200).only_nits(Plan::default()));
        assert!(!Plan::default().only_nits(at(1000, 200)));
        assert_ne!(at(1000, 200).patches(), at(1100, 200).patches());
        for p in at(1000, 200).patches() {
            assert!(api::services::gfx_programs::curve_hook(&p).is_ok());
        }
    }

    #[test]
    fn the_curve_patch_is_for_ocarina_of_times_build_alone() {
        // (the hook site table's build: the patch's fit was read from its programs)
        assert!(patches_in("e0f3ccfaf50065ae4ea01eb5aeb13b1a45da3348"));
        assert!(patches_in("E0F3CCFAF50065AE4EA01EB5AEB13B1A45DA3348"));
        // (TotK's Switch 2 Edition, and no build at all)
        assert!(!patches_in("6fc84352f8ff29908d3e708f11be183a9593c8e6"));
        assert!(!patches_in(""));
        assert_eq!(Plan::of(NATIVE, PSYCHOV35, true, false), Plan::default());
    }

    #[test]
    fn the_scene_asked_for_reaches_the_host() {
        // (a build that places render.sceneFormat: Ocarina of Time's)
        host_sys::fake::set_build("test", "e0f3ccfaf50065ae4ea01eb5aeb13b1a45da3348");
        want_scene(true);
        assert!(host_sys::render::scene_rgba16f_wanted());
        want_scene(false);
        assert!(!host_sys::render::scene_rgba16f_wanted());
        // (TotK's: no site picks the scene's format, so it is not asked for)
        host_sys::fake::set_build("test", "6fc84352f8ff29908d3e708f11be183a9593c8e6");
        want_scene(true);
        assert!(!host_sys::render::scene_rgba16f_wanted());
        host_sys::fake::set_build("", "");
    }

    #[test]
    fn the_patch_is_one_the_renderer_takes() {
        let p = psychov35::patch();
        let k = api::services::gfx_programs::curve_hook(&p).unwrap();
        let api::services::host::ProgramHookKind::Curve { shape, find, weights, ops } = k else {
            panic!("not a curve")
        };
        assert_eq!(shape, api::services::curve::CurveShape::Fit);
        assert_eq!(&*find, &psychov35::FIT);
        assert_eq!(weights, psychov35::CHANNEL_WEIGHTS);
        assert_eq!(ops.len(), p.ops.len() * 4);
        // (the game's channel weights as the C++ pass had them, to the bit)
        assert_eq!(psychov35::CHANNEL_WEIGHTS.map(f32::to_bits), [0x3e99_096c, 0x3f16_2b6b, 0x3dea_4a8c]);
    }
}
