//! `import`: a mod in the emulators' layout (a folder with `romfs/`, `exefs/` or `cheats/`, or a patch set in
//! `exefs_patches/<name>/`, and no manifest) converted into a manifest mod, for who wants one (it plays without:
//! `code_mods::plain_code` is its code). A patch set does not play without: its files are in no `exefs/`, so the build
//! reads them only from the converted mod.
//!
//! The folder `<name>` becomes `<profile>/mods/local~<slug>/` with:
//!
//! - a `mod.toml` made for it: the id `local/<slug>` (the manifest's ids are `owner/name`, so the `local/` owner the
//!   emulator mods had, not `local.<slug>`, which the manifest reader refuses), its name the folder's, version
//!   `1.0.0`, and the permission `exefs` when it has ExeFS patches (their code is the unsafe tier's, so the player
//!   accepts it as for any mod's patches); its `romfs/` needs no permission (a manifest mod's `romfs/` is served as
//!   an emulator mod's was);
//! - its `romfs/` and `exefs/` as they were (the folder names in lower case, as a manifest mod has them). A patch
//!   set's `.ips` and `.pchtxt`, which sit in the folder itself, are copied into that `exefs/`;
//! - of a console mod's data folder (`code_mods::is_data_folder`: `contents/<title id>/<name>/Mals/...`, with a code
//!   module in `contents/<title id>/exefs` that sends the game there), its files as `romfs/`. The module and its
//!   `main.npdm` are left out, said in `notes`: the layers serve the files;
//! - not its `cheats/`: a manifest mod's cheats are not run (manifest.md: "A folder with `mod.toml` brings no code by
//!   the emulator path"), so they are left out and the result says so, as for any other file beside the three.
//!
//! The slug is the folder's name in lower case, each run of other characters written as one `-` (a run that starts
//! with `.` or `_`, as that), none at either end.

use std::path::{Path, PathBuf};

use crate::ops::OpError;
use crate::sources::MOD_MAX;

/// An emulator mod converted.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Converted {
    /// Its id, `local/<slug>`.
    pub id: String,
    /// Its name.
    pub name: String,
    /// Its folder's name in the profile's `mods/`.
    pub folder: String,
    /// Its files, `mod.toml` among them.
    pub files: Vec<(String, Vec<u8>)>,
    /// Whether it has ExeFS patches (code: a build applies them).
    pub exefs: bool,
    /// What of the folder was left out (`cheats`, other files), by their path in it.
    pub left_out: Vec<String>,
    /// What the player should know of it, in whole sentences.
    pub notes: Vec<String>,
}

/// The part every title id of Tears of the Kingdom's has (`0100F2C0115B6000` the Switch 1 game, `0400F2C0115B6001` the
/// Switch 2 Edition, their updates and add-ons).
const TITLE: &str = "f2c0115b";

/// Whether a folder's name is a title id (16 hexadecimal digits), as Atmosphere's `contents` folder has them.
#[must_use]
pub fn is_title_id(name: &str) -> bool {
    name.len() == 16 && name.bytes().all(|b| b.is_ascii_hexdigit())
}

/// Whether a folder is another game's of an SD card's `contents`.
fn other_game(name: &str) -> bool {
    is_title_id(name) && name[4..12].to_ascii_lowercase() != TITLE
}

fn fail(p: &Path, e: impl std::fmt::Display) -> OpError {
    OpError::new("failed", format!("{}: {e}", p.display()))
}

/// The emulator-layout folder's parts this converts: its top folder's name in lower case.
fn part(name: &str) -> Option<&'static str> {
    match name.to_ascii_lowercase().as_str() {
        "romfs" => Some("romfs"),
        "exefs" => Some("exefs"),
        "cheats" => Some("cheats"),
        _ => None,
    }
}

/// Whether `dir` is an emulator mod: no manifest (`mod.toml`), and a `romfs`, `exefs` or `cheats` folder (any case),
/// or a patch set (`exefs_patches/<name>/` holding `.ips` or `.pchtxt` in the folder itself).
#[must_use]
pub fn is_emulator_mod(dir: &Path) -> bool {
    if dir.join(api::manifest::file::NAME).exists() {
        return false;
    }
    if code_mods::is_data_folder(&code_mods::Fs, dir) {
        return true;
    }
    if !code_mods::data_folders(&code_mods::Fs, dir).is_empty() {
        // (the mods are the data folders: this one is one too only for what is not their module)
        let patches = code_mods::Tree::list(&code_mods::Fs, &dir.join("exefs"));
        return patches.iter().any(|(n, _)| code_mods::patch_name(n)) || dir.join("cheats").is_dir();
    }
    code_mods::is_patch_set(&code_mods::Fs, dir)
        || std::fs::read_dir(dir).is_ok_and(|r| {
            r.flatten()
                .any(|e| e.file_type().is_ok_and(|t| t.is_dir()) && part(&e.file_name().to_string_lossy()).is_some())
        })
}

/// The emulator mods at `root`: itself when it is one, and each folder in it that is one (sorted). In a mod's folder
/// only a patch set is one more: a pack with `romfs/` at its root and `atmosphere/exefs_patches/<name>/` is both.
pub fn find(root: &Path) -> Result<Vec<PathBuf>, OpError> {
    let mut found = Vec::new();
    let is_mod = is_emulator_mod(root);
    if is_mod {
        found.push(root.to_path_buf());
    }
    let mut others = Vec::new();
    // (a patch set's files, and a data folder's, are in the folder itself: nothing in it is looked for)
    if !whole(root) {
        let data = data_in(root, &mut found);
        walk(root, 1, is_mod || data, &mut found, &mut others);
    }
    found.sort();
    if found.is_empty() && !others.is_empty() {
        return Err(OpError::new(
            "not_found",
            format!(
                "{}: only mods of other games ({}). Tears of the Kingdom's are in the folder 0100F2C0115B6000",
                root.display(),
                others.join(", ")
            ),
        ));
    }
    if found.is_empty() {
        return Err(OpError::new(
            "not_found",
            format!(
                "{}: no mod in the emulators' layout (romfs, exefs, cheats, or atmosphere/exefs_patches/<name>, and no \
                 mod.toml) within {DEPTH} folders",
                root.display()
            ),
        ));
    }
    Ok(found)
}

/// Whether nothing in the mod `dir` is a mod of its own: a patch set, or a data folder.
fn whole(dir: &Path) -> bool {
    code_mods::is_patch_set(&code_mods::Fs, dir) || code_mods::is_data_folder(&code_mods::Fs, dir)
}

/// The data folders in the title's folder `dir`, each a mod: whether there are any.
fn data_in(dir: &Path, out: &mut Vec<PathBuf>) -> bool {
    let data = code_mods::data_folders(&code_mods::Fs, dir);
    out.extend(data.iter().map(|n| dir.join(n)));
    !data.is_empty()
}

/// How deep below the folder given mods are looked for: an emulator's `contents/<title id>/<name>/romfs` is at 3.
pub const DEPTH: usize = 4;

/// The emulator mods in `dir`'s folders, `depth` deep (links, dot folders and a manifest mod's folder never looked
/// in). In a mod's folder (`in_mod`) only patch sets are found, and its own `romfs/`, `exefs/` and `cheats/` are not
/// looked in. Another game's folder is not looked in: its title id goes to `others`.
fn walk(dir: &Path, depth: usize, in_mod: bool, out: &mut Vec<PathBuf>, others: &mut Vec<String>) {
    let Ok(read) = std::fs::read_dir(dir) else { return };
    for e in read.flatten() {
        let name = e.file_name().to_string_lossy().into_owned();
        if name.starts_with('.') || !e.file_type().is_ok_and(|t| t.is_dir()) || (in_mod && part(&name).is_some()) {
            continue;
        }
        if other_game(&name) {
            others.push(name);
            continue;
        }
        let p = e.path();
        let set = code_mods::is_patch_set(&code_mods::Fs, &p);
        let is_mod = is_emulator_mod(&p);
        if is_mod && (set || !in_mod) {
            out.push(p.clone());
        }
        if whole(&p) || p.join(api::manifest::file::NAME).exists() {
            continue;
        }
        let data = !in_mod && data_in(&p, out);
        if depth < DEPTH {
            walk(&p, depth + 1, in_mod || is_mod || data, out, others);
        }
    }
}

/// The slug of a folder's name, as an id's part takes it: lower case, `a`-`z`, `0`-`9`, `.`, `_`, `-`, at most 64 bytes,
/// starting and ending with a letter or a digit, no two of `.` `_` `-` together.
#[must_use]
pub fn slug(name: &str) -> String {
    let mut s = String::new();
    for c in name.chars().map(|c| c.to_ascii_lowercase()) {
        if c.is_ascii_alphanumeric() {
            s.push(c);
        } else if s.ends_with(|last: char| last.is_ascii_alphanumeric()) {
            // (only the first of a run of other characters is written)
            s.push(if matches!(c, '.' | '_') { c } else { '-' });
        }
        if s.len() == 64 {
            break;
        }
    }
    let s = s.trim_end_matches(['.', '_', '-']);
    if s.is_empty() { "mod".into() } else { s.into() }
}

/// The mod's name: `name`, or (none) its folder's.
fn name_or_folder(dir: &Path, name: Option<&str>) -> String {
    name.map_or_else(|| dir.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default(), str::to_owned)
}

/// The id [`convert`] gives the emulator mod at `dir` named `name` (none: its folder's name), reading nothing:
/// `local/<slug>`.
#[must_use]
pub fn id_of(dir: &Path, name: Option<&str>) -> String {
    format!("local/{}", slug(&name_or_folder(dir, name)))
}

/// The emulator mod at `dir` converted into a manifest mod's files, named `name` (none: its folder's name).
pub fn convert(dir: &Path, name: Option<&str>) -> Result<Converted, OpError> {
    let name = name_or_folder(dir, name);
    let slug = slug(&name);
    let id = format!("local/{slug}");
    let all = build_core::fsx::files_under(dir).map_err(|e| fail(dir, e))?;
    let set = code_mods::is_patch_set(&code_mods::Fs, dir);
    let data = code_mods::is_data_folder(&code_mods::Fs, dir);
    // (beside data folders a module is what sends the console's game to them: their notes say it is left out)
    let sends = !code_mods::data_folders(&code_mods::Fs, dir).is_empty();
    let mut files = Vec::new();
    let mut left_out = Vec::new();
    let mut total = 0u64;
    for rel in all {
        let rel_s = rel.to_string_lossy().replace('\\', "/");
        let path = dir.join(&rel);
        let (top, rest) = rel_s.split_once('/').unwrap_or((rel_s.as_str(), ""));
        let meta = std::fs::symlink_metadata(&path).map_err(|e| fail(&path, e))?;
        // (a patch set's files sit in the folder, not in exefs/: they become the manifest mod's exefs/)
        let target = if set && rest.is_empty() && meta.is_file() && code_mods::patch_name(top) {
            format!("exefs/{top}")
        } else if data && !rest.is_empty() && meta.is_file() {
            format!("romfs/{rel_s}")
        } else {
            match part(top) {
                Some("exefs") if sends && !code_mods::patch_name(rest) => continue,
                Some(p @ ("romfs" | "exefs")) if !rest.is_empty() && meta.is_file() => format!("{p}/{rest}"),
                Some("cheats") => {
                    if !left_out.iter().any(|l| l == "cheats") {
                        left_out.push("cheats".into());
                    }
                    continue;
                }
                _ => {
                    left_out.push(rel_s);
                    continue;
                }
            }
        };
        if !build_core::fsx::relative_ok(&target) || target.split('/').any(|p| p.starts_with('.')) {
            left_out.push(rel_s);
            continue;
        }
        let bytes = std::fs::read(&path).map_err(|e| fail(&path, e))?;
        total = total.saturating_add(bytes.len() as u64);
        if total > MOD_MAX {
            return Err(fail(dir, format!("more than {MOD_MAX} bytes")));
        }
        files.push((target, bytes));
    }
    let exefs = files.iter().any(|(p, _)| p.starts_with("exefs/"));
    if files.is_empty() {
        return Err(fail(
            dir,
            "it has no files the game reads (romfs) and no code patches (exefs); cheats are not run",
        ));
    }
    let notes = notes(dir, &files);
    // (a mod.toml, as mod init writes: the schema's line first, then the fields in the order a person reads them)
    let quoted = |s: &str| toml::Value::String(s.to_owned()).to_string();
    let mut text = format!(
        "{}\nid = {}\nname = {}\nversion = \"1.0.0\"\n",
        api::manifest::file::SCHEMA_LINE,
        quoted(&id),
        quoted(&name)
    );
    if exefs {
        text.push_str("permissions = [\"exefs\"]\n");
    }
    let text = text.into_bytes();
    api::manifest::parse_toml(&text, api::manifest::Reader::Player)
        .map_err(|e| fail(dir, format!("its mod.toml: {e}")))?;
    files.push((api::manifest::file::NAME.into(), text));
    files.sort_by(|a, b| a.0.as_bytes().cmp(b.0.as_bytes()));
    Ok(Converted { id, name, folder: format!("local~{slug}"), files, exefs, left_out, notes })
}

/// What a player should know of the mod at `dir` made of `files`: the console's module left out, the languages whose
/// text it replaces, the Switch 1's own files in it.
fn notes(dir: &Path, files: &[(String, Vec<u8>)]) -> Vec<String> {
    let mut out = Vec::new();
    let modules = code_mods::redirector(&code_mods::Fs, dir);
    if !modules.is_empty() {
        out.push(format!(
            "Its code module (exefs/{}) is left out: on a console it sends the game to the mod's files, which this game \
             does itself.",
            modules.join(", exefs/")
        ));
    }
    let romfs: Vec<&str> = files.iter().filter_map(|(p, _)| p.strip_prefix("romfs/")).collect();
    let mut languages: Vec<&str> = romfs
        .iter()
        .filter(|p| content::switch1::is_texts(p))
        .filter_map(|p| p.split('/').nth(1)?.split('.').next())
        .map(language)
        .collect();
    languages.sort_unstable();
    languages.dedup();
    // (a mod of every language needs no choice)
    if !languages.is_empty() && languages.len() < 10 {
        out.push(format!(
            "It replaces the game's text in {}. Its text is shown only while the game plays in {}: set Game language to \
             that.",
            languages.join(" and "),
            if languages.len() == 1 { "that language" } else { "one of these" }
        ));
    }
    // (a size table is used, whichever console it is for; the fonts are one file on both)
    let own = |p: &&&str| {
        let l = p.to_ascii_lowercase();
        content::switch1::ounce_name(p).is_some() && !l.starts_with("system/") && !l.starts_with("font/")
    };
    let n = romfs.iter().filter(own).count();
    if n > 0 {
        out.push(format!(
            "{n} of its files are in the first Switch's own format (menu layouts, effects or shaders, with .Nin_NX_NVN. in \
             their names). The Switch 2 Edition has files of its own for nearly all of these and does not read the \
             mod's, so that part of it may not show. The game's log names them."
        ));
    }
    out
}

/// A text archive's language (`USen`) as a player knows it.
fn language(code: &str) -> &str {
    match code.to_ascii_lowercase().as_str() {
        "usen" => "English (US)",
        "euen" => "English (UK)",
        "usfr" => "French (Canada)",
        "eufr" => "French (France)",
        "uses" => "Spanish (Latin America)",
        "eues" => "Spanish (Spain)",
        "eude" => "German",
        "euit" => "Italian",
        "eunl" => "Dutch",
        "euru" => "Russian",
        "jpja" => "Japanese",
        "krko" => "Korean",
        "cnzh" => "Chinese (simplified)",
        "twzh" => "Chinese (traditional)",
        "uspt" => "Portuguese (Brazil)",
        _ => code,
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::testing::Scratch;

    fn converted(s: &Scratch, name: &str) -> (Converted, api::manifest::ModManifest) {
        let c = convert(&s.path().join(name), None).unwrap();
        let m = c.files.iter().find(|(p, _)| p == "mod.toml").unwrap();
        assert!(m.1.starts_with(api::manifest::file::SCHEMA_LINE.as_bytes()), "the schema's line first");
        let manifest = api::manifest::parse_toml(&m.1, api::manifest::Reader::Player).unwrap();
        (c, manifest)
    }

    #[test]
    fn a_romfs_mod() {
        let s = Scratch::new("import-romfs");
        s.write("Green Grass/RomFS/Model/grass.bfres", "g");
        assert!(is_emulator_mod(&s.path().join("Green Grass")));
        let (c, m) = converted(&s, "Green Grass");
        assert_eq!(c.id, "local/green-grass");
        assert_eq!(m.id, "local/green-grass");
        assert!(m.permissions.is_empty() && !c.exefs);
        let paths: Vec<&str> = c.files.iter().map(|(p, _)| p.as_str()).collect();
        assert_eq!(paths, ["mod.toml", "romfs/Model/grass.bfres"]);
        assert!(paths.iter().all(|p| crate::files::ships(p)), "every file ships");
    }

    #[test]
    fn a_name_with_punctuation_gets_an_id_a_manifest_takes() {
        let long = format!("{} b", "a".repeat(63));
        let cut = "a".repeat(63);
        for (name, want) in [
            ("Fierce Deity Armor + Reskins", "fierce-deity-armor-reskins"),
            ("Armor (Red) - HD", "armor-red-hd"),
            ("_Grass_", "grass"),
            ("Grass_v1.2", "grass_v1.2"),
            (long.as_str(), cut.as_str()),
            ("+++", "mod"),
        ] {
            let s = Scratch::new("import-punctuation");
            s.write(&format!("{name}/romfs/a.bin"), "a");
            let (c, m) = converted(&s, name);
            assert_eq!(c.id, format!("local/{want}"), "{name}");
            assert_eq!(m.name, name);
        }
    }

    #[test]
    fn an_exefs_patch_mod() {
        let s = Scratch::new("import-exefs");
        s.write("60fps/exefs/0123456789abcdef.ips", "PATCHEOF");
        let (c, m) = converted(&s, "60fps");
        assert!(c.exefs);
        assert_eq!(m.permissions, [api::manifest::ManifestPermission::Plain(api::bindings::Permission::Exefs)]);
        assert!(api::manifest::permission::info("exefs").is_some_and(|i| i.is_unsafe()), "the unsafe tier's");
    }

    #[test]
    fn a_mixed_mod_leaves_its_cheats_out() {
        let s = Scratch::new("import-mixed");
        s.write("all/romfs/a.bin", "a");
        s.write("all/exefs/b.pchtxt", "@nsobid-00");
        s.write("all/cheats/0123.txt", "[inf]");
        s.write("all/readme.txt", "hi");
        let found = find(s.path()).unwrap();
        assert_eq!(found, [s.path().join("all")]);
        let (c, m) = converted(&s, "all");
        assert_eq!(m.permissions, [api::manifest::ManifestPermission::Plain(api::bindings::Permission::Exefs)]);
        assert_eq!(c.left_out, ["cheats", "readme.txt"]);
        assert_eq!(c.files.len(), 3);
        // (the converted folder hashes as its files do: what the profile's entry and trust name)
        let out = Scratch::new("import-mixed-out");
        for (p, b) in &c.files {
            out.write(p, b);
        }
        let want = crate::hash::of_files(c.files.iter().map(|(p, b)| (p.as_str(), b.as_slice())));
        assert_eq!(crate::hash::of_dir(out.path()).unwrap(), want);
    }

    #[test]
    fn mods_are_found_four_folders_deep_and_not_deeper() {
        let s = Scratch::new("import-deep");
        s.write("contents/0100F2C0115B6000/Faster Text/romfs/a.bin", "a");
        s.write("a/b/c/d/too-deep/romfs/x", "x");
        let found = find(s.path()).unwrap();
        assert_eq!(found, [s.path().join("contents/0100F2C0115B6000/Faster Text")]);
    }

    /// Atmosphere's folder of a mod whose module sends the game to a folder of the mod's own name: that folder is the
    /// mod, whichever folder of it is given; the module is left out and said; another game's folder is not looked in.
    #[test]
    fn a_consoles_data_folder_is_imported_without_its_module() {
        let s = Scratch::new("import-data");
        let title = "atmosphere/contents/0100F2C0115B6000";
        s.write(&format!("{title}/exefs/subsdk9"), "NSO0");
        s.write(&format!("{title}/exefs/main.npdm"), "META");
        s.write(&format!("{title}/Words PL/Mals/USen.Product.142.sarc.zs"), "t");
        s.write(&format!("{title}/Words PL/Mals/EUen.Product.142.sarc.zs"), "t");
        s.write(&format!("{title}/Words PL/Font/Font.Nin_NX_NVN.bfarc.zs"), "f");
        s.write("atmosphere/contents/01007EF00011E000/romfs/a", "another game");
        let data = s.path().join(title).join("Words PL");
        for from in ["", "atmosphere", title] {
            assert_eq!(find(&s.path().join(from)).unwrap(), std::slice::from_ref(&data), "{from}");
        }
        assert_eq!(find(&data).unwrap(), std::slice::from_ref(&data));
        let (c, m) = converted(&s, &format!("{title}/Words PL"));
        assert_eq!((c.id.as_str(), m.name.as_str()), ("local/words-pl", "Words PL"));
        assert!(!c.exefs && m.permissions.is_empty() && c.left_out.is_empty());
        let paths: Vec<&str> = c.files.iter().map(|(p, _)| p.as_str()).collect();
        assert_eq!(
            paths,
            [
                "mod.toml",
                "romfs/Font/Font.Nin_NX_NVN.bfarc.zs",
                "romfs/Mals/EUen.Product.142.sarc.zs",
                "romfs/Mals/USen.Product.142.sarc.zs"
            ]
        );
        assert_eq!(c.notes.len(), 2, "{:?}", c.notes);
        assert!(c.notes[0].contains("exefs/subsdk9") && c.notes[1].contains("English (UK) and English (US)"));
        let only = find(&s.path().join("atmosphere/contents/01007EF00011E000")).map(|v| v.len());
        assert_eq!(only.unwrap(), 1, "a folder given itself is taken");
        let t = Scratch::new("import-other");
        t.write("contents/01007EF00011E000/romfs/a", "a");
        assert!(find(t.path()).unwrap_err().to_string().contains("other games"));
    }

    /// Patch files beside the data folder are a mod of their own, still without the module.
    #[test]
    fn patches_beside_a_data_folder_are_their_own_mod() {
        let s = Scratch::new("import-data-patch");
        s.write("t/exefs/subsdk9", "NSO0");
        s.write("t/exefs/e0.ips", "PATCHEOF");
        s.write("t/Words/UI/LayoutArchive/A.Nin_NX_NVN.blarc.zs", "l");
        assert_eq!(find(s.path()).unwrap(), [s.path().join("t"), s.path().join("t/Words")]);
        let (c, _) = converted(&s, "t");
        assert!(c.exefs && c.files.iter().all(|(p, _)| p == "mod.toml" || p == "exefs/e0.ips"));
        let (c, _) = converted(&s, "t/Words");
        assert!(c.notes.iter().any(|n| n.starts_with("1 of its files")), "{:?}", c.notes);
    }

    #[test]
    fn a_manifest_mod_and_an_empty_folder_are_not_imported() {
        let s = Scratch::new("import-none");
        s.write("m/mod.toml", "");
        s.write("m/romfs/a", "a");
        assert!(find(s.path()).is_err());
        assert_eq!(slug("..Ünïcode Mod!"), "n-code-mod");
    }

    /// Atmosphere's `exefs_patches/<name>/`: the patch files are in the folder, with no `exefs/`. Import copies them
    /// into the manifest mod's `exefs/` and asks for `exefs`. A readme, a folder of notes, and patch files that are
    /// not in an `exefs_patches` folder are not that mod.
    #[test]
    fn a_patch_set_is_converted_into_exefs() {
        let s = Scratch::new("import-patch-set");
        let ips = b"PATCH\x00\x01\x40\x00\x01\x11EOF";
        s.write("pack/atmosphere/exefs_patches/fps/e0.ips", ips);
        s.write("pack/atmosphere/exefs_patches/fps/more.pchtxt", "@nsobid-e0\n@enabled\n00000050 22\n");
        s.write("pack/atmosphere/exefs_patches/fps/readme.txt", "x");
        s.write("pack/atmosphere/exefs_patches/notes/readme.txt", "no patch files");
        s.write("other/patches/x/e0.ips", ips);
        let set = s.path().join("pack/atmosphere/exefs_patches/fps");
        assert!(is_emulator_mod(&set));
        assert!(!is_emulator_mod(&s.path().join("pack/atmosphere/exefs_patches/notes")));
        assert!(!is_emulator_mod(&s.path().join("other/patches/x")));
        let (c, m) = converted(&s, "pack/atmosphere/exefs_patches/fps");
        assert_eq!(c.id, "local/fps");
        assert_eq!(m.name, "fps");
        assert_eq!(m.permissions, [api::manifest::ManifestPermission::Plain(api::bindings::Permission::Exefs)]);
        assert!(c.exefs);
        let got: Vec<(&str, &[u8])> = c.files.iter().map(|(p, b)| (p.as_str(), b.as_slice())).collect();
        assert!(got.iter().any(|(p, b)| *p == "exefs/e0.ips" && *b == ips));
        assert!(got.iter().any(|(p, b)| *p == "exefs/more.pchtxt" && b.starts_with(b"@nsobid-e0")));
        assert!(got.iter().any(|(p, _)| *p == "mod.toml"));
        assert_eq!(c.files.len(), 3);
        assert_eq!(c.left_out, ["readme.txt"]);
        assert!(game_files::patches::patch_files(&set).is_empty(), "the build reads exefs/, not the set itself");
    }

    /// One pack: each set is its own mod, and a `contents/<title id>/<name>/` mod beside them is too. The name's case
    /// does not matter. A set whose name starts with `_` is still found, as any other emulator folder is.
    #[test]
    fn several_sets_in_one_pack_and_a_contents_mod_beside_them() {
        let s = Scratch::new("import-pack");
        s.write("pack/atmosphere/exefs_patches/fps/e0.ips", "PATCHEOF");
        s.write("pack/atmosphere/exefs_patches/hud/a.pchtxt", "@nsobid-e0\n");
        s.write("pack/atmosphere/exefs_patches/_off/e0.ips", "PATCHEOF");
        s.write("Upper/ATMOSPHERE/EXEFS_PATCHES/Cap/E0.IPS", "PATCHEOF");
        s.write("contents/0100F2C0115B6000/Faster Text/romfs/a.bin", "a");
        s.write("other/patches/x/e0.ips", "PATCHEOF");
        s.write("pack/atmosphere/exefs_patches/notes/readme.txt", "no");
        let found = find(s.path()).unwrap();
        let rels: Vec<String> =
            found.iter().map(|p| p.strip_prefix(s.path()).unwrap().to_string_lossy().replace('\\', "/")).collect();
        assert_eq!(
            rels,
            [
                "Upper/ATMOSPHERE/EXEFS_PATCHES/Cap",
                "contents/0100F2C0115B6000/Faster Text",
                "pack/atmosphere/exefs_patches/_off",
                "pack/atmosphere/exefs_patches/fps",
                "pack/atmosphere/exefs_patches/hud",
            ]
        );
        let grass = convert(&s.path().join("contents/0100F2C0115B6000/Faster Text"), None).unwrap();
        assert!(!grass.exefs && grass.files.iter().any(|(p, _)| p == "romfs/a.bin"));
        let cap = convert(&s.path().join("Upper/ATMOSPHERE/EXEFS_PATCHES/Cap"), None).unwrap();
        assert_eq!(cap.id, "local/cap");
        assert!(cap.files.iter().any(|(p, b)| p == "exefs/E0.IPS" && b == b"PATCHEOF"));
    }

    /// The files import wrote are what `patches::collect` reads: named under `exefs/`, classified against main.
    #[test]
    fn a_converted_set_is_found_by_patches_collect() {
        let s = Scratch::new("import-collect");
        let ips = b"PATCH\x00\x01\x40\x00\x01\x11EOF";
        // (a pchtxt offset counts the NSO header, as an IPS offset does, unless @flag offset_shift adds it back)
        let pchtxt = b"@nsobid-e0\n@flag offset_shift 0x100\n@enabled\n00000050 22\n";
        s.write("exefs_patches/fps/e0.ips", ips);
        s.write("exefs_patches/fps/more.pchtxt", pchtxt);
        s.write("exefs_patches/fps/readme.txt", "x");
        let c = convert(&s.path().join("exefs_patches/fps"), None).unwrap();
        let out = Scratch::new("import-collect-out");
        for (p, b) in &c.files {
            out.write(p, b);
        }
        let nso = bare_main();
        let mut said = Vec::new();
        let files = game_files::patches::collect(
            &nso,
            &[("local/fps".into(), out.path().to_path_buf(), true)],
            |_| Ok(()),
            &mut |l| said.push(l),
        )
        .unwrap();
        assert_eq!(files.len(), 2);
        assert_eq!(files[0].file, "e0.ips");
        assert_eq!(files[0].kind, game_files::patches::Kind::Code);
        assert_eq!(files[0].writes, [(0x40, 0x11)]);
        assert_eq!(files[1].file, "more.pchtxt");
        assert_eq!(files[1].kind, game_files::patches::Kind::Code);
        assert_eq!(files[1].writes, [(0x50, 0x22)]);
        assert_eq!(files[0].hash, format!("{:08x}", game_files::patches::fnv32(ips)));
        assert_eq!(files[0].mod_name, "local/fps");
        assert!(said.iter().any(|l| l.contains("local/fps/exefs/e0.ips")), "{said:?}");
        let list = game_files::patches::list_text(&files);
        assert!(
            list.contains(&format!("local/fps\te0.ips\t{:08x}\tcode\t", game_files::patches::fnv32(ips))),
            "{list}"
        );
    }

    /// A main large enough for the two writes above, and empty everywhere else (a write of a new byte is code).
    fn bare_main() -> game_files::nso::Nso {
        use game_files::nso::{Nso, Segment};
        Nso {
            name: "main".into(),
            build_id: "e0".into(),
            bss_size: 0,
            segments: [
                Segment { name: ".text", offset: 0, size: 0x80 },
                Segment { name: ".rodata", offset: 0x80, size: 0x80 },
                Segment { name: ".data", offset: 0x100, size: 0 },
            ],
            image: vec![0u8; 0x100],
            mod0: 0,
            bss: (0x100, 0x100),
            dynamic: std::collections::BTreeMap::new(),
            symbols: Vec::new(),
            relocs: Vec::new(),
            eh_funcs: Vec::new(),
        }
    }
}
