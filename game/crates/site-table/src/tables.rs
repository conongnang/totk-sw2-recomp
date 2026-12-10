//! The repository's site tables (`game`), each owner's in a file of its own, all in the one format
//! ([`crate::table`]): the core's sites and named locations (`sites/sites.toml`) and each built-in mod's
//! (`mods/<name>/sites.toml`), each site with where it is in each supported build (`builds.<id>`), and what the host
//! gives the sites, read from them ([`Tables::host`]).
//!
//! [`load`] reads a build's sites: every file's rows as the build has them, the core's first, then each mod's by its
//! folder's name (the order of several hooks at one instruction), checked whole. A site with no entry for the build
//! is found by its signature when it has one (the lifter's search: [`Site::located`] is false). A required site with
//! neither is the build's to judge: the core's makes the build one the tables do not support (`None`, nothing placed)
//! when no site of the core's names the build, and stops the build when one does (a table that lost a site); a built-in
//! mod's leaves all of that mod's sites out ([`Loaded::left_out`], with why), the others going on, and the game holds
//! the mod back with the same reason (game-sites' `build.rs` reads which sites a build places from these same tables).
//!
//! A build the core's file declares in a `[[game]]` table (`build = "<id's first digits>"`, `doc = "..."`) is another
//! game's that the tables support by its entries alone ([`Tables::entry_builds`]): there a site, the core's or a mod's,
//! with no `builds` entry for it is left out, never looked for by its signature (written for the other game's code, it
//! could be found once by chance in this one), and a built-in mod with a required site it has no entry for is left out
//! whole. Its sites are those whose rows have its entry, so a feature is added to that game a site at a time; a row
//! with entries for such builds alone is left out of every other build.

use crate::host::{HostList, HostSite, HostValue, host_sites, values_of};
use crate::table::{
    Site, TableError, build_entry, check_sites, is_build_key, merge, names_build, parse_definitions, parse_toml,
};
use std::fmt;
use std::path::{Path, PathBuf};
use toml::Table;

/// The owner of the core's sites (`game/sites/sites.toml`), as [`Tables::owned_definitions`] names it.
pub const CORE: &str = "core";
/// A folder's sites file, beside a mod's `mod.toml`.
pub const DEFINITIONS: &str = "sites.toml";

/// Why the tables cannot be read.
#[derive(Debug)]
pub enum ReadError {
    /// A table that does not follow the format.
    Table(TableError),
    /// A table's file could not be read.
    Io {
        /// The file.
        path: PathBuf,
        /// Why.
        source: std::io::Error,
    },
}

impl fmt::Display for ReadError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            ReadError::Table(e) => e.fmt(f),
            ReadError::Io { path, source } => write!(f, "{}: {source}", path.display()),
        }
    }
}

impl std::error::Error for ReadError {
    fn source(&self) -> Option<&(dyn std::error::Error + 'static)> {
        match self {
            ReadError::Table(e) => Some(e),
            ReadError::Io { source, .. } => Some(source),
        }
    }
}

impl From<TableError> for ReadError {
    fn from(e: TableError) -> Self {
        ReadError::Table(e)
    }
}

/// One owner's sites file.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Folder {
    /// Its owner: [`CORE`], or a built-in mod's id (`system/<name>`).
    pub owner: String,
    /// Its `sites.toml`.
    pub file: PathBuf,
}

impl Folder {
    /// Whether it is the core's.
    pub fn is_core(&self) -> bool {
        self.owner == CORE
    }
}

/// A built-in mod a build left out: one of its required sites has no place in the build.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct LeftOut {
    /// The mod's id.
    pub owner: String,
    /// Why, in the words the log and the Mods tab say.
    pub why: String,
}

/// A build's sites, read.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Loaded {
    /// Every site the build places, the core's then each taken mod's, in the rows' order; one with no entry for the
    /// build is to be found by its signature ([`Site::located`]).
    pub sites: Vec<Site>,
    /// Each site's owner, by its index in [`Loaded::sites`].
    pub owners: Vec<String>,
    /// The built-in mods whose sites the build left out, and why.
    pub left_out: Vec<LeftOut>,
}

/// The site tables' folder (`game`): every owner's sites file.
#[derive(Clone, Debug)]
pub struct Tables {
    dir: PathBuf,
}

impl Tables {
    /// The tables in `dir` (the repository's `game`).
    pub fn new(dir: impl Into<PathBuf>) -> Tables {
        Tables { dir: dir.into() }
    }

    /// The core's sites and named locations: `sites/sites.toml`.
    pub fn definitions(&self) -> PathBuf {
        self.dir.join("sites").join(DEFINITIONS)
    }

    /// Every sites file: the core's ([`Tables::definitions`]), then each built-in mod's (`mods/<name>/sites.toml`,
    /// owner `system/<name>`), by the folder's name. A built-in mod's sites are the game's own as the core's are: each
    /// has its flag and slot, made from its row ([`Tables::host`]).
    pub fn folders(&self) -> Vec<Folder> {
        let mut mods: Vec<(String, PathBuf)> = std::fs::read_dir(self.dir.join("mods"))
            .into_iter()
            .flatten()
            .filter_map(Result::ok)
            .map(|e| (e.file_name().to_string_lossy().into_owned(), e.path().join(DEFINITIONS)))
            .filter(|(_, p)| p.is_file())
            .collect();
        mods.sort();
        let mut out = vec![Folder { owner: CORE.to_owned(), file: self.definitions() }];
        out.extend(mods.into_iter().map(|(n, file)| Folder { owner: format!("system/{n}"), file }));
        out
    }

    /// Every sites file with its owner, in [`Tables::folders`]' order.
    pub fn definition_files(&self) -> Vec<(String, PathBuf)> {
        self.folders().into_iter().map(|f| (f.owner, f.file)).collect()
    }

    /// The builds the core's sites name (each `builds` key, the shortest of those that name one build) and those its
    /// `[[game]]` tables declare ([`Tables::entry_builds`]), sorted: the supported builds, by the first digits of their
    /// ids.
    pub fn builds(&self) -> Result<Vec<String>, ReadError> {
        let path = self.definitions();
        let mut keys: Vec<String> = parse_definitions(&self.read(&path)?, &self.shown(&path))?
            .iter()
            .filter_map(|r| r.get("builds").and_then(toml::Value::as_table))
            .flat_map(|b| b.keys().cloned())
            .collect();
        keys.extend(self.entry_builds()?);
        keys.sort();
        keys.sort_by_key(String::len);
        let mut out: Vec<String> = Vec::new();
        for k in keys {
            if !out.iter().any(|o| names_build(o, &k)) {
                out.push(k);
            }
        }
        out.sort();
        Ok(out)
    }

    /// Every site's row, the core's then each built-in mod's ([`Tables::definition_files`]), each with its owner. A
    /// site defined twice (by two owners, or twice by one) is refused: a site has one owner.
    pub fn owned_definitions(&self) -> Result<Vec<(String, Table)>, ReadError> {
        let mut out: Vec<(String, Table)> = Vec::new();
        for (owner, path) in self.definition_files() {
            let shown = self.shown(&path);
            if !path.is_file() {
                return Err(
                    TableError { place: shown, site: None, what: "the core's sites file is missing".into() }.into()
                );
            }
            for def in parse_definitions(&self.read(&path)?, &shown)? {
                let name = def.get("name").and_then(toml::Value::as_str).unwrap_or_default().to_owned();
                if let Some((first, _)) =
                    out.iter().find(|(_, d)| d.get("name").and_then(toml::Value::as_str) == Some(&name))
                {
                    return Err(TableError {
                        place: shown,
                        site: Some(name),
                        what: format!("defined by {first} already: a site has one owner"),
                    }
                    .into());
                }
                out.push((owner.clone(), def));
            }
        }
        Ok(out)
    }

    /// The builds the core's file declares in its `[[game]]` tables, each its id's first 8 to 40 hex digits: builds of
    /// another game than the one the core's signatures are written for, whose sites are their `builds` entries alone
    /// (none is looked for by its signature there: [`load`]). Each table holds `build` and `doc` (what game and version
    /// it is), nothing else; empty when there is no core's file.
    pub fn entry_builds(&self) -> Result<Vec<String>, ReadError> {
        let path = self.definitions();
        if !path.is_file() {
            return Ok(Vec::new());
        }
        let shown = self.shown(&path);
        let doc = parse_toml(&self.read(&path)?, &shown)?;
        games_of(&doc, &shown)
    }

    /// The named locations the game's Rust reads: `crates/game-core/src/locations.rs` (its `locations!` list).
    pub fn game_list(&self) -> PathBuf {
        self.dir.join("crates").join("game-core").join("src").join("locations.rs")
    }

    /// `path` as messages name it: from the repository's root (`game/sites/sites.toml`).
    pub fn shown(&self, path: &Path) -> String {
        let root = self.dir.parent().unwrap_or(&self.dir);
        let rel = path.strip_prefix(root).unwrap_or(path);
        rel.components().map(|c| c.as_os_str().to_string_lossy()).collect::<Vec<_>>().join("/")
    }

    /// A table's text.
    pub fn read(&self, path: &Path) -> Result<String, ReadError> {
        std::fs::read_to_string(path).map_err(|source| ReadError::Io { path: path.into(), source })
    }

    /// The values and tables the data rules read: the core's `[[value]]` and `[[table]]` ([`crate::host::values_of`],
    /// in its order). Only the core's file has them: a built-in mod's that holds one is refused.
    pub fn values(&self) -> Result<Vec<(String, HostValue)>, ReadError> {
        let mut out = Vec::new();
        for (owner, file) in self.definition_files() {
            if !file.is_file() {
                continue;
            }
            let shown = self.shown(&file);
            let doc = parse_toml(&self.read(&file)?, &shown)?;
            if owner != CORE {
                if let Some(k) = ["value", "table", "game"].into_iter().find(|k| doc.contains_key(*k)) {
                    return Err(TableError {
                        place: shown,
                        site: None,
                        what: format!(
                            "[[{k}]]: the values and tables the data rules read, and the builds the tables support by \
                             their entries alone, are the core's"
                        ),
                    }
                    .into());
                }
                continue;
            }
            out = values_of(&doc, &shown)?;
        }
        Ok(out)
    }

    /// Every site the host gives a flag and a slot ([`host_sites`]: each row that is not a data rule, every owner's,
    /// in [`Tables::owned_definitions`]' order).
    pub fn host_sites(&self) -> Result<Vec<HostSite>, ReadError> {
        let rows = self.owned_definitions()?;
        host_sites(&rows).map_err(|what| TableError { place: self.shown(&self.definitions()), site: None, what }.into())
    }

    /// What the host gives the sites ([`HostList`]), read from every owner's rows and the core's values and tables;
    /// `None` when there is no core's sites file.
    pub fn host(&self) -> Result<Option<HostList>, ReadError> {
        if !self.definitions().is_file() {
            return Ok(None);
        }
        Ok(Some(HostList::new(&self.host_sites()?, self.values()?)))
    }
}

/// Whether a row's `builds` entries are all for builds a `[[game]]` declares (and it has one): a site of those games
/// alone, which any other build leaves out.
fn of_games_alone(row: &Table, games: &[String]) -> bool {
    row.get("builds")
        .and_then(toml::Value::as_table)
        .is_some_and(|b| !b.is_empty() && b.keys().all(|k| games.iter().any(|g| names_build(g, k))))
}

/// The `[[game]]` tables of the core's file: each a build's key (its id's first 8 to 40 hex digits) and what it is.
fn games_of(doc: &Table, place: &str) -> Result<Vec<String>, ReadError> {
    let Some(raw) = doc.get("game") else { return Ok(Vec::new()) };
    let err = |site: Option<String>, what: &str| -> ReadError {
        TableError { place: place.into(), site, what: what.into() }.into()
    };
    let Some(rows) = raw.as_array() else { return Err(err(None, "game is an array of tables ([[game]])")) };
    let mut out: Vec<String> = Vec::new();
    for (i, row) in rows.iter().enumerate() {
        let label = Some(format!("game #{}", i + 1));
        let Some(t) = row.as_table() else { return Err(err(label, "a [[game]] is a table: build, doc")) };
        if t.keys().any(|k| k != "build" && k != "doc") {
            return Err(err(label, "a [[game]] holds build and doc only"));
        }
        let build = match t.get("build").and_then(toml::Value::as_str) {
            Some(b) if is_build_key(b) => b,
            _ => return Err(err(label, "build: the game build's id, its first 8 to 40 lower-case hex digits")),
        };
        if !t.get("doc").and_then(toml::Value::as_str).is_some_and(|d| !d.trim().is_empty()) {
            return Err(err(label, "doc: what game and version the build is"));
        }
        if out.iter().any(|o| names_build(o, build)) {
            return Err(err(label, "build: another [[game]] names that build already"));
        }
        out.push(build.to_owned());
    }
    Ok(out)
}

/// The build's sites ([`Loaded`]), or `None` when the tables do not support it: there are none (no core's sites file),
/// or the core has sites, none of them names the build and no `[[game]]` declares it (nothing is placed). The id may come padded to 64 digits (an
/// NSO header's). `host`: the host's list, for the rule on who may change the outcome on a worker thread (`None`: no
/// host list, the rule left out).
///
/// A build no core site names is another game's, or another version's: its sites are not looked for by their
/// signatures, which are a few words of the named build's code each and could be found once by chance in another
/// game's code (TotK's main is four times the size of the build the core's sites are written for), placing that
/// build's hooks there. A mod's site with no entry for a build the core names is still found by its signature.
///
/// A build a `[[game]]` declares ([`Tables::entry_builds`]) is supported by its entries alone: each owner's rows with
/// no entry for it are left out (a built-in mod with a required one is left out whole, with why), and no site is
/// looked for by its signature there. A row whose entries are all for such builds is theirs alone: every other build
/// leaves it out, and its signature is not looked for there either.
pub fn load(tables: &Tables, build_id: &str, host: Option<&HostList>) -> Result<Option<Loaded>, ReadError> {
    let id: String = build_id.to_ascii_lowercase().chars().take(40).collect();
    if id.is_empty() || !tables.definitions().is_file() {
        return Ok(None);
    }
    let owned = tables.owned_definitions()?;
    let games = tables.entry_builds()?;
    let entries_only = games.iter().any(|b| names_build(b, &id));
    let named = entries_only || owned.iter().any(|(o, d)| o == CORE && build_entry(d, &id).is_some());
    if !named && owned.iter().any(|(o, _)| o == CORE) {
        return Ok(None);
    }
    let mut out = Loaded::default();
    let mut raws = Vec::new();
    for folder in tables.folders() {
        let mut rows: Vec<Table> = owned.iter().filter(|(o, _)| *o == folder.owner).map(|(_, d)| d.clone()).collect();
        let shown = tables.shown(&folder.file);
        if entries_only {
            // (the build's sites are its entries: the others left out; a required one of a mod's leaves the mod out)
            let missing: Vec<String> = rows
                .iter()
                .filter(|r| {
                    build_entry(r, &id).is_none() && r.get("require").and_then(toml::Value::as_bool) != Some(false)
                })
                .filter_map(|r| r.get("name").and_then(toml::Value::as_str).map(str::to_owned))
                .collect();
            if !folder.is_core() && !missing.is_empty() {
                out.left_out.push(LeftOut {
                    owner: folder.owner.clone(),
                    why: format!(
                        "its hook site{} {} {} no entry for this game build in {shown}, which places its entries alone",
                        if missing.len() == 1 { "" } else { "s" },
                        missing.join(", "),
                        if missing.len() == 1 { "has" } else { "have" }
                    ),
                });
                continue;
            }
            rows.retain(|r| build_entry(r, &id).is_some());
        } else {
            // (a site of the declared builds alone, all its entries theirs: not this build's, nor looked for in it)
            rows.retain(|r| !of_games_alone(r, &games));
        }
        let (mine, unlocated) = merge(&rows, &id, &shown)?;
        if unlocated.is_empty() {
            out.owners.extend(std::iter::repeat_n(folder.owner.clone(), mine.len()));
            raws.extend(mine);
        } else if folder.is_core() {
            return Err(TableError {
                place: shown,
                site: unlocated.first().cloned(),
                what: format!(
                    "no place in build {id}, which the core's other sites name: builds has no entry for it and it has no \
                     signature (require = false lets a build leave it out)"
                ),
            }
            .into());
        } else {
            out.left_out.push(LeftOut {
                owner: folder.owner.clone(),
                why: format!(
                    "its hook site{} {} {} no place in this game build (no builds entry in {shown}, and no signature)",
                    if unlocated.len() == 1 { "" } else { "s" },
                    unlocated.join(", "),
                    if unlocated.len() == 1 { "has" } else { "have" }
                ),
            });
        }
    }
    out.sites = check_sites(&raws, &tables.shown(&tables.definitions()), host.map(|h| &h.engine))?;
    Ok(Some(out))
}
