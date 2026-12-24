//! Make one of the finish stage's outputs, to check it against another build's:
//!
//! ```text
//! cargo run --release -p build-assets --example assets -- <step> <romfs> <out folder> [work folder]
//! ```
//!
//! `romfs`: an unpacked romfs's folder, or the index of a game folder built from a .nup (its `data/longshot_romfs.idx`).
//!
//! `step`: `texts`, `pipelines <sources folder>`, `census`, `prompts <repository>` (`PROMPTS_DUMP=<folder>`: every
//! face's layers as PNG too), or `finish <repository>` (all of them, as the driver runs them). The work folder (the cache) defaults to `<out folder>/.work`.

use build_assets::romfs::{Folder, Romfs};
use build_core::report::{Format, Reporter, Stage};
use game_files::romfs::Index;
use std::path::PathBuf;
use std::time::Instant;

/// The romfs a build reads in place: its index (`data/longshot_romfs.idx` of a game folder).
struct Indexed(Index);

impl Romfs for Indexed {
    fn files(&self) -> build_core::Result<Vec<String>> {
        Ok(self.0.entries().iter().map(|e| e.name.clone()).collect())
    }

    fn read(&self, rel: &str) -> build_core::Result<Vec<u8>> {
        self.0.read(rel)
    }

    fn fingerprint(&self, rel: &str) -> build_core::Result<String> {
        let e = self.0.find(rel).ok_or_else(|| build_core::Error::format("romfs", format!("no file {rel}")))?;
        Ok(format!("{} {} {}", self.0.nup().display(), e.offset, e.size))
    }

    fn has(&self, rel: &str) -> bool {
        self.0.find(rel).is_some()
    }
}

fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let usage = "assets <texts | pipelines <sources> | census | prompts <repository> | finish <repository>> <romfs> <out> [work]";
    let (step, rest) = args.split_first().expect(usage);
    let (extra, rest) = if matches!(step.as_str(), "pipelines" | "finish" | "prompts") {
        let (e, r) = rest.split_first().expect(usage);
        (Some(PathBuf::from(e)), r)
    } else {
        (None, rest)
    };
    let at = PathBuf::from(rest.first().expect(usage));
    let romfs: Box<dyn Romfs> = if at.is_file() {
        Box::new(Indexed(Index::open(&at).expect("a romfs index")))
    } else {
        Box::new(Folder::new(&at).expect("a romfs folder"))
    };
    let romfs = romfs.as_ref();
    let out = PathBuf::from(rest.get(1).expect(usage));
    let work = rest.get(2).map_or_else(|| out.join(".work"), PathBuf::from);
    let report = Reporter::stdout(Format::Text);
    report.stage(Stage::Finish, step);
    let cache = build_assets::cache::Cache::open(&work);
    let started = Instant::now();
    let result = match step.as_str() {
        "texts" => build_assets::texts::make(romfs, &out.join("texts"), &cache, &report)
            .map(|made| format!("{} languages reworded", made.len())),
        "pipelines" => build_assets::pipelines::ship(&extra.expect(usage), &out, &mut |l| report.log(l))
            .map(|n| format!("{n} pipelines")),
        "census" => build_assets::census::census(romfs, build_core::jobs::default_jobs(), &|f| report.progress(f))
            .and_then(|c| {
                build_core::fsx::write_atomic(&out.join(build_assets::census::FILE), &c.bytes())?;
                for s in &c.skipped {
                    report.log(s.clone());
                }
                Ok(format!("{} programs from {} stages", c.programs.len(), c.stages.len()))
            }),
        "prompts" => {
            let sources = build_assets::prompts::Sources::in_checkout(&extra.expect(usage));
            let options = build_assets::prompts::Options {
                jobs: build_core::jobs::chosen(None, std::env::var("LONGSHOT_JOBS").ok().as_deref()).unwrap_or(1),
                dump: std::env::var_os("PROMPTS_DUMP").map(PathBuf::from),
                ..Default::default()
            };
            let make = if build_assets::prompts::totk::Files::find(&romfs.files().expect("the romfs")).is_some() {
                build_assets::prompts::totk::make
            } else {
                build_assets::prompts::make
            };
            make(romfs, &sources, &out.join("prompts"), &cache, &options, &report)
                .map(|m| format!("made {:?}, kept {:?}", m.made, m.kept))
        }
        _ => panic!("{usage}"),
    };
    match result {
        Ok(text) => report.log(format!("{step}: {text} in {:.1} s", started.elapsed().as_secs_f64())),
        Err(e) => {
            report.error(&e);
            std::process::exit(1);
        }
    }
}
