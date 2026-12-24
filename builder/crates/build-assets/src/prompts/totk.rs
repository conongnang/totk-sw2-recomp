//! Tears of the Kingdom's button prompts: where the game keeps its button icons, and what `host/prompts_totk.c` writes
//! over them for a controller's face and the player's controls.
//!
//! The game draws a button in three ways:
//!
//! - **text in the button font**, `scft/External.bfotf` (the same in each `Font/Font*.bfarc.zs`): every guide of the
//!   menus and the HUD, and the icons inside a text. Its code points are Ocarina of Time's ([`super::faces::SWITCH`]),
//!   so the font with every face's icons is made as that game's ([`super::glyphs`]), but for the icons' size: each
//!   keeps the advance of the game's own ([`Fit::Cell`]);
//! - **images**, `Nt_KeyTex*` of the Common layout archive's `timg/__Combined.bntx`: the action prompt (`DoCommand_00`)
//!   shows its button with one. Each is a white key with its letter cut out, 108x108, one byte a pixel;
//! - **letters**, the diamond of A B X Y round that button: text of one character in the game's text font, from
//!   `LayoutMsg/DoCommand_00.msbt` of each language's archive (`Mals/`) and the layout's own panes behind it.
//!
//! Outputs, in the game folder's `prompts/`: `External.bfotf`, and `totk.bin` ([`Plan::bytes`]): the images of every
//! face's buttons, the faces' letters, and where each goes in the game's files, with what the game has there now. The
//! host writes only over that, so a file of another version keeps the game's icons.
//!
//! The image names, the letters' panes and how the diamond goes to another side ([`diamond`]) are TotK
//! Recomp's `tools/make_romfs_patches.py` and `tools/button_icons.py` (MIT, Copyright (c) 2026 Valiantsin Dzerakh; the
//! latter adapted from MacNativeGames, MIT, Copyright (c) 2026 MacNativeGames contributors), written again in Rust; the
//! licence's text is the repository's `LICENSE-MIT`.

use super::faces::PADS;
use super::glyphs::{self, Fit, PAD_BASE};
use super::{Made, Options, Sources, keys, unwrap, wrap};
use crate::cache::Cache;
use crate::font::outline::Outline;
use crate::raster::Image;
use crate::romfs::Romfs;
use crate::sarc;
use crate::texture::{self, Texture};
use crate::zs::{self, Dictionaries};
use build_core::key::Key;
use build_core::report::Reporter;
use build_core::{Error, Result, fsx};
use std::collections::{BTreeMap, HashMap};
use std::path::Path;

/// The recipe's version ([`crate::cache`]).
const RECIPE: &str = "prompts totk 4";
/// The button font in a font archive.
const FONT: &str = "scft/External.bfotf";
/// The text font whose letters the keys' words and the diamond take.
const LABEL: &str = "scft/ninP_RodinNTLG-B_DH_003_subset.bfotf";
/// The font archive that has it (the regional ones have other text fonts).
const LABEL_ARCHIVE: &str = "Font/Font.Nin_Ounce_NVN2.bfarc.zs";
/// The Common archive's textures.
const TEXTURES: &str = "timg/__Combined.bntx";
/// The action prompt's layout and its messages.
const LAYOUT: &str = "blyt/DoCommand_00.bflyt";
const MESSAGES: &str = "LayoutMsg/DoCommand_00.msbt";
/// R8_UNORM, the images' format.
const R8: u32 = 0x201;
/// How far an icon keeps from its image's edges, in pixels (as the game's).
const MARGIN: f64 = 4.0;
/// What an image shows besides a Switch button (`HOS_SW_*`): the left stick tilted up, the left stick.
const STICK_UP: u32 = 0x100;
const STICK: u32 = 0x101;
/// The image of each button (its name without the `^` suffix) and what it shows.
const IMAGES: [(&str, u32); 8] = [
    ("Nt_KeyTexA_00", 0),
    ("Nt_KeyTexB_00", 1),
    ("Nt_KeyTexX_00", 2),
    ("Nt_KeyTexY_00", 3),
    ("Nt_KeyTexL_00", 6),
    ("Nt_KeyTexZL_00", 8),
    ("Nt_KeyTexLSt_00", STICK_UP),
    ("Nt_KeyTexLSt_01", STICK),
];
/// No image, or no letter: the game's stays.
const NONE: u16 = 0xFFFF;

fn bad(what: &str, detail: impl Into<String>) -> Error {
    Error::format(what, detail)
}

fn u16_at(b: &[u8], at: usize) -> Option<usize> {
    Some(usize::from(u16::from_le_bytes(b.get(at..at.checked_add(2)?)?.try_into().ok()?)))
}

fn u32_at(b: &[u8], at: usize) -> Option<usize> {
    Some(u32::from_le_bytes(b.get(at..at.checked_add(4)?)?.try_into().ok()?) as usize)
}

/// FNV-1a 64, as `host/prompts_totk.c` hashes what it finds.
fn fnv(b: &[u8]) -> u64 {
    b.iter().fold(0xCBF2_9CE4_8422_2325, |h, &c| (h ^ u64::from(c)).wrapping_mul(0x100_0000_01B3))
}

/// The files the prompts change.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Files {
    /// The font archives (`Font/Font*.Nin_Ounce_NVN2.bfarc.zs`).
    pub fonts: Vec<String>,
    /// The Common layout archive.
    pub common: String,
    /// Each language's messages, the newest version of each.
    pub messages: Vec<String>,
}

/// A name's version: the number in `<head>.Product.<n>.<tail>`.
fn version<'a>(name: &'a str, tail: &str) -> Option<(&'a str, u32)> {
    let (head, rest) = name.split_once(".Product.")?;
    Some((head, rest.strip_suffix(tail)?.parse().ok()?))
}

impl Files {
    /// The game's among `names`; `None` when they are not TotK's.
    pub fn find(names: &[String]) -> Option<Files> {
        let fonts: Vec<String> = names
            .iter()
            .filter(|n| n.starts_with("Font/Font") && n.ends_with(".Nin_Ounce_NVN2.bfarc.zs"))
            .cloned()
            .collect();
        let common = names
            .iter()
            .filter_map(|n| {
                let (head, v) = version(n, ".Nin_Ounce_NVN2.blarc.zs")?;
                (head == "UI/LayoutArchive/Common").then_some((v, n))
            })
            .max()?
            .1
            .clone();
        let mut newest: BTreeMap<&str, (u32, &String)> = BTreeMap::new();
        for n in names.iter().filter(|n| n.starts_with("Mals/")) {
            if let Some((language, v)) = version(n, ".sarc.zs") {
                let e = newest.entry(language).or_insert((v, n));
                *e = (*e).max((v, n));
            }
        }
        let messages: Vec<String> = newest.into_values().map(|(_, n)| n.clone()).collect();
        fonts.iter().any(|f| f == LABEL_ARCHIVE).then_some(Files { fonts, common, messages })
    }
}

// ---- the game's files read ----

/// A pane of a layout: its section's start and its kind (`txt1`, `pic1`...).
#[derive(Clone, Copy, Debug)]
struct Pane {
    at: usize,
    kind: [u8; 4],
}

/// A layout's panes by name, its materials' starts and its textures' names; places are in the whole archive.
struct Layout {
    panes: BTreeMap<String, Pane>,
    materials: Vec<usize>,
    textures: Vec<String>,
}

fn text(b: &[u8]) -> String {
    String::from_utf8_lossy(b.split(|&c| c == 0).next().unwrap_or_default()).into_owned()
}

/// The BFLYT at `lo..hi` of `d`.
fn layout(d: &[u8], lo: usize, hi: usize) -> Result<Layout> {
    let e = || bad(LAYOUT, "not a layout this reads");
    let b = d.get(lo..hi).ok_or_else(e)?;
    if !b.starts_with(b"FLYT") {
        return Err(e());
    }
    let (mut at, count) = (u16_at(b, 6).ok_or_else(e)?, u16_at(b, 0x10).ok_or_else(e)?);
    let mut out = Layout { panes: BTreeMap::new(), materials: Vec::new(), textures: Vec::new() };
    for _ in 0..count {
        let size = u32_at(b, at + 4).filter(|&s| s >= 8).ok_or_else(e)?;
        let section = b.get(at..at.checked_add(size).ok_or_else(e)?).ok_or_else(e)?;
        let kind: [u8; 4] = section[..4].try_into().expect("4 bytes");
        match &kind {
            b"pan1" | b"pic1" | b"txt1" | b"wnd1" | b"bnd1" | b"prt1" | b"ali1" | b"scr1" | b"cpt1" => {
                let name = text(section.get(12..36).ok_or_else(e)?);
                if section.len() < 0x54 {
                    return Err(e());
                }
                out.panes.insert(name, Pane { at: lo + at, kind });
            }
            b"txl1" | b"mat1" => {
                for i in 0..u16_at(section, 8).ok_or_else(e)? {
                    let o = u32_at(section, 12 + 4 * i).ok_or_else(e)?;
                    if &kind == b"mat1" {
                        // (its first texture's index is read and written at + 0x2C)
                        section.get(o..o.checked_add(0x2E).ok_or_else(e)?).ok_or_else(e)?;
                        out.materials.push(lo + at + o);
                    } else {
                        out.textures.push(text(section.get(12 + o..).ok_or_else(e)?));
                    }
                }
            }
            _ => {}
        }
        at += size;
    }
    Ok(out)
}

/// The Switch button (0..3: A B X Y) of a letter's pane or message, `T_<letter>_<number>`.
fn letter_of(name: &str) -> Option<u32> {
    let (letter, n) = name.strip_prefix("T_")?.split_once('_')?;
    (!n.is_empty() && n.bytes().all(|c| c.is_ascii_digit())).then_some(())?;
    ["A", "B", "X", "Y"].iter().position(|l| *l == letter).map(|b| b as u32)
}

/// Where each letter of the diamond is in a layout's text panes: (its place, the Switch button).
fn pane_letters(d: &[u8], l: &Layout) -> Vec<(u32, u32)> {
    let mut out = Vec::new();
    for (name, p) in &l.panes {
        let Some(b) = letter_of(name).filter(|_| &p.kind == b"txt1") else { continue };
        let size = u32_at(d, p.at + 4).unwrap_or(0);
        // (the text's place in the section, after the pane's base, its lengths and its font's number)
        let Some(o) = u32_at(d, p.at + 0x64).filter(|&o| o >= 0x54 && o + 4 <= size) else { continue };
        if u16_at(d, p.at + o) == Some(usize::from(b"ABXY"[b as usize])) && u16_at(d, p.at + o + 2) == Some(0) {
            out.push(((p.at + o) as u32, b));
        }
    }
    out
}

/// Where each letter of the diamond is in the UTF-16 MSBT at `lo..hi` of `d`: (its place, the Switch button).
fn message_letters(d: &[u8], lo: usize, hi: usize) -> Result<Vec<(u32, u32)>> {
    let e = || bad(MESSAGES, "not messages this reads");
    let b = d.get(lo..hi).ok_or_else(e)?;
    if !b.starts_with(b"MsgStdBn") || b.get(0x0C) != Some(&1) {
        return Err(e());
    }
    let (mut at, mut labels_at, mut texts) = (0x20usize, None, None);
    for _ in 0..u16_at(b, 0x0E).ok_or_else(e)? {
        let size = u32_at(b, at + 4).ok_or_else(e)?;
        let body = at + 16;
        let end = body.checked_add(size).filter(|&x| x <= b.len()).ok_or_else(e)?;
        match &b[at..at + 4] {
            b"LBL1" => labels_at = Some(&b[body..end]),
            b"TXT2" => texts = Some((body, &b[body..end])),
            _ => {}
        }
        at = end.next_multiple_of(16);
    }
    let (labels, (texts_at, texts)) = (labels_at.ok_or_else(e)?, texts.ok_or_else(e)?);
    let count = u32_at(texts, 0).ok_or_else(e)?;
    let mut out = Vec::new();
    for g in 0..u32_at(labels, 0).ok_or_else(e)? {
        let n = u32_at(labels, 4 + 8 * g).ok_or_else(e)?;
        let mut p = u32_at(labels, 8 + 8 * g).ok_or_else(e)?;
        for _ in 0..n {
            let len = usize::from(*labels.get(p).ok_or_else(e)?);
            let name = labels.get(p + 1..p + 1 + len).ok_or_else(e)?;
            let index = u32_at(labels, p + 1 + len).ok_or_else(e)?;
            p += 5 + len;
            let Some(button) = letter_of(&String::from_utf8_lossy(name)) else { continue };
            if index >= count {
                return Err(e());
            }
            let o = u32_at(texts, 4 + 4 * index).ok_or_else(e)?;
            if u16_at(texts, o) == Some(usize::from(b"ABXY"[button as usize])) && u16_at(texts, o + 2) == Some(0) {
                out.push(((lo + texts_at + o) as u32, button));
            }
        }
    }
    out.sort_unstable();
    Ok(out)
}

/// A byte of the Common archive to change: its place, the game's byte, the new one, and for which button (0 A, 1 B, 2 X,
/// 3 Y) at which side of the diamond (0 right, 1 bottom, 2 top, 3 left: the side of A, B, X and Y on a Switch).
type Move = (u32, u8, u8, u8, u8);

/// The bytes that put each button of the action prompt's diamond on another side than a Switch's, one set for each button
/// and side: the host takes those of the sides the player's controls have the four on, in any order of them.
///
/// The layout has one diamond per button the prompt can name, each with its button and bar (`N_Btn<K>_00`), the three
/// other letters (`T_<letter>_<n>`) and a base image (`P_Base<K>_00`) that lights the button's side. So a button's pieces take
/// the place and look of those of the button that has the side on a Switch. The bar and its text reach to the right, those on
/// the left side to the left: a button that goes to the left side, or leaves it, takes them from there too. A pane has its
/// origin at + 0x09, its translation at + 0x2C, its rotation at + 0x38 and its scale at + 0x44; a text pane its text's place
/// at + 0x5C; a picture its material's number at + 0x64, and a material its first texture's at + 0x2C.
fn diamond(d: &[u8], l: &Layout) -> Result<Vec<Move>> {
    const NAMES: [char; 4] = ['A', 'B', 'X', 'Y'];
    const LEFT: usize = 3;
    /// The letters' places by side.
    const PLACES: [(f32, f32); 4] = [(39.0, 1.0), (2.0, -39.0), (1.0, 39.0), (-38.0, 0.0)];
    /// A's further panes: like `N_BtnA_00`; and those of its bar, each with the one of the others it is like.
    const A_BUTTONS: [&str; 2] = ["N_BtnA_01", "N_CompanionBtnA_00"];
    const A_BAR: [(&str, &str); 5] = [
        ("P_CaptureA_04", "P_Capture?_00"),
        ("P_CaptureA_08", "P_Capture?_00"),
        ("W_BaseA_01", "W_Base?_00"),
        ("T_GuideA_01", "T_Guide?_00"),
        ("T_GuideA_TW_00", "T_Guide?_TW"),
    ];
    let pane = |name: &str| -> Result<Pane> {
        l.panes.get(name).copied().ok_or_else(|| bad(LAYOUT, format!("no pane {name}")))
    };
    let copy = |at: usize, n: usize| d.get(at..at + n).ok_or_else(|| bad(LAYOUT, "cut short"));
    let float = |at: usize| u32_at(d, at).map(|v| f32::from_bits(v as u32)).ok_or_else(|| bad(LAYOUT, "cut short"));
    // (a base image's place in the archive for its texture's number)
    let texture = |p: Pane| -> Result<usize> {
        let i = u16_at(d, p.at + 0x64).filter(|_| &p.kind == b"pic1");
        let m = i
            .and_then(|i| l.materials.get(i).copied())
            .ok_or_else(|| bad(LAYOUT, "a base image without its material"))?;
        let name = u16_at(d, m + 0x2C).and_then(|i| l.textures.get(i));
        if !name.is_some_and(|t| t.starts_with("Nt_KeyBtnSubBase")) {
            return Err(bad(LAYOUT, "a base image does not show the image known"));
        }
        Ok(m + 0x2C)
    };
    let mut out: Vec<Move> = Vec::new();
    let mut owner: BTreeMap<usize, usize> = BTreeMap::new();
    for (button, k) in NAMES.into_iter().enumerate() {
        for (side, like) in NAMES.into_iter().enumerate().filter(|&(side, _)| side != button) {
            let mut new: BTreeMap<usize, u8> = BTreeMap::new();
            let mut put = |at: usize, bytes: &[u8]| new.extend(bytes.iter().enumerate().map(|(i, b)| (at + i, *b)));
            for (_, p) in l.panes.iter().filter(|(name, _)| letter_of(name) == Some(button as u32)) {
                put(p.at + 0x2C, &PLACES[side].0.to_le_bytes());
                put(p.at + 0x30, &PLACES[side].1.to_le_bytes());
            }
            let mut moves = vec![(format!("N_Btn{k}_00"), format!("N_Btn{like}_00"))];
            moves.extend((1..4).map(|n| (format!("P_Capture{k}_{n:02}"), format!("P_Capture{like}_{n:02}"))));
            if k == 'A' {
                moves.extend(A_BUTTONS.map(|n| (n.to_string(), format!("N_Btn{like}_00"))));
                // (its hold flashes move as its repeated press's do)
                let (from, to) = (pane("P_CaptureA_01")?.at, pane(&format!("P_Capture{like}_01"))?.at);
                let hold = pane("N_LoopA_03")?.at;
                for o in [0x2C, 0x30] {
                    put(hold + o, &(float(hold + o)? + float(to + o)? - float(from + o)?).to_le_bytes());
                }
            }
            for (name, like) in &moves {
                put(pane(name)?.at + 0x2C, copy(pane(like)?.at + 0x2C, 8)?);
            }
            // the side its bar reaches to: the flashes, the bar and the text
            if (button == LEFT) != (side == LEFT) {
                let like = if side == LEFT { 'Y' } else { 'X' };
                let mut bar: Vec<(String, String)> =
                    ["P_Capture?_00", "P_CaptureKey?_00", "W_Base?_00", "T_Guide?_00", "T_Guide?_TW"]
                        .map(|n| (n.replace('?', &k.to_string()), n.replace('?', &like.to_string())))
                        .into();
                if k == 'A' {
                    bar.extend(A_BAR.map(|(n, of)| (n.to_string(), of.replace('?', &like.to_string()))));
                }
                for (name, like) in bar {
                    let (mine, theirs) = (pane(&name)?, pane(&like)?);
                    if mine.kind != theirs.kind {
                        return Err(bad(LAYOUT, format!("{name} and {like} are not alike")));
                    }
                    put(mine.at + 0x09, copy(theirs.at + 0x09, 1)?);
                    put(mine.at + 0x2C, copy(theirs.at + 0x2C, 0x20)?);
                    if &mine.kind == b"txt1" {
                        put(mine.at + 0x5C, copy(theirs.at + 0x5C, 1)?);
                    }
                }
            }
            // the base images: the turn, the scale and the texture of the side's
            let theirs = pane(&format!("P_Base{like}_00"))?;
            for name in [format!("P_Base{k}_00"), format!("P_Base{k}_01")].iter().take(if k == 'A' { 2 } else { 1 }) {
                let mine = pane(name)?;
                put(mine.at + 0x38, copy(theirs.at + 0x38, 0x14)?);
                put(texture(mine)?, copy(texture(theirs)?, 2)?);
            }
            for (at, v) in new {
                if *owner.entry(at).or_insert(button) != button {
                    return Err(bad(LAYOUT, "two buttons share a place of the diamond"));
                }
                if d[at] != v {
                    out.push((at as u32, d[at], v, button as u8, side as u8));
                }
            }
        }
    }
    Ok(out)
}

/// A pane of the diamond and what it holds with its button on each side, for the host to move it where the game has the
/// layout loaded (`host/prompts_totk.c`).
#[derive(Clone, Debug, PartialEq)]
struct Follow {
    name: [u8; 24],
    /// Its section's place in the archive.
    at: u32,
    /// The Switch button it belongs to (0 A, 1 B, 2 X, 3 Y).
    button: u8,
    /// 0 a pane, 1 a text pane, 2 a base image (its texture is that of the side's).
    kind: u8,
    /// By side (right, bottom, top, left): its translation, rotation and scale, its origin, its text's place.
    sides: [([f32; 8], u8, u8); 4],
}

/// The panes [`diamond`]'s bytes (`moves`) are in, with their values for each side.
fn follow(d: &[u8], l: &Layout, moves: &[Move]) -> Vec<Follow> {
    let mut out = Vec::new();
    for (name, p) in &l.panes {
        let text = &p.kind == b"txt1";
        let base = name.starts_with("P_Base");
        let inside = |at: u32| (p.at..p.at + if text { 0x5D } else { 0x4C }).contains(&(at as usize));
        // (a base's texture is in its material, not here: its button is its name's)
        let named = || ["A", "B", "X", "Y"].iter().position(|k| base && name[6..].starts_with(k)).map(|b| b as u8);
        let Some(button) = moves.iter().find(|m| inside(m.0)).map(|m| m.3).or_else(named) else { continue };
        let Some(section) = d.get(p.at..p.at + if text { 0x5D } else { 0x4C }) else { continue };
        let sides = std::array::from_fn(|side| {
            let mut b = section.to_vec();
            for m in moves.iter().filter(|m| inside(m.0) && (m.3, usize::from(m.4)) == (button, side)) {
                b[m.0 as usize - p.at] = m.2;
            }
            let float = |i: usize| f32::from_le_bytes(b[0x2C + 4 * i..][..4].try_into().expect("4 bytes"));
            (std::array::from_fn(float), b[9], if text { b[0x5C] } else { 0 })
        });
        out.push(Follow {
            name: section[12..36].try_into().expect("24 bytes"),
            at: p.at as u32,
            button,
            kind: if text { 1 } else { 2 * u8::from(base) },
            sides,
        });
    }
    out
}

/// An image's bytes in its block-linear layout, with how it is laid out: the Tegra X1's GOBs (the archive says
/// platform `NX`, on the Switch 2 too).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
struct Shape {
    width: usize,
    height: usize,
    gobs: usize,
}

impl Shape {
    fn pitch(self) -> usize {
        self.width.div_ceil(64)
    }

    fn bytes(self) -> usize {
        self.pitch() * 512 * self.gobs * self.height.div_ceil(8 * self.gobs)
    }

    fn at(self, x: usize, y: usize) -> usize {
        (y / (8 * self.gobs)) * 512 * self.gobs * self.pitch()
            + (x / 64) * 512 * self.gobs
            + (y % (8 * self.gobs) / 8) * 512
            + ((x % 64 / 32) << 8 | (y % 8 / 2) << 6 | (x % 32 / 16) << 5 | (y % 2) << 4 | (x % 16))
    }

    fn tiled(self, im: &Image) -> Vec<u8> {
        let mut out = vec![0; self.bytes()];
        for y in 0..self.height {
            for x in 0..self.width {
                out[self.at(x, y)] = im.at(x, y);
            }
        }
        out
    }

    fn picture(self, data: &[u8]) -> Image {
        let mut im = Image::grey(self.width, self.height);
        for y in 0..self.height {
            for x in 0..self.width {
                im.px_mut(x, y)[0] = data[self.at(x, y)];
            }
        }
        im
    }
}

/// An image to write over: where it is in the Common archive, the game's bytes' hash, and what it shows.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
struct Target {
    at: u32,
    hash: u64,
    shows: u32,
}

/// The buttons' images in the BNTX at `lo..hi` of `d`.
fn targets(d: &[u8], lo: usize, hi: usize) -> Result<(Vec<Target>, Shape)> {
    let b = d.get(lo..hi).ok_or_else(|| bad(TEXTURES, "past the archive's end"))?;
    if b.get(0x20..0x24) != Some(b"NX  ") {
        return Err(bad(TEXTURES, "not laid out as the game's"));
    }
    // (a name's suffix is its kind: `^d` for these)
    let known: HashMap<String, Texture> = texture::bntx_textures(b)?
        .into_iter()
        .filter(|(_, t)| t.format == R8)
        .map(|(n, t)| (n.split('^').next().unwrap_or_default().to_string(), t))
        .collect();
    let (mut out, mut shape) = (Vec::new(), None);
    for (name, shows) in IMAGES {
        let t = known.get(name).ok_or_else(|| bad(TEXTURES, format!("no {name}")))?;
        let s = Shape { width: t.width, height: t.height, gobs: t.gobs };
        if t.width != t.height || !(32..=512).contains(&t.width) || *shape.get_or_insert(s) != s {
            return Err(bad(TEXTURES, format!("{name} is not of the size known")));
        }
        let bytes = t.data.checked_add(s.bytes()).and_then(|end| b.get(t.data..end));
        let bytes = bytes.ok_or_else(|| bad(TEXTURES, format!("{name} is past its end")))?;
        out.push(Target { at: (lo + t.data) as u32, hash: fnv(bytes), shows });
    }
    Ok((out, shape.expect("eight images")))
}

// ---- what is drawn ----

/// `o` as a mask of `size` x `size` pixels, white, as large as fits.
fn mask(o: &Outline, size: usize) -> Option<Image> {
    let (x0, y0, x1, y1) = o.bounds()?;
    let inner = size as f64 - 2.0 * MARGIN;
    let s = (inner / (x1 - x0)).min(inner / (y1 - y0));
    if !s.is_finite() || s <= 0.0 {
        return None;
    }
    let half = size as f64 / s / 2.0;
    let draw = |o: &Outline| o.rasterize(s, (x0 + x1) / 2.0 - half, (y0 + y1) / 2.0 + half, size, size);
    let im = draw(o);
    // (the coverage is signed: contours that turn the other way give none)
    if im.data.iter().any(|&v| v > 127) {
        return Some(im);
    }
    let turned = Outline { contours: o.contours.iter().map(|c| c.reversed()).collect() };
    Some(draw(&turned)).filter(|im| im.data.iter().any(|&v| v > 127))
}

/// The one character that names a pad input in the diamond, by the face.
fn pad_letter(face: &str, pad: usize) -> Option<char> {
    let own = match face {
        "switch" | "keyboard" => ['B', 'A', 'Y', 'X'],
        "ps4" | "ps5" => ['\u{D7}', '\u{25CB}', '\u{25A1}', '\u{25B3}'],
        _ => ['A', 'B', 'X', 'Y'],
    };
    Some(match PADS[pad] {
        "back" => '-',
        "start" => '+',
        "guide" => return None,
        "lstick" | "lshoulder" | "ltrigger" => 'L',
        "rstick" | "rshoulder" | "rtrigger" => 'R',
        "up" => '\u{2191}',
        "down" => '\u{2193}',
        "left" => '\u{2190}',
        "right" => '\u{2192}',
        _ => own[pad],
    })
}

/// The one character that names a key there: its letter or sign, an arrow for Shift, a bar for Space, L and R for the
/// mouse's buttons, else its name's first letter.
fn key_letter(code: u32) -> Option<char> {
    Some(match code {
        0x01 => 'L',
        0x02 => 'R',
        0x04 => 'M',
        0x10 | 0xA0 | 0xA1 => '\u{2191}',
        0x20 => '\u{25AC}',
        0x25 => '\u{2190}',
        0x26 => '\u{2191}',
        0x27 => '\u{2192}',
        0x28 => '\u{2193}',
        0x30..=0x39 | 0x41..=0x5A => char::from_u32(code)?,
        0x60..=0x69 => char::from_u32(code - 0x30)?,
        0x6A => '*',
        0x6B => '+',
        0x6D | 0xBD => '-',
        0x6E | 0xBE => '.',
        0x6F | 0xBF => '/',
        0xBA => ';',
        0xBB => '=',
        0xBC => ',',
        0xC0 => '`',
        0xDB => '[',
        0xDC => '\\',
        0xDD => ']',
        0xDE => '\'',
        _ => {
            keys::label(code).or_else(|| keys::key(code))?.trim_start_matches('/').chars().next()?.to_ascii_uppercase()
        }
    })
}

/// A font archive and the button font in it.
#[derive(Clone, Debug, PartialEq, Eq)]
struct FontPlace {
    rel: String,
    size: u32,
    node: u32,
    at: u32,
    len: u32,
    hash: u64,
}

/// A message archive and its letters.
#[derive(Clone, Debug, PartialEq, Eq)]
struct Messages {
    rel: String,
    size: u32,
    letters: Vec<(u32, u32)>,
}

/// What the host writes, and where.
#[derive(Debug)]
struct Plan {
    /// Each face's image and letter for each pad input.
    images: Vec<[u16; PADS.len()]>,
    letters: Vec<[u16; PADS.len()]>,
    /// Each key's.
    key_images: [u16; 256],
    key_letters: [u16; 256],
    /// The movement keys' image (W A S D), for the stick.
    move_image: u16,
    common: String,
    common_size: u32,
    targets: Vec<Target>,
    common_letters: Vec<(u32, u32)>,
    diamond: Vec<Move>,
    messages: Vec<Messages>,
    fonts: Vec<FontPlace>,
    /// The game's own picture of each target, among the pictures.
    own: Vec<u32>,
    /// The action prompt's layout in the Common archive (its place, its length) and its panes to follow.
    layout: (u32, u32),
    follow: Vec<Follow>,
    shape: Shape,
    pictures: Vec<Vec<u8>>,
}

impl Plan {
    /// `totk.bin`, little-endian: `HPTK`, u32 version (4), the file's size, the faces, the pad inputs; each face's image
    /// numbers then its letters (u16 a pad input, 0xffff none), the keys' images then letters (256 each), the
    /// movement's image and a zero (u16); the Common archive's name, its size unpacked; its images (u32 count; each:
    /// place, what it shows, u64 hash), letters (count; place, button) and diamond (count; place, then the byte there,
    /// the new one, the button and the side of [`Move`]); the message archives (count; each: name, size, letters);
    /// the font archives (count; each: name, size, its record's place in the file table, the font's place and length,
    /// u64 hash); what the host changes where the game has it loaded: the picture of each image as the game has it (u32
    /// each), the layout's place and length, its panes (count; each a [`Follow`]: 24 bytes of name, u32 place, the
    /// button, the kind, two zeros, then for each side eight floats, the origin, the text's place, two zeros); then u32
    /// pictures, each one's bytes, and the pictures. A name is a u32 length and its bytes, padded to 4.
    fn bytes(&self) -> Vec<u8> {
        fn w(out: &mut Vec<u8>, v: u32) {
            out.extend_from_slice(&v.to_le_bytes());
        }
        fn name(out: &mut Vec<u8>, s: &str) {
            w(out, s.len() as u32);
            out.extend_from_slice(s.as_bytes());
            out.resize(out.len().next_multiple_of(4), 0);
        }
        fn letters(out: &mut Vec<u8>, l: &[(u32, u32)]) {
            w(out, l.len() as u32);
            for &(at, button) in l {
                w(out, at);
                w(out, button);
            }
        }
        let mut out = b"HPTK".to_vec();
        for v in [4, 0, self.images.len() as u32, PADS.len() as u32] {
            w(&mut out, v);
        }
        let mut halves: Vec<u16> = Vec::new();
        self.images.iter().for_each(|i| halves.extend(i));
        self.letters.iter().for_each(|i| halves.extend(i));
        halves.extend(self.key_images);
        halves.extend(self.key_letters);
        halves.extend([self.move_image, 0]);
        halves.iter().for_each(|h| out.extend_from_slice(&h.to_le_bytes()));
        name(&mut out, &self.common);
        w(&mut out, self.common_size);
        w(&mut out, self.targets.len() as u32);
        for t in &self.targets {
            w(&mut out, t.at);
            w(&mut out, t.shows);
            out.extend_from_slice(&t.hash.to_le_bytes());
        }
        letters(&mut out, &self.common_letters);
        w(&mut out, self.diamond.len() as u32);
        for &(at, was, new, button, side) in &self.diamond {
            w(&mut out, at);
            out.extend_from_slice(&[was, new, button, side]);
        }
        w(&mut out, self.messages.len() as u32);
        for m in &self.messages {
            name(&mut out, &m.rel);
            w(&mut out, m.size);
            letters(&mut out, &m.letters);
        }
        w(&mut out, self.fonts.len() as u32);
        for f in &self.fonts {
            name(&mut out, &f.rel);
            for v in [f.size, f.node, f.at, f.len] {
                w(&mut out, v);
            }
            out.extend_from_slice(&f.hash.to_le_bytes());
        }
        self.own.iter().for_each(|&p| w(&mut out, p));
        for v in [self.layout.0, self.layout.1, self.follow.len() as u32] {
            w(&mut out, v);
        }
        for f in &self.follow {
            out.extend_from_slice(&f.name);
            w(&mut out, f.at);
            out.extend_from_slice(&[f.button, f.kind, 0, 0]);
            for (floats, origin, text) in &f.sides {
                floats.iter().for_each(|v| out.extend_from_slice(&v.to_le_bytes()));
                out.extend_from_slice(&[*origin, *text, 0, 0]);
            }
        }
        w(&mut out, self.pictures.len() as u32);
        w(&mut out, self.shape.bytes() as u32);
        self.pictures.iter().for_each(|p| out.extend_from_slice(p));
        let n = out.len() as u32;
        out[8..12].copy_from_slice(&n.to_le_bytes());
        out
    }
}

/// The member `name` of the archive `d`: its range.
fn member(d: &[u8], name: &str, what: &str) -> Result<std::ops::Range<usize>> {
    let e = sarc::entries(d, what)?.into_iter().find(|e| e.name.as_deref() == Some(name));
    e.map(|e| e.range).ok_or_else(|| bad(what, format!("no {name}")))
}

/// The button font's place in the font archive `d`.
fn font_place(rel: &str, d: &[u8]) -> Result<FontPlace> {
    let entries = sarc::entries(d, rel)?;
    let i =
        entries.iter().position(|e| e.name.as_deref() == Some(FONT)).ok_or_else(|| bad(rel, format!("no {FONT}")))?;
    if d.get(6..8) != Some(&[0xFF, 0xFE]) {
        return Err(bad(rel, "not little-endian"));
    }
    let r = entries[i].range.clone();
    let node = u16_at(d, 4).ok_or_else(|| bad(rel, "cut short"))? + 12 + 16 * i;
    Ok(FontPlace {
        rel: rel.into(),
        size: d.len() as u32,
        node: node as u32,
        at: r.start as u32,
        len: r.len() as u32,
        hash: fnv(&d[r]),
    })
}

/// The font and the plan, from the game's files (`read` gives one unpacked).
fn build(
    files: &Files,
    read: &dyn Fn(&str) -> Result<Vec<u8>>,
    kenney: &BTreeMap<String, Vec<u8>>,
    names: &[&str],
    report: &Reporter,
) -> Result<(Vec<u8>, Plan)> {
    // (the fonts: each archive's own must be the one the made font is drawn from)
    let first = read(LABEL_ARCHIVE)?;
    let own = first[member(&first, FONT, LABEL_ARCHIVE)?].to_vec();
    let label = unwrap(&first[member(&first, LABEL, LABEL_ARCHIVE)?])?.1;
    let mut fonts = vec![font_place(LABEL_ARCHIVE, &first)?];
    drop(first);
    for rel in files.fonts.iter().filter(|f| *f != LABEL_ARCHIVE) {
        match read(rel).and_then(|d| font_place(rel, &d)) {
            Ok(p) if p.hash == fonts[0].hash && p.len == fonts[0].len => fonts.push(p),
            Ok(_) => report.log(format!("prompts: {rel} has another button font: its icons stay the game's")),
            Err(e) => report.log(format!("prompts: {e}: its icons stay the game's")),
        }
    }
    let (key, game_font) = unwrap(&own)?;
    let made =
        glyphs::faces_font(&glyphs::Fonts { fit: Fit::Cell, game: &game_font, label: Some(&label), kenney }, names)?;
    let font = wrap(key, &made.font);

    // (the Common archive)
    let common = read(&files.common)?;
    let bntx = member(&common, TEXTURES, &files.common)?;
    let (targets, shape) = targets(&common, bntx.start, bntx.end)?;
    let lay_at = member(&common, LAYOUT, &files.common)?;
    let lay = layout(&common, lay_at.start, lay_at.end)?;
    let common_letters = pane_letters(&common, &lay);
    let diamond = diamond(&common, &lay).unwrap_or_else(|e| {
        report.log(format!("prompts: {e}: the action prompt keeps the Switch's places"));
        Vec::new()
    });
    let follow = follow(&common, &lay, &diamond);
    let mut messages = Vec::new();
    for rel in &files.messages {
        let letters = read(rel).and_then(|d| {
            let r = member(&d, MESSAGES, rel)?;
            Ok((d.len() as u32, message_letters(&d, r.start, r.end)?))
        });
        match letters {
            Ok((size, letters)) if !letters.is_empty() => messages.push(Messages { rel: rel.clone(), size, letters }),
            Ok(_) => report.log(format!("prompts: {rel} has no letters for the action prompt")),
            Err(e) => report.log(format!("prompts: {e}: the action prompt keeps its letters in that language")),
        }
    }

    // (the pictures, drawn from the made font's glyphs, so a button looks the same in a text and in an image)
    let face = ttf_parser::Face::parse(&made.font, 0).map_err(|e| bad("the prompts' font", e.to_string()))?;
    let letters_font = ttf_parser::Face::parse(&label, 0).map_err(|e| bad(LABEL, e.to_string()))?;
    let mut pictures: Vec<Vec<u8>> = Vec::new();
    let mut picture = |code: u32| -> u16 {
        let glyph = char::from_u32(code).and_then(|c| face.glyph_index(c));
        let Some(im) = glyph.and_then(|g| mask(&Outline::of(&face, g), shape.width)) else { return NONE };
        let bytes = shape.tiled(&im);
        let i = pictures.iter().position(|p| *p == bytes).unwrap_or_else(|| {
            pictures.push(bytes);
            pictures.len() - 1
        });
        u16::try_from(i).unwrap_or(NONE)
    };
    let letter = |c: Option<char>| c.filter(|c| letters_font.glyph_index(*c).is_some()).map_or(NONE, |c| c as u16);
    let mut images = Vec::new();
    let mut letters = Vec::new();
    for (n, name) in names.iter().enumerate() {
        let base = PAD_BASE + glyphs::FACE_CODES * n as u32;
        images.push(std::array::from_fn(|i| picture(base + i as u32)));
        letters.push(std::array::from_fn(|i| letter(pad_letter(name, i))));
    }
    let mut key_images = [NONE; 256];
    let mut key_letters = [NONE; 256];
    let mut move_image = NONE;
    if names.contains(&"keyboard") {
        for code in 1..256u32 {
            key_images[code as usize] = picture(keys::KEY_BASE + code);
            if key_images[code as usize] != NONE {
                key_letters[code as usize] = letter(key_letter(code));
            }
        }
        let whole = keys::STICKS.iter().position(|s| s.0 == 0xE05E).expect("the left stick");
        move_image = picture(keys::STICK_KEYS + whole as u32);
    }
    let own = targets.iter().map(|t| {
        pictures.push(common[t.at as usize..][..shape.bytes()].to_vec());
        pictures.len() as u32 - 1
    });
    let own = own.collect();
    let plan = Plan {
        own,
        layout: (lay_at.start as u32, lay_at.len() as u32),
        follow,
        images,
        letters,
        key_images,
        key_letters,
        move_image,
        common: files.common.clone(),
        common_size: common.len() as u32,
        targets,
        common_letters,
        diamond,
        messages,
        fonts,
        shape,
        pictures,
    };
    Ok((font, plan))
}

/// The font's icons of each face and the plan's pictures in `dir`, to look at.
fn dump(dir: &Path, font: &[u8], plan: &Plan, names: &[&str]) -> Result<()> {
    let otf = unwrap(font)?.1;
    let face = ttf_parser::Face::parse(&otf, 0).map_err(|e| bad("the prompts' font", e.to_string()))?;
    let sheet = |codes: &[u32], columns: usize| -> Image {
        let (scale, cell, line) = (0.1, 110usize, 84usize);
        let mut im = Image::grey(columns * cell, codes.len().div_ceil(columns) * line);
        for (i, &code) in codes.iter().enumerate() {
            let Some(g) = char::from_u32(code).and_then(|c| face.glyph_index(c)) else { continue };
            let one = Outline::of(&face, g).rasterize(scale, -50.0, 700.0, cell, line);
            im.place(&one, (i % columns * cell) as i64, (i / columns * line) as i64);
            // (its advance: a mark under where the next would start)
            let x = (50.0 + f64::from(face.glyph_hor_advance(g).unwrap_or(0))) * scale;
            im.fill_rect(
                (i % columns * cell) as i64 + x as i64,
                (i / columns * line) as i64 + 72,
                (i % columns * cell) as i64 + x as i64 + 1,
                (i / columns * line) as i64 + 80,
                200,
            );
        }
        im
    };
    let mut codes: Vec<u32> = Vec::new();
    for n in 0..names.len() as u32 {
        codes.extend((0..20).map(|i| {
            let i = if i < PADS.len() as u32 { i } else { i - PADS.len() as u32 + glyphs::STATIC_AT };
            PAD_BASE + glyphs::FACE_CODES * n + i
        }));
    }
    fsx::write_atomic(&dir.join("faces.png"), &sheet(&codes, 20).png())?;
    let codes: Vec<u32> = (1..256)
        .map(|c| keys::KEY_BASE + c)
        .filter(|c| face.glyph_index(char::from_u32(*c).unwrap_or(' ')).is_some())
        .chain((0..15).map(|i| keys::STICK_KEYS + i))
        .collect();
    fsx::write_atomic(&dir.join("keys.png"), &sheet(&codes, 20).png())?;
    let game: Vec<u32> = (0xE040..0xE070).collect();
    fsx::write_atomic(&dir.join("game.png"), &sheet(&game, 16).png())?;
    let side = plan.shape.width + 4;
    let mut im = Image::grey(20 * side, plan.pictures.len().div_ceil(20) * side);
    for (i, p) in plan.pictures.iter().enumerate() {
        im.place(&plan.shape.picture(p), (i % 20 * side) as i64, (i / 20 * side) as i64);
    }
    fsx::write_atomic(&dir.join("pictures.png"), &im.png())
}

/// The outputs' names.
const OUTPUTS: [&str; 2] = ["External.bfotf", "totk.bin"];

/// The button prompts of TotK in `out` (the game folder's `prompts/`), kept while what they are made from stays. Game
/// files that are not as known are said and leave none made: the game's own icons stay.
pub fn make(
    romfs: &dyn Romfs,
    sources: &Sources,
    out: &Path,
    cache: &Cache,
    o: &Options,
    report: &Reporter,
) -> Result<Made> {
    let mut done = Made::default();
    let none = |why: String| -> Result<Made> {
        cache.forget("prompts.totk")?;
        for f in OUTPUTS {
            fsx::remove_file(&out.join(f))?;
        }
        report.warn("prompts_totk", format!("The button prompts keep the game's own icons ({why})."));
        Ok(Made::default())
    };
    let Some(files) = Files::find(&romfs.files()?) else {
        return none("its fonts and layouts are not where they are known to be".into());
    };
    let mut key = Key::new();
    key.text("recipe", RECIPE).text("faces", &o.faces.join(","));
    cache.key_romfs(&mut key, romfs, zs::DICTIONARY_PACK)?;
    for rel in files.fonts.iter().chain([&files.common]).chain(&files.messages) {
        cache.key_romfs(&mut key, romfs, rel)?;
    }
    let kenney = super::kenney_fonts(sources, cache, &mut key)?;
    if o.dump.is_none() && cache.fresh("prompts.totk", &key) {
        done.kept.push("prompts.totk".into());
        return Ok(done);
    }
    cache.forget("prompts.totk")?;
    let made = Dictionaries::load(romfs)
        .and_then(|dicts| build(&files, &|rel| dicts.read(romfs, rel), &kenney, &o.faces, report));
    let (font, plan) = match made {
        Ok(m) => m,
        Err(e) => return none(e.to_string()),
    };
    if let Some(d) = &o.dump {
        dump(d, &font, &plan, &o.faces)?;
    }
    let paths = OUTPUTS.map(|f| out.join(f));
    fsx::write_atomic(&paths[0], &font)?;
    fsx::write_atomic(&paths[1], &plan.bytes())?;
    cache.record("prompts.totk", &key, &paths)?;
    report.log(format!(
        "prompts: {} faces, a font of {} bytes (the game's {}), {} pictures, {} letters in the layout and in {} languages, {} \
         bytes of its diamond, {} font archives",
        o.faces.len(),
        font.len(),
        plan.fonts[0].len,
        plan.pictures.len(),
        plan.common_letters.len(),
        plan.messages.len(),
        plan.diamond.len(),
        plan.fonts.len()
    ));
    done.made.push("prompts.totk".into());
    Ok(done)
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::romfs::tests::Memory;
    use crate::sarc::tests::build as archive;
    use build_core::report::Format;
    use std::path::PathBuf;

    const COMMON: &str = "UI/LayoutArchive/Common.Product.140.Nin_Ounce_NVN2.blarc.zs";
    const WORDS: &str = "Mals/USen.Product.142.sarc.zs";
    const SIDE: usize = 64;

    fn set(b: &mut Vec<u8>, at: usize, bytes: &[u8]) {
        if b.len() < at + bytes.len() {
            b.resize(at + bytes.len(), 0);
        }
        b[at..at + bytes.len()].copy_from_slice(bytes);
    }

    /// A BNTX of the buttons' images, each filled with its number.
    fn bntx() -> Vec<u8> {
        let mut b = Vec::new();
        set(&mut b, 0x20, b"NX  ");
        set(&mut b, 0x24, &(IMAGES.len() as u32).to_le_bytes());
        set(&mut b, 0x28, &0x40u64.to_le_bytes());
        let data = 0x2000usize;
        let bytes = Shape { width: SIDE, height: SIDE, gobs: 2 }.bytes();
        for (i, (name, _)) in IMAGES.iter().enumerate() {
            let p = 0x100 + 0x100 * i;
            set(&mut b, 0x40 + 8 * i, &(p as u64).to_le_bytes());
            for (at, v) in [(0x1C, R8), (0x24, SIDE as u32), (0x28, SIDE as u32), (0x34, 1)] {
                set(&mut b, p + at, &v.to_le_bytes());
            }
            set(&mut b, p + 0x60, &(p as u64 + 0x90).to_le_bytes());
            set(&mut b, p + 0x70, &(p as u64 + 0x80).to_le_bytes());
            set(&mut b, p + 0x80, &((data + i * bytes) as u64).to_le_bytes());
            let name = format!("{name}^d");
            set(&mut b, p + 0x90, &(name.len() as u16).to_le_bytes());
            set(&mut b, p + 0x92, name.as_bytes());
            set(&mut b, data + i * bytes, &vec![i as u8 + 1; bytes]);
        }
        b
    }

    fn section(kind: &[u8; 4], body: &[u8]) -> Vec<u8> {
        let mut s = kind.to_vec();
        s.extend_from_slice(&((8 + body.len()).next_multiple_of(4) as u32).to_le_bytes());
        s.extend_from_slice(body);
        s.resize(s.len().next_multiple_of(4), 0);
        s
    }

    /// The panes the diamond moves, each at a place of its own.
    fn panes() -> Vec<(String, &'static [u8; 4])> {
        let mut out: Vec<(String, &'static [u8; 4])> = Vec::new();
        for k in ["A", "B", "X", "Y"] {
            out.push((format!("N_Btn{k}_00"), b"pan1"));
            out.push((format!("P_Base{k}_00"), b"pic1"));
            for n in 0..4 {
                out.push((format!("P_Capture{k}_{n:02}"), b"pic1"));
            }
            out.push((format!("W_Base{k}_00"), b"wnd1"));
            out.push((format!("T_Guide{k}_00"), b"txt1"));
            out.push((format!("T_Guide{k}_TW"), b"txt1"));
            out.push((format!("T_{k}_00"), b"txt1"));
            out.push((format!("P_CaptureKey{k}_00"), b"pic1"));
        }
        for (n, kind) in [("N_BtnA_01", b"pan1"), ("N_CompanionBtnA_00", b"pan1"), ("N_LoopA_03", b"pan1")] {
            out.push((n.into(), kind));
        }
        for (n, kind) in [
            ("P_BaseA_01", b"pic1"),
            ("P_CaptureA_04", b"pic1"),
            ("P_CaptureA_08", b"pic1"),
            ("W_BaseA_01", b"wnd1"),
            ("T_GuideA_01", b"txt1"),
            ("T_GuideA_TW_00", b"txt1"),
        ] {
            out.push((n.into(), kind));
        }
        out
    }

    fn bflyt() -> Vec<u8> {
        let list = |items: &[Vec<u8>]| -> Vec<u8> {
            let mut b = (items.len() as u32).to_le_bytes().to_vec();
            let mut at = 4 * items.len();
            for i in items {
                b.extend_from_slice(&(at as u32).to_le_bytes());
                at += i.len();
            }
            items.iter().for_each(|i| b.extend_from_slice(i));
            b
        };
        let mut sections =
            vec![section(b"txl1", &list(&[b"Nt_KeyBtnSubBaseA^s\0".to_vec(), b"Nt_KeyBtnSubBaseB^s\0".to_vec()]))];
        // (material k shows texture k % 2; a material's place counts from its section's start, past the list's 12)
        let materials: Vec<Vec<u8>> = (0..5u16)
            .map(|k| {
                let mut m = vec![0; 0x30];
                m[0x2C..0x2E].copy_from_slice(&(k % 2).to_le_bytes());
                m
            })
            .collect();
        let mut mat = list(&materials);
        for i in 0..5usize {
            let o = u32_at(&mat, 4 + 4 * i).unwrap() as u32 + 12;
            mat[4 + 4 * i..8 + 4 * i].copy_from_slice(&o.to_le_bytes());
        }
        sections.push(section(b"mat1", &mat));
        let mut base = 0u16;
        for (i, (name, kind)) in panes().iter().enumerate() {
            let mut p = Vec::new();
            set(&mut p, 1, &[i as u8]);
            set(&mut p, 4, name.as_bytes());
            set(&mut p, 0x24, &(i as f32).to_le_bytes());
            set(&mut p, 0x28, &(-(i as f32)).to_le_bytes());
            set(&mut p, 0x30, &[i as u8; 0x14]);
            set(&mut p, 0x54, &[i as u8]);
            set(&mut p, 0x5C, &0xA8u32.to_le_bytes());
            set(&mut p, 0xA0, &[name.as_bytes()[2], 0, 0, 0]);
            if name.starts_with("P_Base") {
                set(&mut p, 0x5C, &base.to_le_bytes());
                base += 1;
            }
            sections.push(section(kind, &p));
        }
        let mut b = b"FLYT\xFF\xFE\x14\0\0\0\0\0\0\0\0\0".to_vec();
        b.extend_from_slice(&(sections.len() as u32).to_le_bytes());
        sections.iter().for_each(|s| b.extend_from_slice(s));
        b
    }

    fn msbt() -> Vec<u8> {
        let mut labels = 1u32.to_le_bytes().to_vec();
        labels.extend_from_slice(&3u32.to_le_bytes());
        labels.extend_from_slice(&12u32.to_le_bytes());
        for (i, n) in ["T_A_01", "T_GuideX_00", "T_Y_00"].iter().enumerate() {
            labels.push(n.len() as u8);
            labels.extend_from_slice(n.as_bytes());
            labels.extend_from_slice(&(i as u32).to_le_bytes());
        }
        let mut texts = Vec::new();
        for v in [3u32, 16, 20, 24] {
            texts.extend_from_slice(&v.to_le_bytes());
        }
        texts.extend_from_slice(b"A\0\0\0X\0\0\0Y\0\0\0");
        let mut b = b"MsgStdBn\xFF\xFE\0\0\x01\x03\x02\0".to_vec();
        b.resize(0x20, 0);
        for (kind, body) in [(b"LBL1", &labels), (b"TXT2", &texts)] {
            b.extend_from_slice(kind);
            b.extend_from_slice(&(body.len() as u32).to_le_bytes());
            b.extend_from_slice(&[0; 8]);
            b.extend_from_slice(body);
            b.resize(b.len().next_multiple_of(16), 0xAB);
        }
        b
    }

    fn root() -> PathBuf {
        Path::new(env!("CARGO_MANIFEST_DIR")).join("../../..")
    }

    /// A game of the test's own: its button font and text font are Kenney's (CC0, in third_party).
    fn game() -> Memory {
        let kenney = |f: &str| std::fs::read(root().join("third_party/kenney_input").join(f)).unwrap();
        let font = wrap(7, &kenney("kenney_input_steam_deck.otf"));
        let fonts = archive(&[("a.txt", b"other"), (FONT, &font), (LABEL, &font)]);
        let common = archive(&[(LAYOUT, &bflyt()), (TEXTURES, &bntx())]);
        Memory::default()
            .with(zs::DICTIONARY_PACK, zs::compress(&archive(&[])))
            .with(LABEL_ARCHIVE, fonts.clone())
            .with("Font/Font_KRko.Nin_Ounce_NVN2.bfarc.zs", fonts)
            .with("Font/Font_TWzh.Nin_Ounce_NVN2.bfarc.zs", archive(&[(FONT, &wrap(8, b"another font"))]))
            .with(COMMON, common)
            .with("UI/LayoutArchive/Common.Product.140.Nin_NX_NVN.blarc.zs", b"the Switch 1's".to_vec())
            .with("Mals/USen.Product.99.sarc.zs", b"an older one".to_vec())
            .with(WORDS, archive(&[(MESSAGES, &msbt())]))
    }

    /// The prompts of `game` made in a folder of the test's own: (the folder, what the reporter's `make` returned).
    fn made(game: &Memory, name: &str) -> (PathBuf, Made) {
        let d = std::env::temp_dir().join(format!("build-assets-totk-{name}-{}", std::process::id()));
        std::fs::create_dir_all(&d).unwrap();
        let cache = Cache::open(&d.join("work"));
        let report = Reporter::to(Format::Text, Box::new(std::io::sink()));
        let sources = Sources::in_checkout(&root());
        let m = make(game, &sources, &d.join("prompts"), &cache, &Options::default(), &report).unwrap();
        (d, m)
    }

    #[test]
    fn the_files_are_the_newest_of_the_switch_2s() {
        let f = Files::find(&game().files().unwrap()).unwrap();
        assert_eq!((f.common.as_str(), f.messages.as_slice()), (COMMON, &[WORDS.to_string()][..]));
        assert_eq!(f.fonts.len(), 3);
        assert_eq!(Files::find(&["Font2/Scalable/External.Nin_Ounce_NVN2.bfotf.zs".into()]), None, "another game's");
    }

    #[test]
    fn a_made_up_game_gets_its_plan_once() {
        let g = game();
        let (d, m) = made(&g, "plan");
        assert_eq!(m.made, ["prompts.totk"]);
        let plan = std::fs::read(d.join("prompts/totk.bin")).unwrap();
        assert_eq!((&plan[..4], u32_at(&plan, 8)), (&b"HPTK"[..], Some(plan.len())));
        let count = |rel: &str| plan.windows(rel.len()).filter(|w| *w == rel.as_bytes()).count();
        assert_eq!((count(LABEL_ARCHIVE), count("Font/Font_KRko"), count("Font/Font_TWzh")), (1, 1, 0));
        let font = unwrap(&std::fs::read(d.join("prompts/External.bfotf")).unwrap()).unwrap();
        assert_eq!(font.0, 7, "the game's own key");
        let face = ttf_parser::Face::parse(&font.1, 0).unwrap();
        let has = |c: u32| char::from_u32(c).and_then(|c| face.glyph_index(c)).is_some();
        assert!((0..6).all(|f| has(PAD_BASE + glyphs::FACE_CODES * f)) && has(keys::KEY_BASE + 0x41));
        assert_eq!(made(&g, "plan").1.kept, ["prompts.totk"]);
        // (another version's game: none, and the earlier ones go)
        let broken = game().with(COMMON, archive(&[(LAYOUT, &bflyt()), (TEXTURES, b"BNTX")]));
        assert_eq!(made(&broken, "plan").1.made, [""; 0]);
        assert!(OUTPUTS.iter().all(|f| !d.join("prompts").join(f).exists()));
        std::fs::remove_dir_all(d).unwrap();
    }

    #[test]
    fn letters_are_found_in_the_layout_and_the_messages() {
        let mut d = vec![0; 32];
        d.extend(bflyt());
        let l = layout(&d, 32, d.len()).unwrap();
        let found = pane_letters(&d, &l);
        assert_eq!(
            found.iter().map(|&(at, b)| (d[at as usize], b)).collect::<Vec<_>>(),
            [(b'A', 0), (b'B', 1), (b'X', 2), (b'Y', 3)]
        );
        let m = msbt();
        let found = message_letters(&m, 0, m.len()).unwrap();
        assert_eq!(found.iter().map(|&(at, b)| (m[at as usize], b)).collect::<Vec<_>>(), [(b'A', 0), (b'Y', 3)]);
    }

    /// Every order of the four buttons round the diamond: each takes the place of the one that has its side on a Switch.
    #[test]
    fn the_diamond_goes_to_the_sides_the_controls_have() {
        const NAMES: [char; 4] = ['A', 'B', 'X', 'Y'];
        let d = bflyt();
        let l = layout(&d, 0, d.len()).unwrap();
        let moves = diamond(&d, &l).unwrap();
        let place = |b: &[u8], n: &str| b[l.panes[n].at + 0x2C..][..8].to_vec();
        let look = |b: &[u8], n: &str| b[l.panes[n].at + 0x38..][..0x14].to_vec();
        let texture = |b: &[u8], n: &str| u16_at(b, l.materials[u16_at(b, l.panes[n].at + 0x64).unwrap()] + 0x2C);
        let letters = [(39f32, 1f32), (2.0, -39.0), (1.0, 39.0), (-38.0, 0.0)];
        let mut orders = 0;
        for order in 0..256usize {
            let sides = [0, 2, 4, 6].map(|s| order >> s & 3);
            if (0..4).any(|s| !sides.contains(&s)) {
                continue;
            }
            orders += 1;
            let mut new = d.clone();
            for &(at, was, v, button, side) in &moves {
                assert_eq!(d[at as usize], was);
                assert_ne!(button, side, "nothing to move on its own side");
                if sides[usize::from(button)] == usize::from(side) {
                    new[at as usize] = v;
                }
            }
            for (button, side) in sides.into_iter().enumerate() {
                let (k, like) = (NAMES[button], NAMES[side]);
                let (mine, theirs) =
                    (|n: &str| n.replace('?', &k.to_string()), |n: &str| n.replace('?', &like.to_string()));
                for n in ["N_Btn?_00", "P_Capture?_01", "P_Capture?_02", "P_Capture?_03"] {
                    assert_eq!(place(&new, &mine(n)), place(&d, &theirs(n)), "{k} at {like}'s side: {n}");
                }
                assert_eq!(look(&new, &mine("P_Base?_00")), look(&d, &theirs("P_Base?_00")), "{k} at {like}'s side");
                assert_eq!(
                    texture(&new, &mine("P_Base?_00")),
                    texture(&d, &theirs("P_Base?_00")),
                    "{k} at {like}'s side"
                );
                if side != button {
                    let (x, y) = letters[side];
                    assert_eq!(
                        place(&new, &mine("T_?_00")),
                        [x.to_le_bytes(), y.to_le_bytes()].concat(),
                        "{k}'s letter"
                    );
                }
                // (the bar changes only from or to the left side)
                let bar = match (button == 3, side == 3) {
                    (false, true) => 'Y',
                    (true, false) => 'X',
                    _ => k,
                };
                for n in ["W_Base?_00", "T_Guide?_00", "T_Guide?_TW", "P_Capture?_00", "P_CaptureKey?_00"] {
                    let (mine, theirs) = (mine(n), n.replace('?', &bar.to_string()));
                    assert_eq!(
                        (place(&new, &mine), look(&new, &mine)),
                        (place(&d, &theirs), look(&d, &theirs)),
                        "{mine}"
                    );
                    assert_eq!(new[l.panes[&mine].at + 0x09], d[l.panes[&theirs].at + 0x09], "{mine}");
                }
            }
            let a = NAMES[sides[0]];
            // (A's other panes go with it)
            let like =
                |own: &str, other: &str| if a == 'A' { own.to_owned() } else { other.replace('?', &a.to_string()) };
            assert_eq!(place(&new, "N_BtnA_01"), place(&d, &like("N_BtnA_01", "N_Btn?_00")));
            assert_eq!(texture(&new, "P_BaseA_01"), texture(&d, &like("P_BaseA_01", "P_Base?_00")));
            assert_eq!(place(&new, "W_BaseA_01"), place(&d, if a == 'Y' { "W_BaseY_00" } else { "W_BaseA_01" }));
        }
        assert_eq!(orders, 24);
        assert!(diamond(&d, &Layout { panes: BTreeMap::new(), ..layout(&d, 0, d.len()).unwrap() }).is_err());
    }

    /// Every pane the diamond's bytes are in is there to follow, and holds for each side what the bytes make of it.
    #[test]
    fn the_panes_followed_hold_what_the_bytes_say() {
        let d = bflyt();
        let l = layout(&d, 0, d.len()).unwrap();
        let moves = diamond(&d, &l).unwrap();
        let followed = follow(&d, &l, &moves);
        let find = |n: &str| followed.iter().find(|f| text(&f.name) == n).unwrap_or_else(|| panic!("{n}"));
        for side in 0..4usize {
            let mut new = d.clone();
            moves.iter().filter(|m| usize::from(m.4) == side).for_each(|m| new[m.0 as usize] = m.2);
            for f in &followed {
                let at = f.at as usize;
                let floats: Vec<u8> = f.sides[side].0.iter().flat_map(|v| v.to_le_bytes()).collect();
                assert_eq!(new[at + 0x2C..at + 0x4C], floats[..], "{} on side {side}", text(&f.name));
                assert_eq!(new[at + 9], f.sides[side].1);
                assert!(f.kind != 1 || new[at + 0x5C] == f.sides[side].2);
            }
        }
        // (none of the bytes is left out: each in a pane followed, or a base image's texture)
        let left = |m: &&Move| !followed.iter().any(|f| (f.at..f.at + 0x5D).contains(&m.0));
        let bases: Vec<usize> = l.materials.iter().map(|m| m + 0x2C).collect();
        assert!(moves.iter().filter(left).all(|m| bases.contains(&(m.0 as usize & !1))));
        assert_eq!((find("P_BaseA_01").kind, find("T_GuideY_00").kind, find("N_BtnX_00").kind), (2, 1, 0));
        assert_eq!((find("P_BaseX_00").button, find("T_B_00").button, find("N_LoopA_03").button), (2, 1, 0));
    }

    #[test]
    fn an_image_goes_into_the_switch_1s_gobs_and_back() {
        let s = Shape { width: 108, height: 108, gobs: 16 };
        assert_eq!((s.bytes(), s.at(16, 0), s.at(0, 2), s.at(64, 0)), (16384, 0x20, 0x40, 8192));
        let mut im = Image::grey(108, 108);
        for y in 0..108 {
            for x in 0..108 {
                im.px_mut(x, y)[0] = (x * 7 + y * 13) as u8;
            }
        }
        assert_eq!(s.picture(&s.tiled(&im)).data, im.data);
    }

    #[test]
    fn a_face_names_its_buttons_with_one_character() {
        let row = |f: &str| (0..4).map(|i| pad_letter(f, i).unwrap()).collect::<String>();
        assert_eq!(
            (row("switch"), row("xbox"), row("ps5")),
            ("BAYX".into(), "ABXY".into(), "\u{D7}\u{25CB}\u{25A1}\u{25B3}".into())
        );
        assert_eq!(
            (key_letter(0x41), key_letter(0x20), key_letter(0xA0)),
            (Some('A'), Some('\u{25AC}'), Some('\u{2191}'))
        );
    }

    /// Files cut short anywhere, and with words of theirs damaged, are refused or read, never read past.
    #[test]
    fn damaged_files_are_refused() {
        type Read = fn(&[u8]);
        let readers: [(Vec<u8>, Read); 3] = [
            (bflyt(), |b| {
                if let Ok(l) = layout(b, 0, b.len()) {
                    pane_letters(b, &l);
                    if let Ok(moves) = diamond(b, &l) {
                        follow(b, &l, &moves);
                    }
                }
            }),
            (msbt(), |b| drop(message_letters(b, 0, b.len()))),
            (bntx(), |b| drop(targets(b, 0, b.len()))),
        ];
        for (whole, read) in readers {
            for n in (0..whole.len()).step_by(whole.len().div_ceil(700)) {
                read(&whole[..n]);
            }
            for at in (0..whole.len().min(0x2000)).step_by(2) {
                for v in [0xFFFF_FFFFu32, 0x7FFF_FFF0, 0] {
                    let mut b = whole.clone();
                    let end = (at + 4).min(b.len());
                    b[at..end].copy_from_slice(&v.to_le_bytes()[..end - at]);
                    read(&b);
                }
            }
        }
    }
}
