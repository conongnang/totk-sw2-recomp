//! The progress window's Details: the build's log as it comes. The lines are kept in a bounded buffer, any thread
//! adding to it; the window draws the few that fit, a few times a second and only while Details is open, so a build's
//! thousands of lines cost it nothing. It follows the end until the player scrolls up, and again once back at the end.

use crate::windows::ProgressWindow;
use slint::ComponentHandle;
use std::collections::VecDeque;
use std::path::PathBuf;
use std::sync::{Arc, Mutex};
use std::time::Duration;

/// How Details opens, and what its buttons need.
#[derive(Clone, Default)]
pub struct Details {
    /// Open when the window shows.
    pub open: bool,
    /// Told each time the player opens or closes it (kept for the next build).
    pub keep: Option<Arc<dyn Fn(bool) + Send + Sync>>,
    /// The logs' folder, for "Open log folder".
    pub folder: PathBuf,
}

/// The log's last lines and the part of them in view.
#[derive(Debug)]
pub struct LogText {
    lines: VecDeque<String>,
    /// The first line in view, while the player has scrolled up; none: the end is followed.
    top: Option<usize>,
    /// Counts the changes, so an unchanged log is not drawn again.
    changed: u64,
    /// The lines in view (ui/windows.slint's `log-rows`).
    rows: usize,
}

impl Default for LogText {
    fn default() -> LogText {
        LogText { lines: VecDeque::new(), top: None, changed: 0, rows: 13 }
    }
}

impl LogText {
    /// The lines kept: the older ones go (the log file has them all).
    pub const MOST: usize = 5000;

    /// The lines a window has room for where `room` is the most it may be high: what is around them is about 300 high, a
    /// line 17 (ui/windows.slint). Never the whole of a large screen.
    pub fn rows_for(room: f32) -> usize {
        ((room - 300.0) / 17.0).clamp(5.0, 28.0) as usize
    }

    /// The lines in view from now on.
    pub fn set_rows(&mut self, rows: usize) {
        self.rows = rows.max(1);
        self.scroll(0);
    }

    /// A line added at the end (one of several lines: each its own).
    pub fn push(&mut self, line: String) {
        for l in line.lines() {
            // (a tool's line of many thousand characters: its start, for the window's sake)
            self.lines.push_back(l.chars().take(400).map(|c| if c == '\t' { ' ' } else { c }).collect());
        }
        while self.lines.len() > Self::MOST {
            self.lines.pop_front();
            self.top = self.top.map(|t| t.saturating_sub(1));
        }
        self.changed += 1;
    }

    fn last_top(&self) -> usize {
        self.lines.len().saturating_sub(self.rows)
    }

    /// The view moved by `rows` (up: negative); at the end, the end is followed again.
    pub fn scroll(&mut self, rows: i64) {
        let last = self.last_top();
        let to = (self.top.unwrap_or(last) as i64 + rows).clamp(0, last as i64) as usize;
        self.top = (to < last).then_some(to);
        self.changed += 1;
    }

    /// The lines in view.
    pub fn view(&self) -> Vec<&str> {
        let top = self.top.unwrap_or(self.last_top());
        self.lines.iter().skip(top).take(self.rows).map(String::as_str).collect()
    }

    /// Where the view is in the whole, from 0 to 1, and how much of it it shows.
    pub fn place(&self) -> (f32, f32) {
        let all = self.lines.len().max(1) as f32;
        (self.top.unwrap_or(self.last_top()) as f32 / all, (self.rows as f32 / all).min(1.0))
    }

    /// Every line kept, for Copy.
    pub fn all(&self) -> String {
        self.lines.iter().map(String::as_str).collect::<Vec<_>>().join("\n")
    }
}

thread_local! {
    static TIMER: slint::Timer = slint::Timer::default();
}

/// The window's Details tied to `log` and `details` (on the UI thread, as the window is about to show).
pub(crate) fn attach(p: &ProgressWindow, log: &Arc<Mutex<LogText>>, details: &Arc<Mutex<Details>>) {
    let d = details.lock().unwrap_or_else(|e| e.into_inner()).clone();
    p.set_details_open(d.open);
    p.set_copied(false);
    let seen = std::rc::Rc::new(std::cell::Cell::new(u64::MAX));
    let draw = {
        let (weak, log, seen) = (p.as_weak(), log.clone(), seen);
        std::rc::Rc::new(move || {
            let Some(p) = weak.upgrade() else { return };
            if !p.get_details_open() {
                return;
            }
            let l = log.lock().unwrap_or_else(|e| e.into_inner());
            if seen.replace(l.changed) == l.changed {
                return;
            }
            let rows: Vec<slint::SharedString> = l.view().iter().map(|l| (*l).into()).collect();
            p.set_log(std::rc::Rc::new(slint::VecModel::from(rows)).into());
            let (at, part) = l.place();
            p.set_log_at(at);
            p.set_log_part(part);
        })
    };
    draw();
    let tick = draw.clone();
    TIMER.with(|t| t.start(slint::TimerMode::Repeated, Duration::from_millis(250), move || tick()));
    let (l, redraw) = (log.clone(), draw.clone());
    p.on_scrolled(move |rows| {
        l.lock().unwrap_or_else(|e| e.into_inner()).scroll(i64::from(rows));
        redraw();
    });
    let (keep, toggled) = (d.keep.clone(), p.as_weak());
    p.on_details_toggled(move |open| {
        if let Some(k) = &keep {
            k(open);
        }
        draw();
        let weak = toggled.clone();
        crate::keep_on_screen(move || weak.upgrade());
    });
    let (l, weak) = (log.clone(), p.as_weak());
    p.on_copy_log(move || {
        let text = l.lock().unwrap_or_else(|e| e.into_inner()).all();
        let weak = weak.clone();
        std::thread::spawn(move || {
            let had = crash::desk::clipboard(&text) != crash::names::Copied::No;
            let _ = weak.upgrade_in_event_loop(move |p| p.set_copied(had));
        });
    });
    let folder = d.folder;
    p.on_open_logs(move || {
        let folder = folder.display().to_string();
        std::thread::spawn(move || crash::desk::open_folder(&folder));
    });
}

#[cfg(test)]
mod tests {
    use super::LogText;

    fn of(n: usize) -> LogText {
        let mut l = LogText::default();
        (0..n).for_each(|i| l.push(format!("line {i}")));
        l
    }

    #[test]
    fn the_view_follows_the_end_until_scrolled_up_and_again_once_back() {
        let mut l = of(100);
        assert_eq!((l.view()[0], l.view()[12]), ("line 87", "line 99"));
        l.scroll(-10);
        l.push("line 100".into());
        assert_eq!(l.view()[0], "line 77", "scrolled up: new lines move nothing");
        l.scroll(100);
        l.push("line 101".into());
        assert_eq!(l.view()[12], "line 101", "at the end: followed again");
        l.scroll(-1000);
        assert_eq!(l.view()[0], "line 0");
        assert_eq!(of(3).view(), ["line 0", "line 1", "line 2"]);
    }

    #[test]
    fn a_higher_screen_shows_more_lines_and_a_low_one_never_too_many() {
        // (1440p at 150 %, 1080p at 100 % and at 200 %, a screen lower than the window's other parts; the taskbar and the
        // title bar taken off)
        for (room, rows) in [(920.0, 28), (992.0, 28), (452.0, 8), (100.0, 5)] {
            assert_eq!(LogText::rows_for(room), rows, "{room}");
            assert!(rows == 5 || 300.0 + rows as f32 * 17.0 <= room, "{room}: what is around the lines fits too");
        }
        let mut l = of(100);
        l.set_rows(28);
        assert_eq!((l.view().len(), l.view()[27]), (28, "line 99"), "the end is still followed");
        l.scroll(-10);
        l.set_rows(13);
        assert_eq!((l.view().len(), l.view()[0]), (13, "line 62"), "scrolled up: the first line in view stays");
        l.set_rows(90);
        assert_eq!(l.view()[0], "line 10", "no empty lines at the end");
    }

    #[test]
    fn it_keeps_the_last_lines_alone() {
        let mut l = of(LogText::MOST);
        l.scroll(-100);
        let at = l.view()[0].to_string();
        l.push("one more".into());
        assert_eq!(l.view()[0], at, "the lines in view stay as the oldest go");
        assert_eq!(l.all().lines().count(), LogText::MOST);
        assert!(l.all().starts_with("line 1\n") && l.all().ends_with("one more"));
        l.push("x".repeat(10_000));
        assert_eq!(l.all().lines().last().unwrap().len(), 400);
    }
}
