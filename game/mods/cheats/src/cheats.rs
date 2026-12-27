//! The cheats of the mods that were on at the start: found in each mod's `cheats` folder, listed for the Mods tab,
//! switched by key, and run each frame the game presents.

use std::collections::{BTreeMap, HashMap};
use std::fmt;

use crate::error::CheatError;
use crate::memory::{Buttons, Memory};
use crate::program::{Program, Unsupported};
use crate::vm::{RunEnd, Vm};
use cheat_code::table::What;
use cheat_code::{SwitchKey, Table, parse};

/// The largest cheat file read, in bytes.
pub const MAX_FILE_BYTES: usize = 4 << 20;

/// The frames the game presents before the cheats first run (what the game sets up in its first frames is not there
/// yet): they run from the 60th on.
pub const WARM_UP_FRAMES: u32 = 60;

/// The game's build id, whose first 8 bytes name its cheat file.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub struct BuildId([u8; 8]);

impl BuildId {
    /// The build id of its first 8 bytes (a build id is 32 bytes; the rest do not count).
    pub fn from_bytes(bytes: &[u8]) -> Result<Self, CheatError> {
        bytes
            .get(..8)
            .and_then(|b| <[u8; 8]>::try_from(b).ok())
            .map(Self)
            .ok_or_else(|| CheatError::BadBuildId(format!("{bytes:02x?}")))
    }

    /// The build id of its first 16 hex digits (either case).
    pub fn from_hex(hex: &str) -> Result<Self, CheatError> {
        let digits = hex.as_bytes().get(..16).filter(|d| d.iter().all(u8::is_ascii_hexdigit));
        let Some(digits) = digits else { return Err(CheatError::BadBuildId(hex.to_owned())) };
        let value = |d: u8| match d {
            b'0'..=b'9' => d - b'0',
            _ => (d | 0x20) - b'a' + 10,
        };
        let mut out = [0u8; 8];
        for (byte, &[hi, lo]) in out.iter_mut().zip(digits.as_chunks::<2>().0) {
            *byte = (value(hi) << 4) | value(lo);
        }
        Ok(Self(out))
    }

    /// The table that brings another build's cheat files to this one, if there is one.
    #[must_use]
    pub fn port(&self) -> Option<&'static cheat_code::Port> {
        cheat_code::port::for_build(self.file_name().get(..16)?)
    }

    /// The cheat file's name: the 16 hex digits in capitals and `.txt` (`E0F3CCFAF50065AE.txt`).
    #[must_use]
    pub fn file_name(&self) -> String {
        let mut name: String = self.0.iter().map(|b| format!("{b:02X}")).collect();
        name.push_str(".txt");
        name
    }
}

/// Where the cheat files are: the mods that were on at the start, and their `cheats` folders.
pub trait CheatSource {
    /// The folder names of the mods that were on at the start, in the mod list's order.
    fn mods(&self) -> Vec<String>;
    /// The names of the files in the mod's `cheats` folder; `None` when it has none.
    fn cheat_files(&self, mod_folder: &str) -> Option<Vec<String>>;
    /// The bytes of the file `file` of the mod's `cheats` folder.
    fn read(&self, mod_folder: &str, file: &str) -> Result<Vec<u8>, CheatError>;
}

/// Where the cheats' switches are kept, with the mods' own (`mods.json`'s `"cheats"`).
pub trait SwitchStore {
    /// The switch kept under `key`, `None` when none is.
    fn get(&self, key: &str) -> Option<bool>;
    /// Keeps the switch `on` under `key`.
    fn set(&mut self, key: &str, on: bool);
}

impl SwitchStore for BTreeMap<String, bool> {
    fn get(&self, key: &str) -> Option<bool> {
        BTreeMap::get(self, key).copied()
    }

    fn set(&mut self, key: &str, on: bool) {
        self.insert(key.to_owned(), on);
    }
}

impl SwitchStore for HashMap<String, bool> {
    fn get(&self, key: &str) -> Option<bool> {
        HashMap::get(self, key).copied()
    }

    fn set(&mut self, key: &str, on: bool) {
        self.insert(key.to_owned(), on);
    }
}

/// What a cheat is, as the Mods tab lists it.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum CheatKind {
    /// A section's title: no opcodes (or only an end), no switch.
    Heading,
    /// A cheat with a switch.
    Data,
    /// A master cheat, `{name}`: always on.
    Master,
    /// A cheat with a switch that changes the game's code: the build compiled it in behind a flag.
    Code,
    /// One the VM cannot run, and why.
    Unsupported(Unsupported),
}

impl CheatKind {
    /// The kind's number in the Mods tab's list (`MKWVK_CHEAT_*`: 0 heading, 1 data, 2 master, 3 not supported).
    #[must_use]
    pub const fn number(&self) -> u8 {
        match self {
            Self::Heading => 0,
            // (the list shows a switch for either)
            Self::Data | Self::Code => 1,
            Self::Master => 2,
            Self::Unsupported(_) => 3,
        }
    }

    const fn describe(&self) -> &'static str {
        match self {
            Self::Heading => "a heading",
            Self::Data | Self::Code => "a cheat",
            Self::Master => "a master cheat",
            Self::Unsupported(_) => "not supported",
        }
    }
}

/// One cheat of a mod's file.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Cheat {
    name: String,
    mod_folder: String,
    key: SwitchKey,
    kind: CheatKind,
    on: bool,
    /// Its mod is switched on ([`Cheats::set_mod_on`]).
    mod_on: bool,
    program: Program,
    /// The flag of one that changes the game's code, and the buttons that must be held for it (0: none).
    flag: Option<(u16, u32)>,
}

impl Cheat {
    /// Its name.
    #[must_use]
    pub fn name(&self) -> &str {
        &self.name
    }

    /// The folder name of its mod.
    #[must_use]
    pub fn mod_folder(&self) -> &str {
        &self.mod_folder
    }

    /// Its switch key.
    #[must_use]
    pub const fn key(&self) -> &SwitchKey {
        &self.key
    }

    /// What it is.
    #[must_use]
    pub const fn kind(&self) -> &CheatKind {
        &self.kind
    }

    /// It runs: a master cheat, or one switched on.
    #[must_use]
    pub const fn is_on(&self) -> bool {
        self.on
    }
}

/// A mod's cheat file read.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct FileRead {
    /// The mod's folder name.
    pub mod_folder: String,
    /// The file's name, as the folder has it.
    pub file: String,
    /// Its cheats, headings included.
    pub cheats: usize,
    /// The other version of the game it was made for, when it is not this one's.
    pub from: Option<&'static str>,
}

/// What was found at the start, for the log and the Mods tab. Logging it is the caller's choice.
#[derive(Debug, Clone, PartialEq, Eq, Default)]
pub struct LoadReport {
    /// The file name looked for.
    pub file_name: String,
    /// Each file read, in the mod list's order.
    pub files: Vec<FileRead>,
    /// The mods with a `cheats` folder but no file of this game version.
    pub missing: Vec<String>,
    /// The files that could not be read.
    pub errors: Vec<CheatError>,
}

/// How many cheats of each kind there are, and how many are on.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub struct Counts {
    /// Data cheats.
    pub data: usize,
    /// Cheats that change the game's code.
    pub code: usize,
    /// Master cheats.
    pub master: usize,
    /// Headings.
    pub headings: usize,
    /// Cheats not supported.
    pub unsupported: usize,
    /// Cheats on (master ones included).
    pub on: usize,
}

/// The cheats of the mods that were on at the start, the VM that runs them and its frames.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Cheats {
    cheats: Vec<Cheat>,
    vm: Vm,
    frames: u32,
}

impl Cheats {
    /// The cheats of `source`'s mods for the game `build`, each switch as `switches` keeps it (off when it keeps
    /// none). `main_code_len` is the size of the main module's code: a cheat that stores into it must be one of
    /// `built`, the cheats this build compiled in. A mod with no file of this build may have one of a build whose
    /// cheats can be brought over ([`BuildId::port`]).
    pub fn load(
        source: &impl CheatSource,
        build: &BuildId,
        main_code_len: u64,
        built: &Table,
        switches: &impl SwitchStore,
    ) -> (Self, LoadReport) {
        let file_name = build.file_name();
        let mut report = LoadReport { file_name: file_name.clone(), ..LoadReport::default() };
        let mut cheats = Vec::new();
        for mod_folder in source.mods() {
            let Some(files) = source.cheat_files(&mod_folder) else { continue };
            let named = |name: &str| files.iter().find(|f| f.eq_ignore_ascii_case(name)).cloned();
            let own = named(&file_name).map(|f| (f, None));
            let Some((file, port)) = own.or_else(|| build.port().and_then(|p| Some((named(&p.file_name())?, Some(p)))))
            else {
                report.missing.push(mod_folder);
                continue;
            };
            let text = match source.read(&mod_folder, &file) {
                Ok(text) if text.len() > MAX_FILE_BYTES => {
                    report.errors.push(CheatError::TooLarge { mod_folder, file, size: text.len() });
                    continue;
                }
                Ok(text) => text,
                Err(e) => {
                    report.errors.push(e);
                    continue;
                }
            };
            let before = cheats.len();
            for parsed in parse(&text, &mod_folder) {
                let words = match port.map(|p| p.translate(&parsed.words)) {
                    Some(translated) => translated.map_err(Unsupported::NotPorted),
                    None => Ok(parsed.words),
                };
                let decoded = words.and_then(|w| match Program::decode(&w, main_code_len) {
                    Err(Unsupported::WritesCode) => flag_of(&w, built).map(|f| (Program::default(), Some(f))),
                    other => other.map(|p| (p, None)),
                });
                let (flag, decoded) = match decoded {
                    Ok((program, flag)) => (flag, Ok(program)),
                    Err(why) => (None, Err(why)),
                };
                let (kind, program) = match decoded {
                    Err(why) => (CheatKind::Unsupported(why), Program::default()),
                    Ok(program) if flag.is_none() && program.is_heading() => (CheatKind::Heading, program),
                    Ok(program) if parsed.master => (CheatKind::Master, program),
                    Ok(program) if flag.is_some() => (CheatKind::Code, program),
                    Ok(program) => (CheatKind::Data, program),
                };
                let on = match kind {
                    CheatKind::Master => true,
                    CheatKind::Data | CheatKind::Code => switches.get(parsed.key.as_str()).unwrap_or(false),
                    CheatKind::Heading | CheatKind::Unsupported(_) => false,
                };
                cheats.push(Cheat {
                    name: parsed.name,
                    mod_folder: mod_folder.clone(),
                    key: parsed.key,
                    kind,
                    on,
                    mod_on: true,
                    program,
                    flag,
                });
            }
            report.files.push(FileRead { mod_folder, file, cheats: cheats.len() - before, from: port.map(|p| p.name) });
        }
        (Self { cheats, vm: Vm::new(), frames: 0 }, report)
    }

    /// Every cheat, in the mod list's order and each file's.
    #[must_use]
    pub fn cheats(&self) -> &[Cheat] {
        &self.cheats
    }

    /// The cheat whose switch key is `key`.
    #[must_use]
    pub fn get(&self, key: &str) -> Option<&Cheat> {
        self.cheats.iter().find(|c| c.key.as_str() == key)
    }

    /// The cheats of each kind, and how many are on.
    #[must_use]
    pub fn counts(&self) -> Counts {
        let mut counts = Counts::default();
        for c in &self.cheats {
            match c.kind {
                CheatKind::Heading => counts.headings += 1,
                CheatKind::Data => counts.data += 1,
                CheatKind::Code => counts.code += 1,
                CheatKind::Master => counts.master += 1,
                CheatKind::Unsupported(_) => counts.unsupported += 1,
            }
            counts.on += usize::from(c.on);
        }
        counts
    }

    /// Switches the cheat `key` on or off, at once, and keeps its switch in `switches`.
    pub fn set(&mut self, key: &str, on: bool, switches: &mut impl SwitchStore) -> Result<&Cheat, CheatError> {
        let cheat = self
            .cheats
            .iter_mut()
            .find(|c| c.key.as_str() == key)
            .ok_or_else(|| CheatError::UnknownCheat(key.into()))?;
        if !matches!(cheat.kind, CheatKind::Data | CheatKind::Code) {
            return Err(CheatError::NotSwitchable { key: key.to_owned(), kind: cheat.kind.describe() });
        }
        cheat.on = on;
        switches.set(key, on);
        Ok(cheat)
    }

    /// Each flag of the cheats that change the game's code, and whether it is on with the buttons `held`: while any
    /// cheat with it is on and has its buttons held.
    #[must_use]
    pub fn flags(&self, held: u64) -> BTreeMap<u16, bool> {
        let mut out = BTreeMap::new();
        for c in &self.cheats {
            if let Some((flag, buttons)) = c.flag {
                let buttons = u64::from(buttons);
                *out.entry(flag).or_insert(false) |= c.on && c.mod_on && held & buttons == buttons;
            }
        }
        out
    }

    /// The built-in cheats of `build` (`cheat_code::builtin`), all off: the Insert menu's Cheats tab switches them
    /// ([`Self::set_row`]). Without those the build of the game does not have, each logged.
    #[must_use]
    pub fn builtin(build: &BuildId, main_code_len: u64, built: &Table) -> Self {
        struct Own<'a>(&'a str, String);
        impl CheatSource for Own<'_> {
            fn mods(&self) -> Vec<String> {
                vec!["built-in".into()]
            }
            fn cheat_files(&self, _: &str) -> Option<Vec<String>> {
                Some(vec![self.0.into()])
            }
            fn read(&self, _: &str, _: &str) -> Result<Vec<u8>, CheatError> {
                Ok(self.1.clone().into_bytes())
            }
        }
        let name = build.file_name();
        let text = cheat_code::builtin::text(&name).unwrap_or_default();
        let (mut cheats, _) = Self::load(&Own(&name, text), build, main_code_len, built, &BTreeMap::new());
        cheats.cheats.retain(|c| {
            if let CheatKind::Unsupported(why) = &c.kind {
                host_sys::log::warn(&format!("cheats: {}: {why}", c.name));
            }
            matches!(c.kind, CheatKind::Data | CheatKind::Code)
        });
        cheats
    }

    /// The built-in cheats of the menu's row `row` as it says: those of `value` on, the row's others off. A data cheat
    /// switched off runs once more over `mem` with no button held, which puts back what it changed.
    pub fn set_row(&mut self, row: &str, value: i64, mem: &mut impl Memory) {
        for c in &mut self.cheats {
            let Some((_, of)) = c.name.split_once('=').filter(|(r, _)| *r == row) else { continue };
            let on = of.parse() == Ok(value);
            if c.on && !on && c.flag.is_none() {
                let _ = self.vm.run(&c.program, mem, 0);
            }
            c.on = on;
        }
    }

    /// Says whether the mod that brings the cheat at `index` is switched on: none of its cheats runs while it is not,
    /// and each one's own switch stays as it is.
    pub fn set_mod_on(&mut self, index: usize, on: bool) {
        if let Some(c) = self.cheats.get_mut(index) {
            c.mod_on = on;
        }
    }

    /// Whether any cheat runs.
    #[must_use]
    pub fn any_on(&self) -> bool {
        self.cheats.iter().any(|c| c.on && c.mod_on)
    }

    /// The VM, for its static registers.
    #[must_use]
    pub const fn vm(&self) -> &Vm {
        &self.vm
    }

    /// The VM, to set its static registers.
    pub const fn vm_mut(&mut self) -> &mut Vm {
        &mut self.vm
    }

    /// A frame the game presents: every cheat that is on, run once over `mem`, in the list's order, from the
    /// [`WARM_UP_FRAMES`]-th frame with a cheat on. The cheats run and how each run ended.
    pub fn frame(&mut self, mem: &mut impl Memory, buttons: &impl Buttons) -> Vec<(&SwitchKey, RunEnd)> {
        if !self.any_on() {
            return Vec::new();
        }
        self.frames = self.frames.saturating_add(1);
        if self.frames < WARM_UP_FRAMES {
            return Vec::new();
        }
        let held = buttons.held();
        let vm = &mut self.vm;
        self.cheats
            .iter()
            .filter(|c| c.on && c.mod_on && c.flag.is_none())
            .map(|c| (&c.key, vm.run(&c.program, mem, held)))
            .collect()
    }
}

/// The flag and buttons of the cheat of `words`, which changes the game's code, or why this build has none for it.
fn flag_of(words: &[u32], built: &Table) -> Result<(u16, u32), Unsupported> {
    match built.get(cheat_code::content(words)).map(|c| &c.what) {
        Some(What::Built { flag, buttons, .. }) => Ok((*flag, *buttons)),
        Some(What::Restore) => Err(Unsupported::Restore),
        Some(What::Left(why)) => Err(Unsupported::NotBuilt(why.clone())),
        None => Err(Unsupported::WritesCode),
    }
}

/// The report logged: a line for each mod with no file, each file not read, each cheat not supported,
/// and the summary.
pub struct LogLines<'a> {
    report: &'a LoadReport,
    cheats: &'a Cheats,
}

impl LoadReport {
    /// The lines to log for this report and `cheats` (the ones it loaded).
    #[must_use]
    pub const fn log_lines<'a>(&'a self, cheats: &'a Cheats) -> LogLines<'a> {
        LogLines { report: self, cheats }
    }
}

impl fmt::Display for LogLines<'_> {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        let file = &self.report.file_name;
        for m in &self.report.missing {
            writeln!(f, "cheats: {m}: no {file} in its cheats folder (the cheats of this game version)")?;
        }
        for e in &self.report.errors {
            writeln!(f, "cheats: {e}")?;
        }
        for r in &self.report.files {
            if let Some(from) = r.from {
                writeln!(f, "cheats: {}: {} is made for {from}: its cheats brought over", r.mod_folder, r.file)?;
            }
        }
        for c in &self.cheats.cheats {
            if let CheatKind::Unsupported(why) = &c.kind {
                writeln!(f, "cheats: {}/{}: not supported: {why}", c.mod_folder, c.name)?;
            }
        }
        if !self.report.files.is_empty() {
            let n = self.cheats.counts();
            writeln!(
                f,
                "cheats: {file} in {} mods: {} cheats, {} on; {} data, {} code, {} master, {} headings, {} not supported",
                self.report.files.len(),
                self.cheats.cheats.len(),
                n.on,
                n.data,
                n.code,
                n.master,
                n.headings,
                n.unsupported
            )?;
        }
        Ok(())
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::vm::tests::{CODE_LEN, Fake, HEAP};

    /// A mod's `cheats` folder: each file's name and bytes; `None` when it has none.
    type CheatFolder = Option<Vec<(String, Vec<u8>)>>;

    /// Mods and their cheats folders' files, by name.
    #[derive(Default)]
    struct Source {
        mods: Vec<(String, CheatFolder)>,
    }

    impl Source {
        fn with(mut self, folder: &str, files: Option<&[(&str, &str)]>) -> Self {
            let files = files.map(|fs| fs.iter().map(|(n, t)| ((*n).to_owned(), t.as_bytes().to_vec())).collect());
            self.mods.push((folder.to_owned(), files));
            self
        }
    }

    impl CheatSource for Source {
        fn mods(&self) -> Vec<String> {
            self.mods.iter().map(|(m, _)| m.clone()).collect()
        }

        fn cheat_files(&self, mod_folder: &str) -> Option<Vec<String>> {
            let (_, files) = self.mods.iter().find(|(m, _)| m == mod_folder)?;
            Some(files.as_ref()?.iter().map(|(n, _)| n.clone()).collect())
        }

        fn read(&self, mod_folder: &str, file: &str) -> Result<Vec<u8>, CheatError> {
            self.mods
                .iter()
                .find(|(m, _)| m == mod_folder)
                .and_then(|(_, fs)| fs.as_ref()?.iter().find(|(n, _)| n == file))
                .map(|(_, t)| t.clone())
                .ok_or_else(|| CheatError::Read {
                    mod_folder: mod_folder.into(),
                    file: file.into(),
                    why: "gone".into(),
                })
        }
    }

    const BUILD: &str = "e0f3ccfaf50065ae0000000000000000";

    const FILE: &str = concat!(
        "[Section]\n",
        "{Master}\n04100000 00000010 00000001\n",
        "[Ten Rupees]\n04100000 00000014 0000000A\n",
        "[Code Patch]\n04000000 00000010 00000000\n",
        "[Unknown]\nC4000000 00000000 00000000\n",
    );

    fn load(source: &Source, switches: &BTreeMap<String, bool>) -> (Cheats, LoadReport) {
        Cheats::load(source, &BuildId::from_hex(BUILD).expect("hex"), CODE_LEN, &Table::default(), switches)
    }

    #[test]
    fn a_build_id_names_its_file() {
        assert_eq!(BuildId::from_hex(BUILD).expect("hex").file_name(), "E0F3CCFAF50065AE.txt");
        assert_eq!(
            BuildId::from_bytes(&[0xE0, 0xF3, 0xCC, 0xFA, 0xF5, 0x00, 0x65, 0xAE, 1, 2]).expect("bytes").file_name(),
            "E0F3CCFAF50065AE.txt"
        );
        assert_eq!(BuildId::from_hex("e0f3").map_err(|e| e.code()), Err("cheats.bad_build_id"));
        assert_eq!(BuildId::from_hex("e0f3ccfaf50065ag").map_err(|e| e.code()), Err("cheats.bad_build_id"));
        assert!(BuildId::from_bytes(&[1, 2, 3]).is_err());
    }

    #[test]
    fn files_are_found_per_mod_whatever_their_case() {
        let source = Source::default()
            .with("Rupees", Some(&[("readme.txt", "x"), ("e0f3ccfaf50065ae.TXT", FILE)]))
            .with("NoFolder", None)
            .with("OtherVersion", Some(&[("0000000000000000.txt", "[A]\n")]));
        let (cheats, report) = load(&source, &BTreeMap::new());
        assert_eq!(report.file_name, "E0F3CCFAF50065AE.txt");
        assert_eq!(
            report.files,
            [FileRead { mod_folder: "Rupees".into(), file: "e0f3ccfaf50065ae.TXT".into(), cheats: 5, from: None }]
        );
        assert_eq!(report.missing, ["OtherVersion"]);
        let kinds: Vec<u8> = cheats.cheats().iter().map(|c| c.kind().number()).collect();
        assert_eq!(kinds, [0, 2, 1, 3, 3]);
        assert_eq!(cheats.cheats()[3].kind(), &CheatKind::Unsupported(Unsupported::WritesCode));
        assert_eq!(
            cheats.counts(),
            Counts { data: 1, code: 0, master: 1, headings: 1, unsupported: 2, on: 1 },
            "the master cheat is on, the data cheat off until switched"
        );
        let log = report.log_lines(&cheats).to_string();
        assert!(log.contains("cheats: OtherVersion: no E0F3CCFAF50065AE.txt in its cheats folder"));
        assert!(log.contains("cheats: Rupees/Code Patch: not supported: it changes the game's code"));
        assert!(log.contains("cheats: Rupees/Unknown: not supported: opcode C4000000 is not supported"));
        assert!(log.contains("in 1 mods: 5 cheats, 1 on; 1 data, 0 code, 1 master, 1 headings, 2 not supported"));
    }

    #[test]
    fn a_1_4_3_file_runs_on_the_switch_2_edition_with_its_code_cheats_behind_flags() {
        use cheat_code::table::{Cheat, What};
        let text = concat!(
            "[Time Stop]\n040A0000 0068C15C D503201F\n",
            "[Time FF (hold)]\n80000010\n040A0000 0068C15C 1E27D009\n21000000\n040A0000 0068C15C BD403E69\n20000000\n",
            "[Time Resume]\n040A0000 0068C15C BD403E69\n",
            "[New Cheat]\n040A0000 0068C15C 1E2E1009\n",
            "[Elsewhere]\n040A0000 00000010 D503201F\n",
            "[Moon Jump]\n580F0000 03AD99B8\n",
        );
        let port = cheat_code::port::for_build("6FC84352F8FF2990").expect("a table");
        let entry = |t: &[u32], what: What| Cheat {
            content: cheat_code::content(&port.translate(t).expect("translates")),
            name: String::new(),
            what,
        };
        let held = [
            0x8000_0010,
            0x040A_0000,
            0x68_C15C,
            0x1E27_D009,
            0x2100_0000,
            0x040A_0000,
            0x68_C15C,
            0xBD40_3E69,
            0x2000_0000,
        ];
        let built = Table {
            cheats: vec![
                entry(&[0x040A_0000, 0x68_C15C, 0xD503_201F], What::Built { flag: 0, buttons: 0, sites: Vec::new() }),
                entry(&held, What::Built { flag: 1, buttons: 0x10, sites: Vec::new() }),
                entry(&[0x040A_0000, 0x68_C15C, 0xBD40_3E69], What::Restore),
            ],
        };
        let source = Source::default().with("Mine", Some(&[("277178b7dba1b6d4.txt", text)]));
        let build = BuildId::from_hex("6fc84352f8ff29908d3e708f11be183a").expect("hex");
        let mut switches = BTreeMap::new();
        let (mut cheats, report) = Cheats::load(&source, &build, 0x2C9_B3A0, &built, &switches);
        assert_eq!(report.files[0].from, Some("1.4.3 (Nintendo Switch)"));
        let kinds: Vec<&CheatKind> = cheats.cheats().iter().map(super::Cheat::kind).collect();
        assert_eq!(kinds[..2], [&CheatKind::Code, &CheatKind::Code]);
        assert_eq!(kinds[2], &CheatKind::Unsupported(Unsupported::Restore));
        assert_eq!(kinds[3], &CheatKind::Unsupported(Unsupported::WritesCode), "added since the build");
        assert!(matches!(kinds[4], CheatKind::Unsupported(Unsupported::NotPorted(_))));
        assert_eq!(kinds[5], &CheatKind::Data);
        assert_eq!(cheats.flags(0x10), BTreeMap::from([(0, false), (1, false)]), "none is on yet");
        let keys: Vec<String> = cheats.cheats()[..2].iter().map(|c| c.key().as_str().to_owned()).collect();
        for k in &keys {
            cheats.set(k, true, &mut switches).expect("switches");
        }
        assert_eq!(cheats.flags(0), BTreeMap::from([(0, true), (1, false)]), "its button is not held");
        assert_eq!(cheats.flags(0x30), BTreeMap::from([(0, true), (1, true)]));
        cheats.set_mod_on(0, false);
        assert_eq!(cheats.flags(0x30), BTreeMap::from([(0, false), (1, true)]), "its mod switched off");
    }

    #[test]
    fn a_file_too_large_or_unread_is_reported() {
        let big = "[A]\n".repeat(MAX_FILE_BYTES / 4 + 1);
        let source = Source::default().with("Big", Some(&[("E0F3CCFAF50065AE.txt", big.as_str())]));
        let (cheats, report) = load(&source, &BTreeMap::new());
        assert!(cheats.cheats().is_empty());
        assert_eq!(report.errors.iter().map(CheatError::code).collect::<Vec<_>>(), ["cheats.too_large"]);
    }

    #[test]
    fn switches_are_kept_and_only_data_cheats_switch() {
        let source = Source::default().with("Rupees", Some(&[("E0F3CCFAF50065AE.txt", FILE)]));
        let ten = SwitchKey::new("Rupees", b"Ten Rupees", 1);
        let mut switches = BTreeMap::from([(ten.as_str().to_owned(), true)]);
        let (mut cheats, _) = load(&source, &switches);
        assert!(cheats.get(ten.as_str()).expect("listed").is_on(), "on as kept");
        assert!(!cheats.set(ten.as_str(), false, &mut switches).expect("switches").is_on());
        assert_eq!(switches.get(ten.as_str()), Some(&false));
        let master = SwitchKey::new("Rupees", b"Master", 1);
        let refused = cheats.set(master.as_str(), false, &mut switches).map_err(|e| e.code()).err();
        assert_eq!(refused, Some("cheats.not_switchable"));
        let refused = cheats.set("cheat_00000000", true, &mut switches).map_err(|e| e.code()).err();
        assert_eq!(refused, Some("cheats.unknown_cheat"));
    }

    #[test]
    fn the_cheats_on_run_each_frame_after_the_warm_up() {
        let source = Source::default().with("Rupees", Some(&[("E0F3CCFAF50065AE.txt", FILE)]));
        let mut switches = BTreeMap::new();
        let (mut cheats, _) = load(&source, &switches);
        let mut mem = Fake::default();
        for _ in 1..WARM_UP_FRAMES {
            assert!(cheats.frame(&mut mem, &0u64).is_empty());
        }
        assert_eq!(mem.writes, 0);
        let ran = cheats.frame(&mut mem, &0u64);
        assert_eq!(ran.len(), 1, "the master cheat");
        assert_eq!(ran[0].1, RunEnd::Done);
        assert_eq!(mem.get(HEAP + 0x10, 4), 1);
        assert_eq!(mem.get(HEAP + 0x14, 4), 0);
        let ten = SwitchKey::new("Rupees", b"Ten Rupees", 1);
        cheats.set(ten.as_str(), true, &mut switches).expect("switches");
        assert_eq!(cheats.frame(&mut mem, &0u64).len(), 2);
        assert_eq!(mem.get(HEAP + 0x14, 4), 10);
    }

    /// The cheats of a mod switched off do not run, a master one neither, and another mod's go on; switched on again,
    /// those left on are on again. (Longshot's #4539)
    #[test]
    fn a_mod_switched_off_runs_none_of_its_cheats() {
        let other = "{Master}\n04100000 00000020 00000005\n";
        let source = Source::default()
            .with("Rupees", Some(&[("E0F3CCFAF50065AE.txt", FILE)]))
            .with("Other", Some(&[("E0F3CCFAF50065AE.txt", other)]));
        let ten = SwitchKey::new("Rupees", b"Ten Rupees", 1);
        let (mut cheats, _) = load(&source, &BTreeMap::from([(ten.as_str().to_owned(), true)]));
        let rupees = |cheats: &mut Cheats, on| (0..5).for_each(|i| cheats.set_mod_on(i, on));
        let mut mem = Fake::default();
        rupees(&mut cheats, false);
        for _ in 0..WARM_UP_FRAMES {
            cheats.frame(&mut mem, &0u64);
        }
        let held = |mem: &Fake| [0x10, 0x14, 0x20].map(|at| mem.get(HEAP + at, 4));
        assert_eq!(held(&mem), [0, 0, 5], "the other mod's alone");
        assert!(cheats.get(ten.as_str()).expect("listed").is_on(), "its own switch stays");
        rupees(&mut cheats, true);
        cheats.frame(&mut mem, &0u64);
        assert_eq!(held(&mem), [1, 10, 5]);
        rupees(&mut cheats, false);
        cheats.set_mod_on(5, false);
        assert!(!cheats.any_on(), "both off: nothing runs");
    }
}
