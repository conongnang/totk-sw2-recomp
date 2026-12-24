//! The windows drawn as a screen draws them, only what changed since the last frame, against the whole window drawn anew:
//! a line that changed and is not drawn again stays wrong for a whole build (the step and the time left did, with the
//! log open).

use slint::platform::software_renderer::{RepaintBufferType, SoftwareRenderer};
use slint::platform::{Platform, Renderer, WindowAdapter, WindowEvent};
use slint::{ComponentHandle, PhysicalSize, Rgb8Pixel, WindowSize};
use std::cell::{Cell, RefCell};
use std::rc::Rc;

#[allow(missing_docs, clippy::all)]
mod windows {
    slint::include_modules!();
}
use windows::{PageWindow, ProgressWindow};

/// A window's surface, in memory.
struct Paper {
    window: slint::Window,
    renderer: SoftwareRenderer,
    size: Cell<PhysicalSize>,
}

impl WindowAdapter for Paper {
    fn window(&self) -> &slint::Window {
        &self.window
    }
    fn size(&self) -> PhysicalSize {
        self.size.get()
    }
    fn set_size(&self, size: WindowSize) {
        let scale = self.window.scale_factor();
        self.size.set(size.to_physical(scale));
        self.window.dispatch_event(WindowEvent::Resized { size: size.to_logical(scale) });
    }
    fn renderer(&self) -> &dyn Renderer {
        &self.renderer
    }
}

thread_local! {
    static LAST: RefCell<Option<Rc<Paper>>> = const { RefCell::new(None) };
}

struct NoScreen;

impl Platform for NoScreen {
    fn create_window_adapter(&self) -> Result<Rc<dyn WindowAdapter>, slint::PlatformError> {
        let p = Rc::new_cyclic(|me: &std::rc::Weak<Paper>| Paper {
            window: slint::Window::new(me.clone()),
            renderer: SoftwareRenderer::new_with_repaint_buffer_type(RepaintBufferType::ReusedBuffer),
            size: Cell::new(PhysicalSize::new(1290, 770)),
        });
        LAST.with(|l| *l.borrow_mut() = Some(p.clone()));
        Ok(p)
    }
}

const CLOSED: (u32, u32) = (960, 405);
const OPEN: (u32, u32) = (1290, 770);

/// What a build says at one time.
#[derive(Clone, Copy)]
struct Now {
    line: usize,
    fraction: f32,
    step: &'static str,
    detail: &'static str,
    left: usize,
}

fn lines(from: usize) -> slint::ModelRc<slint::SharedString> {
    let log: Vec<slint::SharedString> =
        (from..from + 13).map(|i| format!("  unit {i}      1.6 s  Compiled").into()).collect();
    Rc::new(slint::VecModel::from(log)).into()
}

fn say_log(w: &ProgressWindow, now: Now) {
    w.set_log(lines(now.line));
    w.set_log_part(0.1);
    w.set_log_at(0.9 - now.line as f32 * 0.001);
}

fn say_step(w: &ProgressWindow, now: Now) {
    w.invoke_say(now.step.into(), now.detail.into(), format!("about {} min left", now.left).into(), now.fraction);
}

fn window(size: (u32, u32)) -> (ProgressWindow, Rc<Paper>) {
    let w = ProgressWindow::new().expect("a window");
    let paper = LAST.with(|l| l.borrow().clone()).expect("a window was made");
    paper.window.dispatch_event(WindowEvent::ScaleFactorChanged { scale_factor: 1.5 });
    w.set_details_open(size == OPEN);
    w.show().expect("shown");
    resize(&paper, size);
    (w, paper)
}

fn resize(paper: &Paper, (width, height): (u32, u32)) {
    paper.set_size(WindowSize::Physical(PhysicalSize::new(width, height)));
}

/// A frame: drawn into the surface, and the part said to have changed copied to the screen (`shown`), as softbuffer does.
fn draw(paper: &Paper, (into, shown): &mut (Vec<Rgb8Pixel>, Vec<Rgb8Pixel>)) {
    slint::platform::update_timers_and_animations();
    let size = paper.size.get();
    if into.len() != (size.width * size.height) as usize {
        *shown = vec![Rgb8Pixel::default(); (size.width * size.height) as usize];
        // (a surface of another size starts empty: all of it is drawn, as softbuffer's age of 0 says)
        *into = vec![Rgb8Pixel::default(); (size.width * size.height) as usize];
        paper.renderer.set_repaint_buffer_type(RepaintBufferType::NewBuffer);
    } else {
        paper.renderer.set_repaint_buffer_type(RepaintBufferType::ReusedBuffer);
    }
    let width = size.width as usize;
    let changed = paper.renderer.render(into, width);
    for (at, part) in changed.iter() {
        for y in at.y as usize..at.y as usize + part.height as usize {
            let row = y * width + at.x as usize..y * width + at.x as usize + part.width as usize;
            shown[row.clone()].copy_from_slice(&into[row]);
        }
    }
}

/// The pixels on the screen against those of a window that was never anything else.
fn same((_, kept): &(Vec<Rgb8Pixel>, Vec<Rgb8Pixel>), now: Now, size: (u32, u32), what: &str) {
    let (fresh, paper) = window(size);
    if size == OPEN {
        say_log(&fresh, now);
    }
    say_step(&fresh, now);
    let mut whole = Default::default();
    draw(&paper, &mut whole);
    let whole = whole.0;
    let row = |i: usize| i / size.0 as usize;
    let wrong: Vec<usize> = (0..kept.len()).filter(|&i| kept[i] != whole[i]).map(row).collect();
    if let (Some(first), Some(last)) = (wrong.first(), wrong.last()) {
        panic!("{what}: {} pixels are not what the window shows, in rows {first} to {last}", wrong.len());
    }
}

#[test]
fn every_line_that_changes_is_drawn_again_with_the_log_open() {
    slint::platform::set_platform(Box::new(NoScreen)).expect("no platform before");
    let (w, paper) = window(CLOSED);
    let mut kept = Default::default();
    let mut now = Now { line: 0, fraction: 0.01, step: "Reading your game files", detail: "Step 2 of 7", left: 12 };
    say_step(&w, now);
    draw(&paper, &mut kept);
    same(&kept, now, CLOSED, "just opened");

    // (Details pressed: drawn once in the old size, then in the new)
    w.set_details_open(true);
    say_log(&w, now);
    draw(&paper, &mut kept);
    resize(&paper, OPEN);
    draw(&paper, &mut kept);
    same(&kept, now, OPEN, "Details pressed");

    // (long enough for the log to pass 1,024 texts several times: what the toolkit keeps count of)
    for i in 1..400usize {
        now.line += 3;
        say_log(&w, now);
        draw(&paper, &mut kept);
        if i % 20 == 0 {
            now.fraction += 0.01;
            now.left = 30 - i / 20;
            (now.step, now.detail) = match i {
                0..200 => ("Compiling the game", "Step 4 of 7"),
                200..220 => ("Putting the game folder together", "Step 5 of 7"),
                _ => ("Preparing the shaders", "Step 6 of 7"),
            };
            say_step(&w, now);
            draw(&paper, &mut kept);
            same(&kept, now, OPEN, &format!("frame {i}"));
        }
    }
}

/// A page opened with its lower part under the screen's edge, where Windows keeps nothing of what is drawn, then moved
/// up: the part that came in has to be drawn, though nothing in it changed.
#[test]
fn a_page_is_whole_once_the_part_outside_the_screen_comes_in() {
    slint::platform::set_platform(Box::new(NoScreen)).expect("no platform before");
    let w = PageWindow::new().expect("a window");
    let paper = LAST.with(|l| l.borrow().clone()).expect("a window was made");
    w.set_heading("What's new in this version".into());
    w.set_text("A line of what is new, long enough to be wrapped.\n\n".repeat(40).into());
    w.set_buttons(Rc::new(slint::VecModel::from(vec!["Back".into()])).into());
    w.show().expect("shown");
    let (width, height) = (760, 700);
    // (longer than the screen: as high as it lets it be, its text scrolled)
    w.set_most(height as f32);
    resize(&paper, (width, height));
    let mut kept = Default::default();
    // (the frame after a window's first draws all of it once more)
    draw(&paper, &mut kept);
    draw(&paper, &mut kept);
    let whole = kept.1.clone();
    let edge = 400 * width as usize;
    assert!(whole[edge..].iter().any(|p| *p != whole[edge]), "something is drawn there: the button");

    kept.1[edge..].fill(Rgb8Pixel::new(255, 255, 255));
    draw(&paper, &mut kept);
    assert!(kept.1 != whole, "nothing changed, so nothing is drawn: the fault");
    w.invoke_again();
    draw(&paper, &mut kept);
    let row = |i: usize| i / width as usize;
    let wrong: Vec<usize> = (0..whole.len()).filter(|&i| kept.1[i] != whole[i]).map(row).collect();
    assert!(wrong.is_empty(), "all of it is drawn again, but rows {:?} to {:?}", wrong.first(), wrong.last());
}
