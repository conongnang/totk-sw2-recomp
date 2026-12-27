use super::*;
use crate::table::What;

const NOP: u32 = 0xD503_201F;

/// A made-up main: `code` from offset 0, then zeros to 0x100.
fn game(code: &[u32], words: &[u32]) -> Result<Converted, String> {
    let word = |at: u64| code.get(at as usize / 4).copied().unwrap_or(0);
    convert(words, &Space { word: &word, text_end: 4 * code.len() as u64, code_end: 0x100 })
}

fn sites(c: Result<Converted, String>) -> Vec<(u64, Vec<u32>)> {
    match c {
        Ok(Converted::Code { sites, .. }) => sites.into_iter().collect(),
        other => panic!("{other:?}"),
    }
}

const CODE: [u32; 4] = [0x1111_1111, 0x2222_2222, 0x3333_3333, 0x4444_4444];

#[test]
fn a_write_of_an_instruction_is_code_and_of_the_games_own_a_restore() {
    assert_eq!(sites(game(&CODE, &[0x0400_0000, 4, NOP])), [(4, vec![NOP])]);
    assert_eq!(sites(game(&CODE, &[0x0800_0000, 4, 7, 5])), [(4, vec![5]), (8, vec![7])], "the low word first");
    assert_eq!(game(&CODE, &[0x0400_0000, 4, 0x2222_2222]), Ok(Converted::Restore));
    assert_eq!(game(&CODE, &[0x0400_0000, 0x200, 1]), Ok(Converted::Data), "past the code");
    assert_eq!(game(&CODE, &[0x0410_0000, 4, 1]), Ok(Converted::Data), "the heap");
    assert!(game(&CODE, &[0x0200_0000, 4, 1]).is_err(), "half an instruction");
    assert!(game(&CODE, &[0x0400_0000, 4]).is_err(), "cut short");
}

#[test]
fn a_write_under_buttons_needs_the_games_own_instruction_after_else() {
    let held = [0x8000_0010, 0x0400_0000, 4, NOP, 0x2100_0000, 0x0400_0000, 4, 0x2222_2222, 0x2000_0000];
    match game(&CODE, &held) {
        Ok(Converted::Code { buttons, sites }) => {
            assert_eq!((buttons, sites.into_iter().collect::<Vec<_>>()), (0x10, vec![(4, vec![NOP])]));
        }
        other => panic!("{other:?}"),
    }
    let mut wrong = held;
    wrong[7] = 1;
    assert!(game(&CODE, &wrong).is_err(), "else writes something else");
    assert!(game(&CODE, &held[..4]).is_err(), "no end");
}

#[test]
fn a_code_cave_runs_where_it_is_called() {
    // bl main+0x40 at 4; there: cbz w1, +8; str w1, [x8]; ret
    let bl = 0x9400_0000 | 15;
    let body = [0x3400_0041, 0xB900_0101];
    let cheat = |b: &[u32]| {
        let mut w = vec![0x0400_0000, 4, bl];
        for (k, x) in b.iter().chain(&[0xD65F_03C0]).enumerate() {
            w.extend([0x0400_0000, 0x40 + 4 * k as u32, *x]);
        }
        w
    };
    assert_eq!(sites(game(&CODE, &cheat(&body))), [(4, body.to_vec())]);
    assert_eq!(sites(game(&CODE, &cheat(&[]))), [(4, vec![NOP])], "an empty one does nothing");
    assert!(game(&CODE, &cheat(&[0x9400_0010])).is_err(), "a call from the cave");
    assert!(game(&CODE, &cheat(&[0x9000_0001])).is_err(), "adrp in the cave");
    assert!(game(&CODE, &cheat(&body)[..9]).is_err(), "no return");
}

#[test]
fn branches_are_read_both_ways() {
    assert_eq!(branch(0x17FF_FFF2, 0x100), Some(0x100 - 56));
    assert_eq!(cond_branch(0x54FF_FE2C, 0x100), Some(0x100 - 60));
    assert_eq!(cond_branch(0x3700_01E0, 0x100), Some(0x100 + 60));
    assert_eq!(cond_branch(0x34FF_FBE8, 0x100), Some(0x100 - 132));
    assert_eq!(cond_branch(NOP, 0), None);
}

#[test]
fn the_table_reads_back_as_written() {
    let built = What::Built { flag: 3, buttons: 0x10, sites: vec![Site { offset: 0x1234, own: 1, code: vec![2, 3] }] };
    let t = Table {
        cheats: vec![
            Cheat { content: 9, name: "№ 1. Moon\tJump".into(), what: built },
            Cheat { content: 10, name: "Back".into(), what: What::Restore },
            Cheat { content: 11, name: "Odd".into(), what: What::Left("no".into()) },
        ],
    };
    let mut want = t.clone();
    want.cheats[0].name = "№ 1. Moon Jump".into();
    assert_eq!(Table::read(&t.text()), Ok(want));
    assert_eq!(Table::read(""), Ok(Table::default()));
    assert!(Table::read("# cheat_code.txt 0\n").is_err());
    assert!(Table::read(&format!("{}site\t0\t0\t0\t0\n", Table::default().text())).is_err(), "a site of no cheat");
}

// ---- the 1.4.3 table

fn port() -> &'static Port {
    port::for_build("6fc84352f8ff29908d3e708f11be183a9593c8e6").expect("the Switch 2 Edition's")
}

#[test]
fn a_1_4_3_cheat_is_brought_to_the_switch_2_editions_addresses() {
    assert_eq!(port().file_name(), "277178B7DBA1B6D4.txt");
    assert!(port::for_build("e0f3ccfaf50065ae").is_none(), "another game");
    // (time stopped: a NOP keeps its bits; the clock's register is another here; the game's own word is this build's)
    let to = |w: u32| port().translate(&[0x040A_0000, 0x0068_C15C, w]);
    assert_eq!(to(NOP), Ok(vec![0x040A_0000, 0x0076_D0C8, NOP]));
    assert_eq!(to(0x1E2E_1009), Ok(vec![0x040A_0000, 0x0076_D0C8, 0x1E2E_1008]));
    assert_eq!(to(0xBD40_3E69), Ok(vec![0x040A_0000, 0x0076_D0C8, 0xBD40_3E68]));
    // (moon jump: the pointer moves, the offsets inside the game's objects stay)
    let chain = [0x8000_0004, 0x580F_0000, 0x03AD_99B8, 0x580F_1000, 0x70, 0x2000_0000];
    assert_eq!(
        port().translate(&chain),
        Ok(vec![0x8000_0004, 0x580F_0000, 0x03C2_4898, 0x580F_1000, 0x70, 0x2000_0000])
    );
}

#[test]
fn a_branch_goes_to_the_same_place_and_a_cave_moves_whole() {
    let moved = port().translate(&[0x040A_0000, 0x0028_2E58, 0x94A4_DC62]).unwrap();
    assert_eq!(branch(moved[2], u64::from(moved[1])), Some(0x2BB_9FE0 + 0xE_2000));
    let cave = port().translate(&[0x080A_0000, 0x02BB_9FE4, 0xD65F_03C0, 0xB900_0901]).unwrap();
    assert_eq!(cave, [0x080A_0000, 0x02C9_BFE4, 0xD65F_03C0, 0xB900_0901]);
    // (the caller made a branch to the cave, and the cave's branch back to the instruction after it)
    let health = [0x080A_0000, 0x02BB_9FF8, 0x1762_19F6, 0xF940_0008, 0x040A_0000, 0x0044_07D0, 0x149D_E60A];
    let health = port().translate(&health).unwrap();
    assert_eq!(branch(health[2], u64::from(health[1]) + 4), Some(0x1A_6C50));
    assert_eq!(branch(health[6], 0x1A_6C4C), Some(0x02BB_9FF8 + 0xE_2000));
    let koroks = port().translate(&[0x040A_0000, 0x020F_C7A4, 0x1400_002E]).unwrap();
    assert_eq!(koroks, [0x040A_0000, 0x0219_A574, 0x1400_002E]);
}

#[test]
fn a_place_not_in_the_table_is_refused() {
    use port::Refused;
    assert_eq!(port().translate(&[0x0400_0000, 0x10, NOP]), Err(Refused::Unknown(0x10)));
    assert_eq!(port().translate(&[0x580F_0000, 0x03AC_DF90]), Err(Refused::Unknown(0x3AC_DF90)));
    assert_eq!(port().translate(&[0x0400_0000, 0x0068_C15C, 0x5400_0040]), Err(Refused::Cannot(0x5400_0040)));
    assert_eq!(port().translate(&[0x0400_0000]), Err(Refused::CutShort(0x0400_0000)));
}

#[test]
fn a_check_the_other_build_asks_the_other_way_round_is_always_taken() {
    // (Inf. Amiibo Usage: there a TBNZ to the refusal, here a TBZ to the scan)
    let to = |w: u32| port().translate(&[0x040A_0000, 0x01F8_7E4C, w]);
    assert_eq!(to(NOP), Ok(vec![0x040A_0000, 0x0201_9154, 0x1400_000A]));
    assert_eq!(branch(0x1400_000A, 0x0201_9154), Some(0x0201_917C));
    assert_eq!(to(0x3707_FE00), Ok(vec![0x040A_0000, 0x0201_9154, 0x3600_0140]), "the game's own put back");
    // (one asked the same way keeps its NOP: Show all Tears of the Dragon)
    assert_eq!(port().translate(&[0x040A_0000, 0x020F_D158, NOP]), Ok(vec![0x040A_0000, 0x0219_AF50, NOP]));
    // (the older place, whose NOP refuses every amiibo in both builds, is not brought over)
    assert!(port().translate(&[0x040A_0000, 0x01F8_7E08, NOP]).is_err());
}
