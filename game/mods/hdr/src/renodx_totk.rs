// SPDX-License-Identifier: MIT
//! RenoDX's tone map for Tears of the Kingdom (github.com/clshortfuse/renodx at 43c067b7, src/games/totk/tonemap.slang
//! and macleod_boynton.hlsli, src/shaders/colorcorrect.hlsl and src/shaders/tonemap/neutwo.hlsl; Copyright (c) 2025
//! Carlos Lopez Jr., MIT: LICENSE-renodx.md beside this crate; the game mod by souperman9, its tone map by Musa), at the
//! mod's defaults. The port of it to straight-line GLSL in TotK Recomp (runtime/shaders/hdr_tonemap.frag, MIT) was the
//! guide.
//!
//! TotK's own tone map is `1 - e^-x`, by channel and by luminance, over the bloom and the scene added, then a grade of
//! the saturation. In its HDR output a second part lifts what comes out above a threshold towards the peak the console
//! told it. RenoDX's takes the scene from before the curve instead:
//!
//! 1. the game's curve, carried on along its tangent above mid grey (0.18), so highlights keep their light;
//! 2. the hue moved 70% and the purity 65% of the way to what the game's SDR picture has there (MacLeod and Boynton's
//!    chromaticities, in BT.2020), so fire and sky keep the game's colours;
//! 3. the game's saturation grade, over the colour brought under 1 and back;
//! 4. each BT.2020 channel rolled off into the peak (Neutwo), after the peak was moved against step 5;
//! 5. sRGB's curve exchanged for a pure 2.2 one, which is what the game's SDR picture is seen through on a display.
//!
//! Three things here are not RenoDX's:
//!  - step 2 is solved, not searched. A purity of 1 is the point where the hue's ray leaves BT.2020: there the lowest of
//!    the channels over white's is 0. So a colour's purity is 1 less that lowest ratio, and the point at a purity needs
//!    no interval of the ray. A colour with no hue at all while the game's SDR picture has one there takes no hue from
//!    it, as the SDR curve only ever takes purity away;
//!  - after step 5 the colour is brought under the peak once more, as a whole: leaving BT.709 the last step could lift a
//!    saturated colour's strongest channel a little past it;
//!  - the light is limited to 100,000 and to 0 at the start (nothing the game's buffers hold is outside it).

#![allow(clippy::excessive_precision)] // (the matrices' digits as RenoDX has them)

use api::services::curve::{CurveBuilder, CurveOp, CurveShape};
use api::services::gfx_programs::CurvePatch;

use crate::psychov35::Ops;

/// Where the game's curve goes on straight (the mod's "SDR Blend Factor", 18).
pub const PIVOT: f64 = 0.18;
/// How far the hue goes to the SDR picture's (the mod's "Hue Shift", 70).
pub const HUE: f64 = 0.70;
/// How far the purity goes (the mod's "SDR Blowout", 65).
pub const PURITY: f64 = 0.65;
/// The SDR picture's chroma where its hue starts to count, and where it counts whole.
pub const HUE_GATE: [f64; 2] = [0.02, 0.12];

/// `1 - e^-x` as the game's program has it: `1 - exp2(x * EXPONENT)`.
#[allow(clippy::approx_constant)] // (the program's own constant, looked for by its bits)
pub const EXPONENT: f32 = -1.442_695;
/// The luminance weights the game's program takes (BT.601's to 4 digits), which tell its channels apart.
pub const CHANNEL_WEIGHTS: [f32; 3] = [0.2989, 0.5866, 0.1144];
/// The light the bloom is limited to there.
pub const BLOOM_LIMIT: f32 = 10000.0;
/// The words of its uniform buffer: the saturation grade's foot and height, and the peak over the paper white. Only the
/// program of the HDR output reads the last, so the SDR one, which is the same up to there, does not take the curve.
pub const WORD_GRADE: [u32; 2] = [0, 1];
/// The peak's.
pub const WORD_PEAK: u32 = 4;
/// The game's own limits of the peak: it draws for the lowest of the display's, this in nits, and
/// [`GAME_RANGE_LIMIT`] times the paper white (its settings for the display's modes; read from what it gives its program).
pub const GAME_PEAK_LIMIT: f64 = 700.0;
/// The peak over the paper white the game goes to at most.
pub const GAME_RANGE_LIMIT: f64 = 3.5;

/// RenoDX's BT.601 luminance (its luma::from::BT601).
pub const LUMA: [f64; 3] = [0.298_903_070_3, 0.586_619_854_7, 0.114_477_075_1];

type M = [[f64; 3]; 3];

/// Linear BT.709 to XYZ (rows).
pub const BT709_TO_XYZ: M = [
    [0.4123907993, 0.3575843394, 0.1804807884],
    [0.2126390059, 0.7151686788, 0.0721923154],
    [0.0193308187, 0.1191947798, 0.9505321522],
];
/// XYZ to linear BT.709.
pub const XYZ_TO_BT709: M = [
    [3.2409699419, -1.5373831776, -0.4986107603],
    [-0.9692436363, 1.8759675015, 0.0415550574],
    [0.0556300797, -0.2039769589, 1.0569715142],
];
/// Linear BT.2020 to XYZ.
pub const BT2020_TO_XYZ: M = [
    [0.6369580483, 0.1446169036, 0.1688809752],
    [0.2627002120, 0.6779980715, 0.0593017165],
    [0.0, 0.0280726930, 1.0609850577],
];
/// XYZ to linear BT.2020.
pub const XYZ_TO_BT2020: M = [
    [1.7166511880, -0.3556707838, -0.2533662814],
    [-0.6666843518, 1.6164812366, 0.0157685458],
    [0.0176398574, -0.0427706133, 0.9421031212],
];
/// XYZ to the cones (Stockman and Sharpe's 2006 fundamentals).
pub const XYZ_TO_LMS: M = [
    [0.185082982238733, 0.584081279463687, -0.0240722415044404],
    [-0.134433056469973, 0.405752392775348, 0.0358252602217631],
    [0.000789456671966863, -0.000912281325916184, 0.0198490812339463],
];
/// D65's x and y as RenoDX has them.
pub const D65: [f64; 2] = [0.31272, 0.32903];

fn mul(a: &M, b: &M) -> M {
    let mut r = [[0.0; 3]; 3];
    for (i, row) in r.iter_mut().enumerate() {
        for (j, v) in row.iter_mut().enumerate() {
            *v = (0..3).map(|k| a[i][k] * b[k][j]).sum();
        }
    }
    r
}
fn apply(m: &M, v: [f64; 3]) -> [f64; 3] {
    m.map(|r| r[0] * v[0] + r[1] * v[1] + r[2] * v[2])
}
/// The inverse of `m`.
pub(crate) fn invert(m: &M) -> M {
    let c = |i: usize, j: usize| {
        let (a, b) = ((i + 1) % 3, (i + 2) % 3);
        let (x, y) = ((j + 1) % 3, (j + 2) % 3);
        m[a][x] * m[b][y] - m[a][y] * m[b][x]
    };
    let det: f64 = (0..3).map(|j| m[0][j] * c(0, j)).sum();
    let mut r = [[0.0; 3]; 3];
    for (i, row) in r.iter_mut().enumerate() {
        for (j, v) in row.iter_mut().enumerate() {
            *v = c(j, i) / det;
        }
    }
    r
}

/// The tone map of `scene` (the bloom and the scene added, linear BT.709), the game's saturation `grade` (its foot, its
/// height) and the display's `peak` over the paper white, over `o`: linear BT.709 over the paper white.
#[allow(clippy::too_many_lines)] // (one formula, in the order the head of the file has)
pub fn tone_map<O: Ops>(o: &mut O, scene: [O::F; 3], grade: [O::F; 2], peak: O::F) -> [O::F; 3] {
    let zero = o.imm(0.0);
    let one = o.imm(1.0);
    let max3 = |o: &mut O, v: [O::F; 3]| {
        let m = o.max(v[0], v[1]);
        o.max(m, v[2])
    };
    let min3 = |o: &mut O, v: [O::F; 3]| {
        let m = o.min(v[0], v[1]);
        o.min(m, v[2])
    };
    let dot = |o: &mut O, w: [f64; 3], v: [O::F; 3]| {
        let w = w.map(|x| o.imm(x as f32));
        let p = o.mul(w[0], v[0]);
        let p = o.fma(w[1], v[1], p);
        o.fma(w[2], v[2], p)
    };
    let mat = |o: &mut O, m: &M, v: [O::F; 3]| m.map(|row| dot(o, row, v));
    // a + (b - a) t
    let mix = |o: &mut O, a: O::F, b: O::F, t: O::F| {
        let d = o.sub(b, a);
        o.fma(d, t, a)
    };
    let saturate = |o: &mut O, v: O::F| {
        let v = o.max(v, zero);
        o.min(v, one)
    };
    // x^e, x at least 0
    let pow = |o: &mut O, x: O::F, e: f64| {
        let l = o.log2(x);
        let e = o.imm(e as f32);
        let l = o.mul(l, e);
        o.exp2(l)
    };

    let top = o.imm(1e5);
    let x = scene.map(|v| {
        let v = o.max(v, zero);
        o.min(v, top)
    });

    // 1. The game's curve, and the same carried on along its tangent past the pivot; each by luminance and by channel, the
    //    second the more the brighter the colour is
    let exponent = o.imm(EXPONENT);
    let pivot = o.imm(PIVOT as f32);
    let slope = o.imm((-PIVOT).exp() as f32);
    let foot = o.imm((1.0 - (-PIVOT).exp() - (-PIVOT).exp() * PIVOT) as f32);
    let curves = |o: &mut O, v: O::F| {
        let e = o.mul(v, exponent);
        let e = o.exp2(e);
        let sdr = o.sub(one, e);
        let straight = o.fma(slope, v, foot);
        let past = o.gt(v, pivot);
        (sdr, o.select(past, straight, sdr))
    };
    let luma = dot(o, LUMA, x);
    let (luma_sdr, luma_ext) = curves(o, luma);
    let some = o.gt(luma, zero);
    let divisor = o.select(some, luma, one);
    let scale_sdr = o.div(luma_sdr, divisor);
    let scale_ext = o.div(luma_ext, divisor);
    let share = o.mul(luma_sdr, luma_sdr);
    let mut sdr = x;
    let mut ext = x;
    for i in 0..3 {
        let (channel_sdr, channel_ext) = curves(o, x[i]);
        let a = o.mul(x[i], scale_sdr);
        let a = mix(o, a, channel_sdr, share);
        sdr[i] = saturate(o, a);
        let a = o.mul(x[i], scale_ext);
        ext[i] = mix(o, a, channel_ext, share);
    }

    // 2. The hue and the purity towards the SDR picture's. (r, b) = (L, S) / (L + M); a colour's place is its distance from
    //    white's on this plane, and L + M stays
    let bt709_to_2020 = mul(&XYZ_TO_BT2020, &BT709_TO_XYZ);
    let bt2020_to_709 = mul(&XYZ_TO_BT709, &BT2020_TO_XYZ);
    let to_lms = mul(&mul(&XYZ_TO_LMS, &BT2020_TO_XYZ), &bt709_to_2020);
    let lms_to_2020 = mul(&XYZ_TO_BT2020, &invert(&XYZ_TO_LMS));
    let white = apply(&XYZ_TO_LMS, [D65[0] / D65[1], 1.0, (1.0 - D65[0] - D65[1]) / D65[1]]);
    let white = [white[0] / (white[0] + white[1]), white[2] / (white[0] + white[1])];
    // (white's BT.2020 at an L + M of 1, and what a step on the plane adds to it)
    let white_rgb = apply(&lms_to_2020, [white[0], 1.0 - white[0], white[1]]);
    let step: [[f64; 2]; 3] = lms_to_2020.map(|r| [r[0] - r[1], r[2]]);
    let tiny = o.imm(1e-6);
    // (a colour's L + M, whether it has light, its unit direction from white, its purity)
    let place = |o: &mut O, c: [O::F; 3]| {
        let lms = mat(o, &to_lms, c);
        let t = o.add(lms[0], lms[1]);
        let lit = o.gt(t, tiny);
        let safe = o.select(lit, t, one);
        let r = o.div(lms[0], safe);
        let b = o.div(lms[2], safe);
        let w = white.map(|w| o.imm(w as f32));
        let d = [o.sub(r, w[0]), o.sub(b, w[1])];
        let l = o.mul(d[0], d[0]);
        let l = o.fma(d[1], d[1], l);
        let near = o.imm(1e-14);
        let coloured = o.gt(l, near);
        let l = o.select(coloured, l, one);
        let l = o.sqrt(l);
        let unit = [o.div(d[0], l), o.div(d[1], l)];
        let rgb = mat(o, &bt709_to_2020, c);
        let mut over = rgb;
        for i in 0..3 {
            let w = o.imm((1.0 / white_rgb[i]) as f32);
            over[i] = o.mul(rgb[i], w);
        }
        let low = min3(o, over);
        let low = o.div(low, safe);
        let p = o.sub(one, low);
        let p = saturate(o, p);
        (safe, o.and(lit, coloured), unit, p)
    };
    let (t, has_hue, unit, purity) = place(o, ext);
    let (_, _, sdr_unit, sdr_purity) = place(o, sdr);
    // (how much of a hue the SDR picture has: a grey's is noise)
    let high = max3(o, sdr);
    let low = min3(o, sdr);
    let some = o.gt(high, zero);
    let divisor = o.select(some, high, one);
    let chroma = o.sub(high, low);
    let chroma = o.div(chroma, divisor);
    let from = o.imm(-HUE_GATE[0] as f32);
    let over = o.imm((1.0 / (HUE_GATE[1] - HUE_GATE[0])) as f32);
    let g = o.add(chroma, from);
    let g = o.mul(g, over);
    let g = saturate(o, g);
    let gg = o.mul(g, g);
    let two = o.imm(-2.0);
    let three = o.imm(3.0);
    let s = o.fma(g, two, three);
    let g = o.mul(gg, s);
    let share = o.imm(HUE as f32);
    let share = o.mul(g, share);
    let d = [mix(o, unit[0], sdr_unit[0], share), mix(o, unit[1], sdr_unit[1], share)];
    let share = o.imm(PURITY as f32);
    let purity = mix(o, purity, sdr_purity, share);
    // (the ray's step in BT.2020, and how much of it reaches the edge: the most a channel loses against white's)
    let mut ray = ext;
    let mut loss = ext;
    for i in 0..3 {
        let a = o.imm(step[i][0] as f32);
        let b = o.imm(step[i][1] as f32);
        let v = o.mul(a, d[0]);
        ray[i] = o.fma(b, d[1], v);
        let w = o.imm((-1.0 / white_rgb[i]) as f32);
        loss[i] = o.mul(ray[i], w);
    }
    let edge = max3(o, loss);
    let least = o.imm(1e-6);
    let edge = o.max(edge, least);
    let along = o.div(purity, edge);
    let mut moved = ext;
    for i in 0..3 {
        let w = o.imm(white_rgb[i] as f32);
        let v = o.fma(ray[i], along, w);
        let v = o.max(v, zero);
        moved[i] = o.mul(v, t);
    }
    let moved = mat(o, &bt2020_to_709, moved);
    let mut c = ext;
    for i in 0..3 {
        c[i] = o.select(has_hue, moved[i], ext[i]);
    }

    // 3. The game's saturation grade, its colour brought under 1 (the largest channel, Neutwo) and back
    let size = c.map(|v| o.abs(v));
    let m = max3(o, size);
    let mm = o.fma(m, m, one);
    let back = o.sqrt(mm);
    let small = c.map(|v| o.div(v, back));
    let two_thirds = o.imm(2.0 / 3.0);
    let sum = o.add(small[0], small[1]);
    let sum = o.add(sum, small[2]);
    let minus = o.imm(-1.0);
    let tri = o.fma(sum, two_thirds, minus);
    let tri = o.mul(tri, tri);
    let tri = o.sub(one, tri);
    let amount = o.fma(tri, grade[1], grade[0]);
    let high = max3(o, small);
    for i in 0..3 {
        let d = o.sub(small[i], high);
        let v = o.fma(d, amount, high);
        let v = o.mul(v, back);
        c[i] = o.max(v, zero);
    }

    // 4. Into the peak, each BT.2020 channel (Neutwo: P x / sqrt(x x + P P)). The peak first through the inverse of step 5
    let peak = o.max(peak, one);
    let e = pow(o, peak, 1.0 / 2.2);
    let e = {
        let a = o.imm((1.0 / 1.055) as f32);
        let b = o.imm((0.055 / 1.055) as f32);
        o.fma(e, a, b)
    };
    let p = pow(o, e, 2.4);
    let pp = o.mul(p, p);
    let c = mat(o, &bt709_to_2020, c);
    let c = c.map(|v| {
        let v = o.max(v, zero);
        let d = o.fma(v, v, pp);
        let d = o.sqrt(d);
        let n = o.mul(v, p);
        o.div(n, d)
    });
    let c = mat(o, &bt2020_to_709, c);

    // 5. sRGB's curve for a pure 2.2 one
    let c = c.map(|v| {
        let v = o.max(v, zero);
        let l = pow(o, v, 1.0 / 2.4);
        let a = o.imm(1.055);
        let b = o.imm(-0.055);
        let l = o.fma(l, a, b);
        let k = o.imm(12.92);
        let s = o.mul(v, k);
        let edge = o.imm(0.003_130_8);
        let above = o.gt(v, edge);
        let e = o.select(above, l, s);
        pow(o, e, 2.2)
    });
    // (and under the peak as a whole)
    let wide = mat(o, &bt709_to_2020, c);
    let high = max3(o, wide);
    let high = o.max(high, peak);
    let scale = o.div(peak, high);
    c.map(|v| o.mul(v, scale))
}

/// [`tone_map`] as a curve's operations. `lift`: the display's peak over the one the game draws for
/// ([`game_peak`]), times the peak it gives its program.
#[must_use]
pub fn curve(lift: f32) -> Vec<CurveOp> {
    let mut b = CurveBuilder::new();
    let (scene, _, _) = b.inputs();
    let grade = WORD_GRADE.map(|w| b.word(w));
    let told = b.word(WORD_PEAK);
    let lift = b.imm(lift);
    let peak = b.mul(told, lift);
    let out = tone_map(&mut b, scene, grade, peak);
    b.finish(out)
}

/// The peak the game draws for, in nits, told `peak_nits` and `paper_white`.
#[must_use]
pub fn game_peak(peak_nits: i64, paper_white: i64) -> f64 {
    let limit = GAME_PEAK_LIMIT.min(GAME_RANGE_LIMIT * paper_white.max(1) as f64);
    limit.min(peak_nits.max(1) as f64)
}

/// The tone map's patch, for a display's peak and the paper white in nits.
#[must_use]
pub fn tone_map_patch(peak_nits: i64, paper_white: i64) -> CurvePatch {
    CurvePatch {
        shape: CurveShape::Exponential,
        find: vec![EXPONENT, CHANNEL_WEIGHTS[0], CHANNEL_WEIGHTS[1], CHANNEL_WEIGHTS[2], BLOOM_LIMIT],
        weights: CHANNEL_WEIGHTS,
        ops: curve((peak_nits.max(1) as f64 / game_peak(peak_nits, paper_white)) as f32),
    }
}

/// The game's sharpening scaler (AMD's CAS) works on its picture times 1 over this and limits what it writes to this: 3.5,
/// the game's 700 nits over a paper white of 200, or 4 in the program that also encodes the window's PQ. Highlights past
/// it would be cut flat.
pub const SCALER_RANGE: [f32; 2] = [3.5, 4.0];
/// CAS's fast reciprocal's constant, an integer, as the float of the same bits: with the range it tells the scaler.
pub const CAS_RECIPROCAL: u32 = 0x7ef0_7ebb;

/// The scaler's patch for `range` (one of [`SCALER_RANGE`]): what it writes is limited to the display's peak in place of the
/// range. Its sharpening is left alone: it weighs a pixel by the room under 1 around it, which is none past the range, so
/// it takes the plain filter there.
#[must_use]
pub fn scaler_patch(range: f32, peak_nits: i64, paper_white: i64) -> CurvePatch {
    let mut b = CurveBuilder::new();
    let (x, _, _) = b.inputs();
    let zero = b.imm(0.0);
    let top = b.imm(peak_nits.max(1) as f32 / paper_white.max(1) as f32 / range);
    let v = b.max(x[0], zero);
    let v = b.min(v, top);
    let ops = b.finish([v; 3]);
    CurvePatch {
        shape: CurveShape::Limit,
        find: vec![range, 1.0 / range, f32::from_bits(CAS_RECIPROCAL)],
        weights: CHANNEL_WEIGHTS,
        ops,
    }
}

/// Every patch of the RenoDX choice, for the peak and the paper white in nits.
#[must_use]
pub fn patches(peak_nits: i64, paper_white: i64) -> Vec<CurvePatch> {
    let mut v = vec![tone_map_patch(peak_nits, paper_white)];
    v.extend(SCALER_RANGE.map(|r| scaler_patch(r, peak_nits, paper_white)));
    v
}
