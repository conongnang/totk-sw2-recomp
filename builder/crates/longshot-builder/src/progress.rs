//! What a person sees of a build with `--output user` (output.rs): one small seam, [`UserUi`], that the build's steps,
//! its errors and its end go through. Its one implementation for now, [`Stderr`], says the steps on stderr and an error
//! in the system's message box (play.rs's `say`); the builder's own windows (Slint, with the crash window) come behind
//! the same trait.

use build_core::report::{Event, Stage};

/// How a build stands, as its events told it.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct View {
    /// The current step's sentence.
    pub step: String,
    /// How far the whole build is (0 to 1), the shaders' preparation in it.
    pub fraction: f64,
    /// The whole build's time left, once there is an estimate.
    pub left: Option<u64>,
    /// The steps the builder plans, and the one it is at.
    plan: Vec<Stage>,
    at: Option<Stage>,
    /// The download going on, said.
    download: String,
}

impl View {
    /// A step's sentence and how far, nothing more known.
    pub fn of(step: &str, fraction: f64) -> View {
        View { step: step.into(), fraction, ..View::default() }
    }

    /// The line under the step: which one of how many, and the download going on.
    pub fn detail(&self) -> String {
        let at = self.at.and_then(|at| self.plan.iter().position(|s| *s == at));
        let step = at.map(|i| format!("Step {} of {}", i + 1, self.plan.len()));
        let download = Some(self.download.clone()).filter(|d| !d.is_empty());
        step.into_iter().chain(download).collect::<Vec<_>>().join(", ")
    }

    /// The build as `event` leaves it: whether that changed the view.
    pub fn take(&mut self, event: &Event) -> bool {
        match event {
            Event::Stage { stage, text } => {
                (self.step, self.at) = (text.clone(), Some(*stage));
                self.download.clear();
            }
            Event::BuildPlan { stages, .. } => self.plan.clone_from(stages),
            Event::BuildProgress { fraction, seconds } => {
                (self.fraction, self.left) = (*fraction, seconds.filter(|s| *s > 0));
            }
            Event::Download { name, bytes, total } if bytes < total => {
                let mb = |b: u64| b / 1_000_000;
                self.download = format!("downloading {name}: {} of {} MB", mb(*bytes), mb(*total));
            }
            Event::Download { .. } => self.download.clear(),
            _ => return false,
        }
        true
    }
}

/// A person's view of a build: its step and how far it is, its log, an error, its end.
pub trait UserUi: Send {
    /// How the build stands now.
    fn step(&mut self, view: &View);
    /// A line of its log.
    fn log(&mut self, _line: String) {}
    /// The build stopped: why, for the player.
    fn error(&mut self, text: &str);
    /// The build is done.
    fn done(&mut self);
}

/// [`UserUi`] on stderr: a line each time the step or the whole percent changes; an error in a message box.
#[derive(Default)]
pub struct Stderr {
    last: Option<(String, u32)>,
}

impl Stderr {
    /// The line said for a step and a fraction, when it differs from the last one said.
    fn line(&mut self, text: &str, fraction: f64) -> Option<String> {
        let pct = (fraction.clamp(0.0, 1.0) * 100.0).floor() as u32;
        let now = (text.to_string(), pct);
        if self.last.as_ref() == Some(&now) {
            return None;
        }
        self.last = Some(now);
        Some(format!("totk-ns2e: {text} ({pct} %)"))
    }
}

impl UserUi for Stderr {
    fn step(&mut self, view: &View) {
        if let Some(line) = self.line(&view.step, view.fraction) {
            eprintln!("{line}");
        }
    }

    fn error(&mut self, text: &str) {
        crate::play::say(text, true, true);
    }

    fn done(&mut self) {}
}

/// The person's view for this run.
pub fn open() -> Box<dyn UserUi> {
    if crate::output::chosen().windows() {
        return Box::new(crate::after::Windows);
    }
    Box::new(Stderr::default())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_person_sees_the_step_the_download_and_the_whole_build_s_fraction() {
        let mut v = View::default();
        let stages = vec![Stage::Read, Stage::Lift, Stage::Compile, Stage::Finish, Stage::Shaders];
        assert!(v.take(&Event::BuildPlan { stages, eta_deferred: true, shaders_cached: false }));
        assert!(v.take(&Event::Stage { stage: Stage::Compile, text: "Compiling the game".into() }));
        assert_eq!((v.step.as_str(), v.detail().as_str()), ("Compiling the game", "Step 3 of 5"));
        assert!(v.take(&Event::BuildProgress { fraction: 0.565, seconds: Some(20) }));
        assert_eq!((v.fraction, v.left), (0.565, Some(20)));
        // (the shaders: their own fraction, not the whole build's)
        assert!(!v.take(&Event::Progress { stage: Stage::Shaders, fraction: 0.25, overall: 1.0 }));
        assert!(!v.take(&Event::Warning { code: "example", text: "x".into() }));
        assert_eq!(v.fraction, 0.565);
        let part = |bytes| Event::Download { name: "NVIDIA DLSS", bytes, total: 71_000_000 };
        assert!(v.take(&part(12_000_000)));
        assert_eq!(v.detail(), "Step 3 of 5, downloading NVIDIA DLSS: 12 of 71 MB");
        assert!(v.take(&part(71_000_000)));
        assert_eq!(v.detail(), "Step 3 of 5");
    }

    #[test]
    fn stderr_says_each_change_once() {
        let mut s = Stderr::default();
        assert_eq!(s.line("Compiling the game", 0.561).as_deref(), Some("totk-ns2e: Compiling the game (56 %)"));
        assert_eq!(s.line("Compiling the game", 0.569), None, "the same percent");
        assert_eq!(s.line("Compiling the game", 0.575).as_deref(), Some("totk-ns2e: Compiling the game (57 %)"));
        assert_eq!(s.line("Preparing the shaders", 0.575).as_deref(), Some("totk-ns2e: Preparing the shaders (57 %)"));
    }
}
