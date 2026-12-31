// SPDX-License-Identifier: MIT
//! The reference [`super::renodx_totk`] is held to: RenoDX's path as written in src/games/totk/tonemap.slang and
//! macleod_boynton.hlsli (github.com/clshortfuse/renodx at 43c067b7, MIT; Copyright (c) 2025 Carlos Lopez Jr.:
//! LICENSE-renodx.md), ported line by line in f64 with its searches of the ray's interval and its early returns, at the
//! mod's defaults. Its user grading (psychov_17, all neutral there) is left out. And the picture's own rules: mid grey,
//! the peak, no NaN, the hue.

#![allow(clippy::excessive_precision, clippy::many_single_char_names)] // (the definitions' digits; the HLSL's names)

use api::services::curve;

use super::renodx_totk as made;
use made::{BT709_TO_XYZ, BT2020_TO_XYZ, D65, XYZ_TO_BT709, XYZ_TO_BT2020, XYZ_TO_LMS};

type V = [f64; 3];
type M = [[f64; 3]; 3];

fn mul(m: &M, v: V) -> V {
    [0, 1, 2].map(|i| m[i][0] * v[0] + m[i][1] * v[1] + m[i][2] * v[2])
}
fn to_2020(c: V) -> V {
    mul(&XYZ_TO_BT2020, mul(&BT709_TO_XYZ, c))
}
fn to_709(c: V) -> V {
    mul(&XYZ_TO_BT709, mul(&BT2020_TO_XYZ, c))
}
fn lms_of(c2020: V) -> V {
    mul(&XYZ_TO_LMS, mul(&BT2020_TO_XYZ, c2020))
}
fn from_lms(lms: V) -> V {
    mul(&XYZ_TO_BT2020, mul(&made::invert(&XYZ_TO_LMS), lms))
}
fn max(c: V) -> f64 {
    c[0].max(c[1]).max(c[2])
}
fn lerp(a: f64, b: f64, t: f64) -> f64 {
    a + (b - a) * t
}
fn mb(lms: V) -> [f64; 2] {
    let t = lms[0] + lms[1];
    if t <= 0.0 { [0.0; 2] } else { [lms[0] / t, lms[2] / t] }
}
fn lms_mb(m: [f64; 2], t: f64) -> V {
    [m[0] * t, (1.0 - m[0]) * t, m[1] * t]
}
fn white() -> [f64; 2] {
    mb(mul(&XYZ_TO_LMS, [D65[0] / D65[1], 1.0, (1.0 - D65[0] - D65[1]) / D65[1]]))
}

/// ApplyBT2020 with a normalized purity: the colour, and the purity it had
fn apply_2020(rgb: V, purity: f64) -> (V, f64) {
    let lms = lms_of(rgb);
    let t = lms[0] + lms[1];
    if t <= 1e-6 {
        return (rgb, 0.0);
    }
    let (w, m) = (white(), mb(lms));
    let dir = [m[0] - w[0], m[1] - w[1]];
    if dir[0] * dir[0] + dir[1] * dir[1] < 1e-14 {
        return (rgb, 0.0);
    }
    let rgb_t0 = from_lms(lms_mb(w, t));
    let (mut t_lo, mut t_hi) = (0.0f64, 1e30f64);
    for i in 0..3 {
        let (a, b) = (rgb[i] - rgb_t0[i], rgb_t0[i]);
        let (lo, hi) = if a.abs() < 1e-20 {
            if b >= 0.0 { (-1e30, 1e30) } else { (1.0, 0.0) }
        } else if a > 0.0 {
            (-b / a, 1e30)
        } else {
            (-1e30, -b / a)
        };
        t_lo = t_lo.max(lo);
        t_hi = t_hi.min(hi);
    }
    if t_hi < t_lo {
        return (rgb.map(|v| v.max(0.0)), 0.0);
    }
    let t_max = t_hi.max(0.0);
    let p = if t_max > 1e-20 { (1.0 / t_max).clamp(0.0, 1.0) } else { 0.0 };
    let f = purity.clamp(0.0, 1.0) * t_max;
    (from_lms(lms_mb([w[0] + f * dir[0], w[1] + f * dir[1]], t)).map(|v| v.max(0.0)), p)
}

fn correct_purity(target: V, reference: V, strength: f64) -> V {
    let target = to_2020(target);
    let p = lerp(apply_2020(target, 1.0).1, apply_2020(to_2020(reference), 1.0).1, strength);
    to_709(apply_2020(target, p).0)
}

fn correct_hue_and_purity(target: V, reference: V, hue: f64, purity: f64) -> V {
    if hue <= 0.0 {
        return correct_purity(target, reference, purity);
    }
    let (t2020, r2020) = (to_2020(target), to_2020(reference));
    let t_lms = lms_of(t2020);
    let t = t_lms[0] + t_lms[1];
    if t <= 1e-6 {
        return target;
    }
    let applied = lerp(apply_2020(t2020, 1.0).1, apply_2020(r2020, 1.0).1, purity);
    let (w, a, b) = (white(), mb(t_lms), mb(lms_of(r2020)));
    let (td, rd) = ([a[0] - w[0], a[1] - w[1]], [b[0] - w[0], b[1] - w[1]]);
    let sq = |d: [f64; 2]| d[0] * d[0] + d[1] * d[1];
    if sq(td) < 1e-14 && sq(rd) < 1e-14 {
        return correct_purity(target, reference, purity);
    }
    let unit = |d: [f64; 2]| d.map(|v| v / sq(d).sqrt());
    let mut tu = if sq(td) > 1e-14 { unit(td) } else { [0.0; 2] };
    let ru = if sq(rd) > 1e-14 { unit(rd) } else { tu };
    if sq(td) <= 1e-14 {
        tu = ru;
    }
    let mut u = [lerp(tu[0], ru[0], hue), lerp(tu[1], ru[1], hue)];
    if sq(u) <= 1e-14 {
        u = if hue >= 0.5 { ru } else { tu };
    }
    u = u.map(|v| v / sq(u).max(1e-20).sqrt());
    let mut len = sq(td).sqrt();
    if len <= 1e-6 {
        len = sq(rd).sqrt();
    }
    let len = len.max(1e-6);
    let seed = from_lms(lms_mb([w[0] + u[0] * len, w[1] + u[1] * len], t));
    to_709(apply_2020(seed, applied).0)
}

fn vanilla(x: f64) -> f64 {
    1.0 - (-x).exp()
}
fn extended(x: f64) -> f64 {
    if x <= 0.18 { vanilla(x) } else { vanilla(0.18) + (-0.18f64).exp() * (x - 0.18) }
}
fn bt601(c: V) -> f64 {
    made::LUMA[0] * c[0] + made::LUMA[1] * c[1] + made::LUMA[2] * c[2]
}
/// ApplyVanillaToneMap and ApplyVanillaToneMapExtended, by their curve
fn by_curve(x: V, curve: fn(f64) -> f64) -> V {
    let y = bt601(x);
    let k = if y == 0.0 { 0.0 } else { curve(y) / y };
    let share = vanilla(y).clamp(0.0, 1.0).powi(2);
    x.map(|v| lerp(v * k, curve(v), share))
}

fn srgb_decode(e: f64) -> f64 {
    if e <= 0.04045 { e / 12.92 } else { ((e + 0.055) / 1.055).powf(2.4) }
}
fn srgb_encode(l: f64) -> f64 {
    if l <= 0.003_130_8 { l * 12.92 } else { 1.055 * l.powf(1.0 / 2.4) - 0.055 }
}

/// main's HDR branch, then the intermediate pass's gamma correction, what the picture's R11G11B10F target holds of it, and
/// the port's last limit
fn renodx(x: V, bias: f64, scale: f64, peak: f64) -> V {
    let sdr = by_curve(x, vanilla).map(|v| v.clamp(0.0, 1.0));
    let ext = by_curve(x, extended);
    let (hi, lo) = (max(sdr), sdr[0].min(sdr[1]).min(sdr[2]));
    let chroma = if hi == 0.0 { 0.0 } else { (hi - lo) / hi };
    let s = ((chroma - 0.02) / 0.1).clamp(0.0, 1.0);
    let c = correct_hue_and_purity(ext, sdr, 0.7 * s * s * (3.0 - 2.0 * s), 0.65);
    let m = max(c.map(f64::abs));
    let k = if m == 0.0 { 1.0 } else { m / (m * m + 1.0).sqrt() / m };
    let g = c.map(|v| v * k);
    let tri = g[0] * f64::from(2.0f32 / 3.0) + (g[1] + g[2]) * f64::from(2.0f32 / 3.0) - 1.0;
    let grade = (1.0 - tri * tri) * scale + bias;
    let top = max(g);
    let g = if top <= 0.0 { [0.0; 3] } else { g.map(|v| (top + (v - top) * grade) / k) };
    let g = g.map(|v| v.max(0.0));
    let p = srgb_decode(peak.powf(1.0 / 2.2));
    let t = to_2020(g).map(|v| v.max(0.0)).map(|v| p * v / (v * v + p * p).sqrt());
    let c = to_709(t).map(|v| srgb_encode(v.max(0.0)).powf(2.2));
    let high = max(to_2020(c));
    if high > peak { c.map(|v| v * peak / high) } else { c }
}

/// The words of TotK's uniform buffer, for a peak over the paper white
fn words(bias: f32, scale: f32, peak: f32) -> impl Fn(u32) -> f32 {
    move |w| match w {
        0 => bias,
        1 => scale,
        4 => peak,
        _ => f32::NAN,
    }
}
fn run(x: [f32; 3], bias: f32, scale: f32, peak: f32) -> [f32; 3] {
    let ops = made::curve(1.0);
    curve::evaluate_with(&ops, [x[0], x[1], x[2], 1.0, 1.0], words(bias, scale, peak))
}

/// A fixed row of colours: the same every run
fn colours(n: usize) -> Vec<[f32; 3]> {
    let mut seed = 36u64;
    let mut next = move || {
        seed = seed.wrapping_mul(6_364_136_223_846_793_005).wrapping_add(1_442_695_040_888_963_407);
        (seed >> 11) as f64 / (1u64 << 53) as f64
    };
    (0..n)
        .map(|_| {
            let scale = 10f64.powf(next() * 5.5 - 3.0);
            let mut c = [0; 3].map(|_| (next().powi(2) * scale) as f32);
            if next() < 0.1 {
                c[(next() * 3.0) as usize % 3] = 0.0;
            }
            c
        })
        .collect()
}

#[test]
fn the_curve_is_renodx_for_totk() {
    let ops = made::curve(1.0);
    assert!(curve::check(&ops).is_ok(), "{:?}", curve::check(&ops));
    println!("{} operations", ops.len());
    let mut cases = colours(4000);
    cases.extend([[0.18; 3], [1.0; 3], [50.0, 50.0, 50.0], [5.0, 1.0, 0.2], [0.0, 3.0, 0.0], [0.0, 0.0, 40.0]]);
    for (i, &x) in cases.iter().enumerate() {
        let (bias, scale) = [(1.0, 0.0), (1.0, 0.2), (0.9, 0.35)][i % 3];
        let peak = [2.0, 3.5, 5.0, 20.0][i % 4];
        let got = run(x, bias, scale, peak).map(f64::from);
        // (the reference of the inputs as the GPU has them: f32)
        let want = renodx(x.map(f64::from), f64::from(bias), f64::from(scale), f64::from(peak));
        let big = max(want).max(1e-3);
        let err = got.iter().zip(want).fold(0.0f64, |m, (a, b)| m.max((a - b).abs())) / big;
        assert!(err <= 2e-3, "{x:?} under {peak} gives {got:?}, RenoDX's path {want:?}");
    }
}

#[test]
fn mid_grey_stays_and_highlights_roll_off_into_the_peak() {
    for peak in [2.0f32, 3.5, 5.0, 20.0] {
        // (the game's mid grey, through the 2.2 the SDR picture is seen with; a grey stays grey)
        let [r, g, b] = run([0.18; 3], 1.0, 0.2, peak);
        let game = srgb_encode(vanilla(0.18)).powf(2.2);
        assert!((f64::from(g) - game).abs() < 0.01 * game, "mid grey {g} under {peak}, the game's {game}");
        assert!((r - g).abs() < 2e-3 && (b - g).abs() < 2e-3, "{r} {g} {b}");
        // (rising all the way, never past the peak, near it at the top)
        let mut last = 0.0;
        for i in 0..400 {
            let x = 10f32.powf(i as f32 * 0.02 - 4.0);
            let y = run([x; 3], 1.0, 0.2, peak)[1];
            assert!(y >= last * 0.9999 - 1e-6 && y <= peak * 1.0001, "{x} gives {y} after {last}, the peak {peak}");
            last = y;
        }
        assert!(last > 0.98 * peak, "the brightest grey {last}, the peak {peak}");
    }
}

#[test]
fn no_colour_passes_the_peak_or_is_no_number() {
    let odd = [f32::NAN, f32::INFINITY, -1.0, 0.0, 1e-38, 1e-7, 65024.0];
    let mut cases = colours(4000);
    for a in odd {
        for b in odd {
            cases.extend(odd.map(|c| [a, b, c]));
        }
    }
    for (i, &x) in cases.iter().enumerate() {
        let peak = [1.0, 2.0, 5.0, 50.0][i % 4];
        let c = run(x, 1.0, 0.3, peak);
        assert!(c.iter().all(|v| v.is_finite() && *v >= 0.0), "{x:?} gives {c:?}");
        let wide = max(to_2020(c.map(f64::from)));
        assert!(wide <= f64::from(peak) * 1.001, "{x:?} gives {c:?}, {wide} in BT.2020 over the peak {peak}");
    }
}

/// The peak the curve ends at is the display's: the game's own limit of it lifted
#[test]
fn the_peak_is_the_sliders() {
    for (nits, white) in [(400i64, 200i64), (700, 200), (1000, 200), (4000, 80), (1000, 100), (400, 400), (4000, 100)] {
        let patch = made::tone_map_patch(nits, white);
        // (what TotK gives its program, as read in the game: the lowest of the peak, 700 nits and 3.5 paper whites, over the
        // paper white)
        let told = (nits.min(700) as f32 / white as f32).min(3.5);
        let y = curve::evaluate_with(&patch.ops, [6e4, 6e4, 6e4, 1.0, 1.0], words(1.0, 0.0, told))[1];
        let want = nits as f32 / white as f32;
        assert!((y / want - 1.0).abs() < 0.01, "{nits} nits over {white}: {y}, not {want}");
        for (range, patch) in made::SCALER_RANGE.map(|r| (r, made::scaler_patch(r, nits, white))) {
            let limit = |x: f32| curve::evaluate(&patch.ops, [x / range, 0.0, 0.0, 1.0, 1.0])[0] * range;
            assert_eq!(limit(-0.5), 0.0);
            assert!((limit(0.7) - 0.7).abs() < 1e-6 && (limit(1e4) - want).abs() < 1e-3 * want);
        }
    }
}
