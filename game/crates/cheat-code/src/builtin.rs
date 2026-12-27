//! The port's own cheats, the Insert menu's Cheats tab: a list in the cheat files' format, so that the build compiles
//! them in and the cheats mod runs them as it does a file's ([`text`]). Each is named `<row>=<value>`: the row's key in
//! `game/mods/cheats/mod.toml` and the value it is for (a toggle's 1; a slider's or choice's own), a row at its default
//! having none.
//!
//! What each changes in the game was found by the makers of the 1.4.3 cheats collected in Arch9SK7/MyNXCheats; the
//! places are the Switch 2 Edition's (`port_277178b7dba1b6d4.txt`), and the values between theirs are added here.

use std::fmt::Write as _;

/// The Switch 2 Edition's main, by the first 16 digits of its build id.
const BUILD: &str = "6FC84352F8FF2990";

/// The buttons a cheat waits for, as opcode 8 names them.
const A: u32 = 1;
const B: u32 = 1 << 1;
const X: u32 = 1 << 2;
const ZL_STICK_LEFT: u32 = 1 << 8 | 1 << 20;
const ZL_STICK_RIGHT: u32 = 1 << 8 | 1 << 22;

/// Where the HUD reads whether gloom touches Link: found here, not one of the 1.4.3 cheats' places.
const GLOOM_HUD: u32 = 0x74_A774;

/// The rows with one state besides off: each place written and its instruction there.
const TOGGLES: &[(&str, &[(u32, u32)])] = &[
    // (a cave at the end of the code: the hearts set to the most, when there is a most)
    (
        "cheat_health",
        &[
            (0x2C9_BFEC, 0xB940_1808),
            (0x2C9_BFF0, 0x3400_0048),
            (0x2C9_BFF4, 0xB900_0808),
            (0x2C9_BFF8, 0xF940_0008),
            (0x2C9_BFFC, 0x1754_2B15),
            (0x1A_6C4C, 0x14AB_D4E8),
        ],
    ),
    ("cheat_stamina", &[(0x3_36E4, 0x1E20_4040)]),
    ("cheat_sword_stamina", &[(0x7C_2B48, 0xD2A8_B76F), (0x7C_2B4C, 0xF2B0_000F), (0x7C_2B50, 0xB900_026F)]),
    ("cheat_battery", &[(0x6A_F6BC, 0xBD00_4662), (0x6A_F708, 0xBD00_4662)]),
    ("cheat_temperature", &[(0x3_7244, 0x5280_0068), (0x75_15F0, 0x2A1F_03E0), (0x75_0FE0, 0xBD40_0809)]),
    // (no heart breaks, from a gloom attack or from standing in gloom. The game still marks the contact, which is what
    // keeps the attack's own damage off, and the HUD holds the hearts in the middle of the picture from that mark until a
    // heart has broken: in the cave, it reads the mark only when there are hearts to break)
    (
        "cheat_gloom",
        &[
            (0x1A_7A64, 0x2A1F_03F5),
            (0x1A_7A84, 0x2A1F_03F5),
            (0x2C9_BFC0, 0xB958_F109),
            (0x2C9_BFC4, 0x3400_0049),
            (0x2C9_BFC8, 0xB959_6909),
            (0x2C9_BFCC, 0x176A_B9EB),
            (GLOOM_HUD, 0x1495_4613),
        ],
    ),
    ("cheat_stealth", &[(0x21_3684, 0x1E27_03E0), (0x21_9108, 0x1E27_03E0)]),
    (
        "cheat_food_time",
        &[(0x2C9_BFD4, 0xBD41_6280), (0x2C9_BFD8, 0xBD01_5E80), (0x2C9_BFDC, 0xD65F_03C0), (0x1_DCA4, 0x94B1_F8CC)],
    ),
    ("cheat_weapon_charge", &[(0x1BF_21CC, 0x1E21_1000)]),
    ("cheat_bow_charge", &[(0x246_BFB0, 0x1E20_9000)]),
    ("cheat_bow_rapid", &[(0x246_CF28, 0x291F_A268)]),
    ("cheat_companions", &[(0x6D_4A0C, 0x1E21_2020), (0x6D_A780, 0x1E28_2100), (0x63_9FF8, 0x1E21_2020)]),
    ("cheat_dive", &[(0x24A_1BEC, 0x1E21_1000)]),
    ("cheat_jump", &[(0xC0_9FAC, 0x1E20_9001)]),
    ("cheat_run", &[(0x24A_7B44, 0x5280_0028)]),
    ("cheat_horse", &[(0x23E_426C, NOP)]),
    ("cheat_shopping", &[(0x25C_1908, 0x1A98_13F5)]),
    (
        "cheat_durability",
        &[
            (0x229_3978, 0x1B09_A3E8),
            (0x2C9_BFE0, 0xB940_1901),
            (0x2C9_BFE4, 0xB900_0901),
            (0x2C9_BFE8, 0xD65F_03C0),
            (0x54_F608, 0x949D_3276),
            (0x54_F1A4, 0x949D_338F),
        ],
    ),
    ("cheat_arrows", &[(0x1BF_0A34, 0x2A1F_03E1)]),
    ("cheat_food", &[(0x214_F95C, 0x2A1F_03E1), (0x214_FA34, 0x17FF_FFF1)]),
    ("cheat_devices", &[(0x214_E8B0, 0x2A1F_03E1)]),
    ("cheat_device_time", &[(0xE7_08F4, 0x1E27_03E2)]),
    ("cheat_device_limit", &[(0x1C8_4694, 0x5280_0028)]),
    // (used today? no goes on to the scan here, where the Switch 1 game asks for a yes: a branch always taken, not a NOP)
    ("cheat_amiibo", &[(0x201_9154, 0x1400_000A)]),
    ("cheat_blood_moon", &[(0x206_642C, 0x1E3E_1001)]),
    // (the map: what each kind of icon waits for before it shows)
    (
        "cheat_map_shrines_caves",
        &[(0x219_4B98, 0x5280_0020), (0x219_4B9C, RET), (0x8F_30E8, 0x5280_0020), (0x8F_30EC, RET)],
    ),
    ("cheat_map_shrines_roots", &[(0x219_4C74, NOP)]),
    ("cheat_map_caves", &[(0x8F_3338, NOP), (0x8F_3278, 0x5280_0028)]),
    ("cheat_map_towers", &[(0x8F_342C, NOP)]),
    ("cheat_map_temples", &[(0x219_5D14, NOP)]),
    ("cheat_map_villages", &[(0x8F_3764, 0x5280_0028)]),
    ("cheat_map_places", &[(0x219_7C94, NOP)]),
    ("cheat_map_fields", &[(0x32_73A4, NOP)]),
    ("cheat_map_koroks", &[(0x219_A574, 0x1400_002E)]),
    ("cheat_map_tears", &[(0x219_AF50, NOP)]),
    ("cheat_map_fairies", &[(0x219_BFD0, NOP)]),
    ("cheat_map_statues", &[(0x219_C9D8, NOP)]),
    ("cheat_map_old_maps", &[(0x219_BAAC, NOP)]),
    ("cheat_map_dispensers", &[(0x219_AAD4, NOP)]),
];

const NOP: u32 = 0xD503_201F;
const RET: u32 = 0xD65F_03C0;

/// The clock's step, and the game's own instruction there.
const CLOCK: u32 = 0x76_D0C8;
const CLOCK_OWN: u32 = 0xBD40_3E68;

/// Time speed's choices but the first, the game's own: how many of the game's minutes pass for one, `None` stopped.
pub const TIME_SPEED: [Option<f32>; 7] = [None, Some(0.25), Some(0.5), Some(2.0), Some(5.0), Some(10.0), Some(30.0)];

/// Item count's choices but the first, off.
pub const ITEM_COUNT: [u32; 3] = [100, 500, 999];

/// `fmov s<rd>, #value`: a value of 0.125 to 31 with four bits after its first.
fn fmov(rd: u32, value: f32) -> u32 {
    let bits = value.to_bits();
    debug_assert!(bits & 0x7_FFFF == 0 && (0.125..=31.0).contains(&value.abs()));
    let imm = (bits >> 24 & 0x80) | (u32::from(value.abs() < 2.0) << 6) | (bits >> 19 & 0x3F);
    0x1E20_1000 | imm << 13 | rd
}

/// The built-in cheats of the build whose id starts with `build` (16 hex digits), as a cheat file; `None` when that
/// build has none.
#[must_use]
pub fn text(build: &str) -> Option<String> {
    if !build.get(..16)?.eq_ignore_ascii_case(BUILD) {
        return None;
    }
    let mut out = String::new();
    let mut put = |row: &str, value: i64, body: String| {
        let _ = writeln!(out, "[{row}={value}]\n{body}");
    };
    let write = |at: u32, word: u32| format!("04000000 {at:08X} {word:08X}\n");
    // (while buttons are held; the game's own back when they are not)
    let held = |buttons: u32, at: u32, word: u32, own: u32| {
        format!("8{buttons:07X}\n{}21000000\n{}20000000\n", write(at, word), write(at, own))
    };
    for (row, writes) in TOGGLES {
        put(row, 1, writes.iter().map(|&(at, word)| write(at, word)).collect());
    }
    for times in 2..=30u8 {
        let word = fmov(8, f32::from(times));
        put("cheat_damage", times.into(), write(0x4_2BB0, word) + &write(0x4_2C14, word));
    }
    // (tenths: movz w8, the value's upper half; the game's own is 1.0)
    for tenths in (15..=100u8).step_by(5) {
        let half = (f32::from(tenths) / 10.0).to_bits() >> 16;
        put("cheat_speed", tenths.into(), held(B, 0x1E_A0EC, 0x52A0_0008 | half << 5, 0x52A7_F008));
    }
    // (tenths: the constant the glider's push is worked out from, 1/30 in the game; about 0.33 a step of its speed)
    for tenths in (15..=40u8).step_by(5) {
        let value = (f32::from(tenths) * 0.033).to_bits();
        put("cheat_glider", tenths.into(), held(A, 0x2E0_1A5C, value, 0x3D08_8889));
    }
    // (Link's upward speed, found from main through his physics body)
    for speed in (5..=30u8).step_by(5) {
        let mut body = format!("8{X:07X}\n580F0000 03C24898\n");
        for offset in [0x70, 0x40, 0xD0, 0xC0, 0x198, 0x38] {
            let _ = writeln!(body, "580F1000 {offset:08X}");
        }
        let _ = writeln!(body, "780F0000 000000F4\n640F0000 00000000 {:08X}\n20000000", f32::from(speed).to_bits());
        put("cheat_moon_jump", speed.into(), body);
    }
    for (choice, count) in (1..).zip(ITEM_COUNT) {
        put("cheat_items", choice, write(0xA6_655C, 0x5280_0002 | count << 5));
    }
    for (choice, speed) in (1..).zip(TIME_SPEED) {
        put("cheat_time", choice, write(CLOCK, speed.map_or(NOP, |s| fmov(8, s))));
    }
    // (after Time speed's: the later cheat wins while its buttons are held)
    for (buttons, step) in [(ZL_STICK_LEFT, -30.0), (ZL_STICK_RIGHT, 30.0)] {
        put("cheat_clock", 1, held(buttons, CLOCK, fmov(8, step), CLOCK_OWN));
    }
    Some(out)
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::{parse, port};

    #[test]
    fn the_instructions_are_those_of_the_cheats_they_come_from() {
        assert_eq!(fmov(8, 2.0), 0x1E20_1008);
        assert_eq!(fmov(8, 10.0), 0x1E24_9008);
        assert_eq!(fmov(8, 30.0), 0x1E27_D008);
        assert_eq!(fmov(8, -30.0), 0x1E37_D008);
        assert_eq!(fmov(8, 1.0), 0x1E2E_1008);
        assert_eq!(fmov(8, 0.25), 0x1E2A_1008);
        let text = text("6fc84352f8ff2990").unwrap();
        let find = |name: &str| parse(text.as_bytes(), "").into_iter().find(|c| c.name == name).expect(name).words;
        let one = |at, word| [0x0400_0000, at, word];
        let speed = [&[0x8000_0002][..], &one(0x1E_A0EC, 0x52A8_0808), &[0x2100_0000], &one(0x1E_A0EC, 0x52A7_F008)];
        assert_eq!(find("cheat_speed=30"), [&speed.concat()[..], &[0x2000_0000]].concat());
        assert_eq!(find("cheat_items=3"), one(0xA6_655C, 0x5280_7CE2));
        assert!(super::text("277178B7DBA1B6D4").is_none(), "another build's code is not touched");
    }

    #[test]
    fn every_place_is_one_the_table_knows() {
        let text = text(BUILD).unwrap();
        let known: Vec<u64> = port::for_build(BUILD).unwrap().places().map(|(at, _)| at).collect();
        let cheats = parse(text.as_bytes(), "");
        assert!(cheats.len() > 100, "{}", cheats.len());
        for c in &cheats {
            for op in crate::ops(&c.words).unwrap().iter().filter(|op| op[0] == 0x0400_0000) {
                let at = u64::from(op[1]);
                assert!(known.contains(&at) || at == u64::from(GLOOM_HUD) || at >= 0x2C9_B3A0, "{}: {at:x}", c.name);
            }
        }
        let mut names: Vec<_> = cheats.iter().map(|c| &c.name).collect();
        names.sort();
        names.dedup();
        assert_eq!(names.len() + 1, cheats.len(), "a value of a row has one cheat, but the clock's two ways");
    }
}
