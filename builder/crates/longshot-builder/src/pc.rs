//! This PC against what the game needs (docs/user/requirements.md), for the setup window: a plain sentence for each
//! thing that is short, with what to do, and how long a whole build takes here. Only what truly can't work stops the
//! setup: a processor the release's build refuses, and no graphics card the game can start on.

use crate::doctor::{self, NoGpu, Probe};
use build_core::vulkan::Gpu;
use ui::FolderSaid;

const GB: u64 = 1 << 30;

/// What was read of this PC.
#[derive(Debug)]
pub struct Facts {
    /// What its processor lacks of x86-64-v3, by name.
    pub lacks: Vec<&'static str>,
    /// Its memory, in bytes.
    pub memory: Option<u64>,
    /// Its graphics, asked as the game asks at its start.
    pub probe: Probe,
}

/// The features of x86-64-v3 this processor (and Windows) does not offer. (LAHF-SAHF alone can't be asked here; every
/// processor with AVX2 has it.)
pub fn lacks() -> Vec<&'static str> {
    #[cfg(target_arch = "x86_64")]
    {
        use std::arch::is_x86_feature_detected as has;
        let all = [
            ("CX16", has!("cmpxchg16b")),
            ("POPCNT", has!("popcnt")),
            ("SSE4.2", has!("sse4.2")),
            ("AVX", has!("avx")),
            ("AVX2", has!("avx2")),
            ("BMI1", has!("bmi1")),
            ("BMI2", has!("bmi2")),
            ("F16C", has!("f16c")),
            ("FMA", has!("fma")),
            ("LZCNT", has!("lzcnt")),
            ("MOVBE", has!("movbe")),
        ];
        all.into_iter().filter(|(_, there)| !there).map(|(name, _)| name).collect()
    }
    #[cfg(not(target_arch = "x86_64"))]
    Vec::new()
}

/// Memory as it is sold: a PC with 16 GB shows Windows a little less.
fn sold(bytes: u64) -> u64 {
    (bytes as f64 / GB as f64).ceil() as u64
}

/// What to say of `f`, and why nothing works here (empty: it does). `release`: a release's program, whose prebuilt parts
/// need x86-64-v3 (a developer's builds for the processor it has).
pub fn judge(f: &Facts, release: bool) -> (Vec<FolderSaid>, String) {
    let (mut said, mut blocked) = (Vec::new(), String::new());
    if !f.lacks.is_empty() && release {
        blocked = format!(
            "This PC's processor can't run the game: it has no {}. An Intel Core of the 4th generation (2013) or an AMD \
             Ryzen, or a newer one, is needed.",
            f.lacks.join(", ")
        );
        said.push(FolderSaid::Bad(blocked.clone()));
    }
    let answered = matches!(f.probe, Probe::Answered(_));
    for c in doctor::vulkan_checks(&f.probe, &NoGpu { cause: "unknown", ..NoGpu::default() }, cfg!(windows)) {
        let text = format!("{} {}", c.text, c.fix);
        match c.status {
            // (a driver that crashed or hung when asked may still answer the game: said, not refused)
            "fail" if answered => {
                blocked = text.clone();
                said.push(FolderSaid::Bad(text));
            }
            "fail" | "warn" => said.push(FolderSaid::Warn(text)),
            _ => {}
        }
    }
    let card = match &f.probe {
        Probe::Answered(v) => doctor::picked(&v.gpus),
        Probe::Failed(_) => None,
    };
    if let Some(g) = card.filter(|_| blocked.is_empty()) {
        said.extend(card_said(g).into_iter().map(FolderSaid::Warn));
    }
    if let Some(m) = f.memory.filter(|m| *m < 15 * GB) {
        said.push(FolderSaid::Warn(format!(
            "This PC has {} GB of memory; the game needs 16. It may stop or stutter: close other programs, and let \
             Windows manage the page file.",
            sold(m)
        )));
    }
    if said.is_empty() {
        let own = |g: &Gpu| {
            let has = if g.memory > 0 && g.kind == 2 { format!(" with {} GB", sold(g.memory)) } else { String::new() };
            format!("{}{has}", g.name)
        };
        let has: Vec<String> =
            card.map(own).into_iter().chain(f.memory.map(|m| format!("{} GB of memory", sold(m)))).collect();
        said.push(FolderSaid::Good(format!("This PC has what the game needs: {}.", has.join(", "))));
    }
    (said, blocked)
}

/// What the player should know of the card the game draws on.
fn card_said(g: &Gpu) -> Vec<String> {
    let mut v = Vec::new();
    if g.mesh == Some(false) {
        v.push(format!(
            "{} has no mesh shaders: grass, leaves and many effects will be missing. The game is made for a GeForce RTX \
             20, a Radeon RX 6000, an Intel Arc, or a newer card.",
            g.name
        ));
    }
    if g.kind == 1 {
        v.push(format!(
            "The game will draw on {}, the graphics inside the processor: it will be slow. With a graphics card in this \
             PC, install its driver.",
            g.name
        ));
    } else if g.memory > 0 && g.memory < 15 * GB / 2 {
        v.push(format!(
            "{} has {} GB of memory; the game needs 8. Set a low resolution in the game's settings.",
            g.name,
            sold(g.memory)
        ));
    }
    // (docs/totk/branch-hand18.md: that driver drops an output of the pass Ultrahand aims with; gpu/vk/null_attach.h
    // goes round it, tried on another version alone)
    if g.vendor == 0x1002 && g.driver_info.contains("26.12.1") {
        v.push(
            "AMD's driver 26.12.1 has a fault that kept Ultrahand from finding things to grab. The game now works round \
             it; if Ultrahand still finds nothing, install driver 26.11.2."
                .into(),
        );
    }
    v
}

/// The share of the PC a build takes with a part left free: half its threads.
pub fn spare_jobs() -> usize {
    (build_core::jobs::cpus() / 2).max(1)
}

/// How long a whole build takes with `jobs` workers, in minutes, from the shortest to the longest to expect. Measured
/// (2026-12-24, a Ryzen 9 9950X3D's 32 threads, 31 workers, NVMe): 296 s in all, of which 40 are taken for what more
/// workers don't shorten. The rest shares out among the workers; an older processor's are up to twice as slow.
fn minutes(jobs: usize) -> (u64, u64) {
    let seconds = 40.0 + (296.0 - 40.0) * 31.0 / jobs.max(1) as f64;
    // (past 20 minutes, by fives)
    let round = |m: f64, up: bool| {
        let step = if m > 20.0 { 5.0 } else { 1.0 };
        ((if up { (m / step).ceil() } else { (m / step).floor() }) * step) as u64
    };
    (round(seconds * 0.75 / 60.0, false).max(1), round(seconds * 2.0 / 60.0, true))
}

/// Whether a build of `seconds` with `jobs` workers made the game whole: one that took most of it from the stores (an
/// update that changed little) ends far sooner than any whole one, and says nothing of how long the next takes.
pub fn whole(seconds: u64, jobs: usize) -> bool {
    seconds * 2 >= minutes(jobs).0 * 60
}

/// [`minutes`] said, or how long the last whole build here took (`took`, in seconds, with a part of the PC left free
/// when `.1`): for the whole PC, and for a part of it.
pub fn takes(took: Option<(u64, bool)>) -> (String, String) {
    let one = |spare: bool| match took {
        Some((s, was)) if was == spare => {
            let m = s.div_ceil(60).max(1);
            format!("The last whole build here took {m} minute{}.", if m == 1 { "" } else { "s" })
        }
        _ => {
            let (a, b) = minutes(if spare { spare_jobs() } else { build_core::jobs::default_jobs() });
            format!("The build takes about {a} to {b} minutes on this PC.")
        }
    };
    (one(false), one(true))
}

#[cfg(test)]
mod tests {
    use super::*;
    use build_core::vulkan::{Vulkan, version};

    fn card() -> Gpu {
        Gpu {
            name: "AMD Radeon RX 9070 XT".into(),
            api: version(1, 4),
            vendor: 0x1002,
            kind: 2,
            driver_info: "26.11.2 (LLPC)".into(),
            memory: 16 * GB - GB / 8,
            mesh: Some(true),
            ..Gpu::default()
        }
    }

    fn pc(gpus: Vec<Gpu>) -> Facts {
        let v = Vulkan { loader: Some(version(1, 4)), instance: true, gpus, ..Vulkan::default() };
        Facts { lacks: vec![], memory: Some(31 * GB), probe: Probe::Answered(v) }
    }

    #[test]
    fn a_pc_that_has_it_all_is_one_good_line() {
        let (said, blocked) = judge(&pc(vec![card()]), true);
        let good = "This PC has what the game needs: AMD Radeon RX 9070 XT with 16 GB, 31 GB of memory.";
        assert_eq!((said, blocked.as_str()), (vec![FolderSaid::Good(good.into())], ""));
    }

    #[test]
    fn what_is_short_is_said_and_does_not_stop_the_setup() {
        let warned = |f: &Facts, word: &str| {
            let (said, blocked) = judge(f, true);
            assert_eq!(blocked, "", "{said:?}");
            assert!(matches!(&said[..], [FolderSaid::Warn(t)] if t.contains(word)), "{word}: {said:?}");
        };
        warned(&pc(vec![Gpu { mesh: Some(false), ..card() }]), "mesh shaders");
        warned(&pc(vec![Gpu { memory: 6 * GB, ..card() }]), "6 GB of memory; the game needs 8");
        warned(&pc(vec![Gpu { kind: 1, memory: GB, ..card() }]), "inside the processor");
        warned(&pc(vec![Gpu { driver_info: "26.12.1 (LLPC)".into(), ..card() }]), "Ultrahand");
        warned(&Facts { memory: Some(8 * GB - GB / 8), ..pc(vec![card()]) }, "8 GB of memory");
        warned(&Facts { probe: Probe::Failed("hung for 30 s".into()), ..pc(vec![]) }, "driver is broken");
        // (what no driver told is not held against the card)
        let untold = Gpu { mesh: None, memory: 0, ..card() };
        assert!(matches!(judge(&pc(vec![untold]), true).0[..], [FolderSaid::Good(_)]));
    }

    #[test]
    fn only_what_can_t_work_stops_it() {
        let old = Facts { lacks: vec!["AVX2"], ..pc(vec![card()]) };
        assert!(judge(&old, true).1.contains("AVX2"));
        assert_eq!(judge(&old, false).1, "", "a developer's build is made for the processor it has");
        assert!(!judge(&pc(vec![]), true).1.is_empty(), "no card");
        assert!(judge(&pc(vec![Gpu { api: version(1, 2), ..card() }]), true).1.contains("1.3"));
    }

    #[test]
    fn the_time_said_holds_what_was_measured_and_grows_with_fewer_workers() {
        assert_eq!(minutes(31), (3, 10));
        let (a, b) = minutes(15);
        assert!(a > 5 && b > 15 && b < 30);
        assert!(minutes(1).1 > 60);
        assert_eq!(takes(Some((448, false))).0, "The last whole build here took 8 minutes.");
        assert_eq!(takes(Some((60, false))).0, "The last whole build here took 1 minute.");
        assert!(whole(296, 31) && whole(1200, 8), "measured; an 8-thread PC's");
        assert!(!whole(28, 31) && !whole(60, 8), "an update from the stores");
        assert!(takes(Some((448, false))).1.contains(" to "), "with less of the PC it is not that time");
    }

    #[test]
    fn this_pc_is_read() {
        assert!(build_core::total_memory().is_some_and(|m| m > GB));
        assert!(!lacks().contains(&"SSE4.2"));
    }
}
