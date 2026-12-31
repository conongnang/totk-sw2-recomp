use serde_json::{Value, json};

use super::*;
use crate::input::Popout;
use crate::input::nav as navb;
use crate::shadow::{Grants, Shadow};

const ALL: Grants = Grants { hud: true, window: true, settings: true, world: true };

struct Ui {
    core: Core,
    shadow: Shadow,
}

impl Ui {
    fn new() -> Self {
        Self { core: Core::new(), shadow: Shadow::default() }
    }

    fn commit(&mut self, b: Value) {
        let changes = self.shadow.commit(&b, ALL, &|_| Ok(())).expect("a batch the main thread keeps");
        self.core.apply(Msg::Batch { mod_serial: 1, id: Arc::from("test"), name: Arc::from("Test"), changes });
    }

    fn tick(&mut self, i: &Input) -> Option<Frame> {
        self.core.tick(i, 1920, 1080)
    }
}

#[test]
fn an_idle_tree_makes_no_frame_and_paints_nothing() {
    let mut u = Ui::new();
    u.commit(json!([["style", 1, {"padding": 8, "background": "$surface", "borderRadius": 6}],
        ["create", 1, "Box", {"style": 1}], ["create", 2, "Text", null], ["insert", 1, 2, 0], ["text", 2, "Hello"],
        ["mount", 1, "hud", {"region": "top-left"}]]));
    let idle = Input::default();
    let f = u.tick(&idle).expect("the first frame");
    assert!(!f.list.quads.is_empty(), "a box and glyphs");
    let painted = u.core.work.paints;
    for _ in 0..100 {
        assert!(u.tick(&idle).is_none());
    }
    assert_eq!(u.core.work.paints, painted, "nothing painted again");
    assert_eq!(u.core.work.idle, 100);
    u.commit(json!([["text", 2, "Hello again"]]));
    assert!(u.tick(&idle).is_some());
    assert_eq!(u.core.work.paints, painted + 1, "the one root painted again");
}

#[test]
fn another_menu_language_lays_every_text_out_again_in_its_fonts_once() {
    // (#3152: the texts' locale says which font draws a Han letter first; Japanese keeps English's text sizes, so no
    //  retheme hides a missing relayout)
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Text", null], ["text", 1, "設定"], ["mount", 1, "hud", null]]));
    let idle = Input::default();
    u.tick(&idle).expect("the first frame");
    assert!(!u.core.texts.is_empty(), "the text laid out");
    let painted = u.core.work.paints;
    u.core.apply(Msg::Language("ja".into()));
    assert!(u.core.texts.is_empty(), "the texts laid out in the other language are dropped");
    assert!(u.core.mods[&1].all_dirty, "the mod's roots are laid out again");
    assert!(!u.core.fonts.set_language("ja"), "the fonts are in Japanese");
    assert!(u.tick(&idle).is_some());
    assert_eq!(u.core.work.paints, painted + 1, "painted again in Japanese");
    u.core.apply(Msg::Language("ja".into()));
    assert!(u.tick(&idle).is_none(), "the same language again changes nothing");
}

#[test]
fn a_box_is_laid_out_by_its_style() {
    let mut u = Ui::new();
    u.commit(json!([["style", 1, {"size": {"width": 300, "height": 100}, "padding": 10}],
        ["style", 2, {"flexGrow": 1}], ["create", 1, "Box", {"style": 1}], ["create", 2, "Box", {"style": 2}],
        ["insert", 1, 2, 0], ["mount", 1, "hud", null]]));
    u.tick(&Input::default());
    let r = u.core.layout_of(1, 1).unwrap();
    assert_eq!((r[2], r[3]), (300.0, 100.0));
    let c = u.core.layout_of(1, 2).unwrap();
    assert_eq!((c[0] - r[0], c[1] - r[1]), (10.0, 10.0));
    assert_eq!(c[2], 280.0);
}

#[test]
fn rtl_mirrors_a_row_and_its_inline_padding() {
    let mut u = Ui::new();
    u.commit(
        json!([["style", 1, {"size": {"width": 400}, "flexDirection": "row", "padding": {"right": 20}, "direction": "rtl"}],
        ["style", 2, {"size": {"width": 50, "height": 10}}],
        ["create", 1, "Box", {"style": 1}], ["create", 2, "Box", {"style": 2}], ["create", 3, "Box", {"style": 2}],
        ["insert", 1, 2, 0], ["insert", 1, 3, 0], ["mount", 1, "hud", null]]),
    );
    u.tick(&Input::default());
    let root = u.core.layout_of(1, 1).unwrap();
    let first = u.core.layout_of(1, 2).unwrap();
    let second = u.core.layout_of(1, 3).unwrap();
    assert_eq!(first[0] - root[0], 400.0 - 20.0 - 50.0, "the first child at the right, inside the right padding");
    assert!(second[0] < first[0]);
}

fn window(u: &mut Ui) {
    u.commit(json!([["create", 1, "Window", {"title": "W", "onClose": true}],
        ["create", 2, "Pressable", {"onPress": true, "onFocus": true}], ["create", 3, "Pressable", {"onPress": true}],
        ["style", 91, {"size": {"width": 540, "height": 60}}], ["create", 4, "Slider", {"style": 91, "min": 0, "max": 10, "step": 1, "value": 5, "onChange": true}],
        ["style", 1, {"size": {"height": 60}}], ["set", 2, {"style": 1}], ["set", 3, {"style": 1}],
        ["insert", 1, 2, 0], ["insert", 1, 3, 0], ["insert", 1, 4, 0], ["mount", 1, "window", {"focus": true}]]));
}

#[test]
fn a_window_mounted_with_the_focus_walks_by_the_controller() {
    let mut u = Ui::new();
    window(&mut u);
    u.tick(&Input::default());
    assert_eq!(u.core.focused(), (Some((1, 1)), Some((1, 2))), "its first control");
    assert!(u.core.output().flags & out::FOCUS != 0);
    let evs = u.core.take_events();
    assert!(evs.iter().any(|e| e.node == 2 && e.kind == Ev::Focus));
    u.tick(&Input { nav: navb::DOWN, ..Input::default() });
    assert_eq!(u.core.focused().1, Some((1, 3)));
    u.tick(&Input { nav: navb::CONFIRM, ..Input::default() });
    assert!(u.core.take_events().iter().any(|e| e.node == 3 && e.kind == Ev::Press));
    u.tick(&Input { nav: navb::DOWN, ..Input::default() });
    u.tick(&Input { nav: navb::RIGHT, ..Input::default() });
    let e = u.core.take_events();
    assert!(e.iter().any(|e| e.node == 4 && e.payload == Payload::Number(6.0)), "{e:?}");
    u.tick(&Input { nav: navb::BACK, ..Input::default() });
    assert!(u.core.take_events().iter().any(|e| e.node == 1 && e.kind == Ev::Close));
    assert_eq!(u.core.focused().0, None, "the game has the input back");
}

/// A row of two Choices with `focusEnter` is one stop: Up and Down pass it by its first, Left and Right do nothing until
/// Confirm enters it. The directions go between the two then, changing neither and never out of the row, Confirm opens the
/// one's list, and Back leaves the row, not the window.
#[test]
fn a_focus_enter_row_is_one_stop_that_confirm_enters_and_back_leaves() {
    let mut u = Ui::new();
    let mut ops = vec![
        json!(["create", 1, "Window", {"title": "W"}]),
        json!(["style", 1, {"flexDirection": "row", "gap": 8}]),
        json!(["style", 2, {"size": {"width": 120, "height": 40}}]),
    ];
    for id in [3, 6] {
        ops.push(json!(["create", id, "Box", {"style": 1, "focusRow": true, "focusEnter": true}]));
        for c in [id + 1, id + 2] {
            ops.push(
                json!(["create", c, "Choice", {"style": 2, "options": ["None", "L"], "value": 0, "onChange": true}]),
            );
            ops.push(json!(["insert", id, c, 0]));
        }
        ops.push(json!(["insert", 1, id, 0]));
    }
    ops.push(json!(["mount", 1, "window", {"focus": true}]));
    u.commit(json!(ops));
    u.tick(&Input::default());
    let mut go = |nav: u32| {
        u.tick(&Input { nav, ..Input::default() });
        let changed = u.core.take_events().iter().any(|e| e.kind == Ev::Change);
        assert!(!changed, "no value changed");
        (u.core.focused().1.map(|k| k.1), u.core.widgets.popup.is_some())
    };
    assert_eq!(go(navb::DOWN), (Some(7), false), "Down: the next row's first");
    assert_eq!(go(navb::UP), (Some(4), false), "Up: back to the first row's");
    assert_eq!(go(navb::RIGHT), (Some(4), false), "Right before Confirm: nothing");
    assert_eq!(go(navb::CONFIRM), (Some(4), false), "Confirm enters the row");
    assert_eq!(go(navb::RIGHT), (Some(5), false));
    assert_eq!(go(navb::RIGHT), (Some(5), false), "its last");
    assert_eq!(go(navb::CONFIRM), (Some(5), true), "Confirm again: the second's list");
    assert_eq!(go(navb::BACK), (Some(5), false), "Back shuts the list");
    assert_eq!(go(navb::LEFT), (Some(4), false), "the row still entered");
    assert_eq!(go(navb::DOWN), (Some(5), false), "Down: the one after, as Right");
    assert_eq!(go(navb::DOWN), (Some(5), false), "and not out of the row");
    assert_eq!(go(navb::UP), (Some(4), false), "Up: the one before, as Left");
    assert_eq!(go(navb::UP), (Some(4), false));
    assert_eq!(go(navb::RIGHT), (Some(5), false));
    assert_eq!(go(navb::BACK), (Some(5), false), "Back leaves the row");
    assert_eq!(go(navb::DOWN), (Some(7), false), "then Down goes to the next one's first");
    assert_eq!(go(navb::RIGHT), (Some(7), false), "which is not entered");
    assert_eq!(go(navb::CONFIRM), (Some(7), false));
    assert_eq!(go(navb::BACK), (Some(7), false), "Back leaves the row, not the window");
    go(navb::BACK);
    assert_eq!(u.core.focused().0, None, "Back again: the window's");
}

/// A wrapped `focusEnter` row, its two buttons one over the other, is one stop all the same: Down from its first goes past
/// the row, not to its second and back, and Up from the button under it goes to its first.
#[test]
fn a_wrapped_focus_enter_row_is_passed_in_one_step() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W"}],
        ["style", 1, {"size": {"width": 200}, "flexDirection": "row", "flexWrap": "wrap"}],
        ["style", 2, {"size": {"width": 150, "height": 40}}],
        ["create", 2, "Box", {"style": 1, "focusRow": true, "focusEnter": true}],
        ["create", 3, "Pressable", {"style": 2, "onPress": true}], ["create", 4, "Pressable", {"style": 2, "onPress": true}],
        ["create", 5, "Pressable", {"style": 2, "onPress": true}],
        ["insert", 2, 3, 0], ["insert", 2, 4, 0], ["insert", 1, 2, 0], ["insert", 1, 5, 0],
        ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    let top = |u: &Ui, id: u32| u.core.hit((1, id)).unwrap().rect[1];
    assert!(top(&u, 4) > top(&u, 3), "the row wraps");
    let mut go = |nav: u32| {
        u.tick(&Input { nav, ..Input::default() });
        u.core.focused().1.map(|k| k.1)
    };
    assert_eq!(go(0), Some(3));
    assert_eq!(go(navb::DOWN), Some(5), "Down: past the row");
    assert_eq!(go(navb::UP), Some(3), "Up: the row, at its first");
    go(navb::CONFIRM);
    assert_eq!(go(navb::DOWN), Some(4), "entered, Down: its second");
    assert_eq!(go(navb::DOWN), Some(4), "and not out of it");
    go(navb::BACK);
    assert_eq!(go(navb::DOWN), Some(5), "left at its second, Down: past the row");
}

/// Back in a window closes that window, whatever row is entered in another one.
#[test]
fn a_row_entered_in_one_window_takes_no_back_from_another() {
    let mut u = Ui::new();
    u.commit(json!([["style", 2, {"size": {"width": 150, "height": 40}}],
        ["create", 10, "Window", {"title": "Other", "x": 900, "y": 100, "width": 300, "onClose": true}],
        ["create", 11, "Pressable", {"style": 2, "onPress": true}], ["insert", 10, 11, 0], ["mount", 10, "window", null],
        ["create", 1, "Window", {"title": "W", "x": 100, "y": 100, "width": 600, "onClose": true}],
        ["create", 2, "Box", {"focusRow": true, "focusEnter": true}],
        ["create", 3, "Pressable", {"style": 2, "onPress": true}], ["create", 4, "Pressable", {"style": 2, "onPress": true}],
        ["insert", 2, 3, 0], ["insert", 2, 4, 0], ["insert", 1, 2, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    u.tick(&Input { nav: navb::CONFIRM, ..Input::default() });
    let other = u.core.window_frame((1, 10)).unwrap();
    let title = [other[0] + 60.0, other[1] + 10.0];
    let at = Input { pointer: title, flags: flag::POINTER_IN, ..Input::default() };
    u.tick(&Input { pressed: button::LEFT, buttons: button::LEFT, ..at.clone() });
    u.tick(&Input { released: button::LEFT, ..at });
    assert_eq!(u.core.focused().0, Some((1, 10)), "the other window has the input");
    u.core.take_events();
    u.tick(&Input { nav: navb::BACK, ..Input::default() });
    let closed: Vec<u32> = u.core.take_events().iter().filter(|e| e.kind == Ev::Close).map(|e| e.node).collect();
    assert_eq!(closed, [10], "the first Back closes it");
}

/// In an entered row a control that the directions alone work keeps them: Left and Right step a Slider, Up and Down walk
/// a List's items. The other two directions go between the controls, and Down past a List's last item too.
#[test]
fn an_entered_rows_slider_and_list_keep_the_directions_that_change_them() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W", "width": 900}],
        ["style", 1, {"flexDirection": "row", "gap": 8}], ["style", 2, {"size": {"width": 200, "height": 80}}],
        ["create", 2, "Box", {"style": 1, "focusRow": true, "focusEnter": true}],
        ["create", 3, "Slider", {"style": 2, "min": 0, "max": 10, "step": 1, "value": 5, "onChange": true}],
        ["create", 4, "List", {"style": 2, "count": 2, "itemSize": 40, "selected": 0, "onChange": true}],
        ["create", 5, "Pressable", {"style": 2, "onPress": true}],
        ["insert", 2, 3, 0], ["insert", 2, 4, 0], ["insert", 2, 5, 0], ["insert", 1, 2, 0],
        ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    let mut go = |nav: u32| {
        u.tick(&Input { nav, ..Input::default() });
        let changed = u.core.take_events().into_iter().find(|e| e.kind == Ev::Change).map(|e| e.payload);
        (u.core.focused().1.map(|k| k.1), changed)
    };
    assert_eq!(go(navb::RIGHT), (Some(3), None), "not entered: the Slider keeps its value");
    assert_eq!(go(navb::CONFIRM), (Some(3), None));
    assert_eq!(go(navb::RIGHT), (Some(3), Some(Payload::Number(6.0))), "Right steps the Slider");
    assert_eq!(go(navb::DOWN), (Some(4), None), "Down: the List");
    assert_eq!(go(navb::DOWN), (Some(4), Some(Payload::Number(1.0))), "Down: its second item");
    assert_eq!(go(navb::DOWN), (Some(5), None), "past its last: the button");
    assert_eq!(go(navb::LEFT), (Some(4), None), "Left: back to the List");
    assert_eq!(go(navb::LEFT), (Some(3), None), "Left: on to the Slider");
}

/// A `focusEnter` row whose first control is a List is passed in one step too, its item unchanged, until Confirm enters it.
#[test]
fn a_focus_enter_row_that_starts_with_a_list_is_passed_in_one_step() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W", "width": 900}],
        ["style", 1, {"flexDirection": "row", "gap": 8}], ["style", 2, {"size": {"width": 200, "height": 80}}],
        ["create", 2, "Pressable", {"style": 2, "onPress": true}],
        ["create", 3, "Box", {"style": 1, "focusRow": true, "focusEnter": true}],
        ["create", 4, "List", {"style": 2, "count": 3, "itemSize": 40, "selected": 1, "onChange": true}],
        ["create", 5, "Pressable", {"style": 2, "onPress": true}], ["create", 6, "Pressable", {"style": 2, "onPress": true}],
        ["insert", 3, 4, 0], ["insert", 3, 5, 0], ["insert", 1, 2, 0], ["insert", 1, 3, 0], ["insert", 1, 6, 0],
        ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    let mut go = |nav: u32| {
        u.tick(&Input { nav, ..Input::default() });
        let changed = u.core.take_events().into_iter().find(|e| e.kind == Ev::Change).map(|e| e.payload);
        (u.core.focused().1.map(|k| k.1), changed)
    };
    assert_eq!(go(navb::DOWN), (Some(4), None), "the row, at its List");
    assert_eq!(go(navb::DOWN), (Some(6), None), "Down: past the row, the List's item kept");
    assert_eq!(go(navb::UP), (Some(4), None));
    assert_eq!(go(navb::UP), (Some(2), None), "Up: past the row, the List's item kept");
    go(navb::DOWN);
    go(navb::CONFIRM);
    assert_eq!(go(navb::DOWN), (Some(4), Some(Payload::Number(2.0))), "entered, Down: the List's next item");
}

/// Left and Right on an entered row's Tabs stay on them past either end, on a page whose banner has a menu too: the tab
/// bar's way to that menu is not the row's, which Back alone leaves.
#[test]
fn an_entered_rows_tabs_do_not_go_to_the_banners_menu() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W", "width": 900}],
        ["style", 1, {"flexDirection": "row", "gap": 8}], ["style", 2, {"size": {"width": 300, "height": 80}}],
        ["create", 2, "Choice", {"options": ["Save", "Quit"], "value": -1, "banner": true, "name": "power", "onChange": true}],
        ["create", 3, "Box", {"style": 1, "focusRow": true, "focusEnter": true}],
        ["create", 4, "Pressable", {"style": 2, "onPress": true}],
        ["create", 5, "Tabs", {"style": 2, "titles": ["A", "B"], "selected": 1, "onChange": true}],
        ["insert", 3, 4, 0], ["insert", 3, 5, 0], ["insert", 1, 2, 0], ["insert", 1, 3, 0],
        ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    u.core.set_focus(Some((1, 4)));
    // (the tab asked for is set, as a page does)
    let mut go = |nav: u32| {
        u.tick(&Input { nav, ..Input::default() });
        let tab = u.core.take_events().into_iter().find(|e| e.node == 5 && e.kind == Ev::Change).map(|e| e.payload);
        if let Some(Payload::Number(n)) = tab {
            u.commit(json!([["set", 5, {"selected": u32::from(n > 0.0)}]]));
            u.tick(&Input::default());
        }
        (u.core.focused().1.map(|k| k.1), u.core.entered.is_some(), tab)
    };
    let to = |n: f64| Some(Payload::Number(n));
    assert_eq!(go(navb::CONFIRM), (Some(4), true, None), "the row entered");
    assert_eq!(go(navb::RIGHT), (Some(5), true, None), "its Tabs");
    assert_eq!(go(navb::RIGHT), (Some(5), true, to(0.0)), "Right on the last tab: round to the first");
    assert_eq!(go(navb::LEFT), (Some(5), true, to(1.0)), "Left on the first tab: round to the last");
    assert_eq!(go(navb::LEFT), (Some(5), true, to(0.0)));
    assert_eq!(go(navb::BACK), (Some(5), false, None), "Back leaves the row");
}

#[test]
fn a_click_presses_and_a_click_outside_gives_the_input_back() {
    let mut u = Ui::new();
    window(&mut u);
    u.tick(&Input::default());
    let r = u.core.hit((1, 3)).unwrap().rect;
    let p = [(r[0] + r[2]) * 0.5, (r[1] + r[3]) * 0.5];
    u.tick(&Input {
        pointer: p,
        pressed: button::LEFT,
        buttons: button::LEFT,
        flags: flag::POINTER_IN,
        ..Input::default()
    });
    u.tick(&Input { pointer: p, released: button::LEFT, flags: flag::POINTER_IN, ..Input::default() });
    assert!(u.core.take_events().iter().any(|e| e.node == 3 && e.kind == Ev::Press));
    u.tick(&Input { pointer: [5.0, 5.0], pressed: button::LEFT, flags: flag::POINTER_IN, ..Input::default() });
    assert_eq!(u.core.focused().0, None);
}

#[test]
fn a_lists_row_clicked_is_selected_and_pressed() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", null], ["style", 1, {"size": {"height": 200}}],
        ["create", 2, "List", {"count": 3, "itemSize": 40, "style": 1, "onPress": true, "onChange": true}],
        ["insert", 1, 2, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    u.core.take_events();
    let r = u.core.hit((1, 2)).unwrap().rect;
    let p = [(r[0] + r[2]) * 0.5, r[1] + 60.0]; // (row 1: 40 to 80 px down; at 1080 lines a virtual px is one)
    u.tick(&Input {
        pointer: p,
        pressed: button::LEFT,
        buttons: button::LEFT,
        flags: flag::POINTER_IN,
        ..Input::default()
    });
    u.tick(&Input { pointer: p, released: button::LEFT, flags: flag::POINTER_IN, ..Input::default() });
    let e = u.core.take_events();
    assert!(e.iter().any(|e| e.node == 2 && e.kind == Ev::Change && e.payload == Payload::Number(1.0)), "{e:?}");
    assert!(e.iter().any(|e| e.node == 2 && e.kind == Ev::Press && e.payload == Payload::Number(1.0)), "{e:?}");
}

#[test]
fn a_virtualised_list_asks_for_the_items_that_show() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", null], ["style", 1, {"size": {"height": 400}}],
        ["create", 2, "List", {"count": 10000, "itemSize": 40, "style": 1, "onRange": true, "onChange": true}],
        ["insert", 1, 2, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    let e = u.core.take_events();
    assert!(e.iter().any(|e| e.node == 2 && e.payload == Payload::Range(0, 14)), "{e:?}");
    u.tick(&Input::default());
    // (the focus is on the list, the window's first control: Down walks its selection past its view, and far enough
    //  that the rows asked for, four to spare each side, no longer start at 0)
    for _ in 0..20 {
        u.tick(&Input { nav: navb::DOWN, ..Input::default() });
    }
    // (its scroll eases to the row reached: there a moment later)
    u.tick(&Input { dt: 1.0, ..Input::default() });
    let e = u.core.take_events();
    assert!(e.iter().any(|e| e.kind == Ev::Change && e.payload == Payload::Number(0.0)), "the first Down: row 0 {e:?}");
    assert!(e.iter().any(|e| e.kind == Ev::Change && e.payload == Payload::Number(19.0)), "{e:?}");
    assert!(e.iter().any(|e| e.kind == Ev::Range && matches!(e.payload, Payload::Range(f, _) if f > 0)), "{e:?}");
}

/// A window with a Scroll or a List (node 2) 100 high in `style`, of `rows` rows 30 high (nodes 10 on, Pressables) and
/// `props` more, at rest.
fn bordered(kind: &str, style: &Value, rows: u32, props: &Value) -> Ui {
    let mut outer = json!({"size": {"width": 200, "height": 100}, "flexShrink": 0, "flexDirection": "column"});
    outer.as_object_mut().unwrap().extend(style.as_object().unwrap().clone());
    let mut own = if kind == "List" { json!({"count": rows, "itemSize": 30}) } else { json!({}) };
    own.as_object_mut().unwrap().extend(props.as_object().unwrap().clone());
    own["style"] = json!(1);
    let mut b = vec![
        json!(["style", 1, outer]),
        json!(["style", 2, {"size": {"height": 30}, "flexShrink": 0}]),
        json!(["create", 1, "Window", null]),
        json!(["create", 2, kind, own]),
        json!(["insert", 1, 2, 0]),
    ];
    for id in 10..10 + rows {
        b.push(json!(["create", id, if kind == "List" { "Box" } else { "Pressable" }, {"style": 2}]));
        b.push(json!(["insert", 2, id, 0]));
    }
    b.push(json!(["mount", 1, "window", {"focus": true}]));
    let mut u = Ui::new();
    u.commit(Value::Array(b));
    at_rest(&mut u);
    u
}

fn at_rest(u: &mut Ui) {
    for _ in 0..4 {
        u.tick(&Input { dt: 1.0, ..Input::default() });
    }
}

/// How far row `n`'s top and bottom are inside [`bordered`]'s borders (`top` and `bottom` wide), as scrolled now.
fn room_round(u: &Ui, n: u32, top: f32, bottom: f32) -> [f32; 2] {
    let (all, row) = (u.core.layout_of(1, 2).unwrap(), u.core.layout_of(1, 10 + n).unwrap());
    let at = row[1] - u.core.scroll_of((1, 2)).0;
    [at - (all[1] + top), all[1] + all[3] - bottom - (at + row[3])]
}

/// A Scroll and a List with a border scroll until the end of what they hold is at the border's inner edge, and what
/// fits inside the border does not scroll.
#[test]
fn a_bordered_scroll_and_list_scroll_to_their_very_end() {
    for (border, top, bottom) in [
        (json!(0), 0.0, 0.0),
        (json!(1), 1.0, 1.0),
        (json!(8), 8.0, 8.0),
        (json!({"top": 6}), 6.0, 0.0),
        (json!({"bottom": 6}), 0.0, 6.0),
        (json!({"left": 6, "right": 6}), 0.0, 0.0),
    ] {
        for kind in ["Scroll", "List"] {
            let case = format!("{kind}, {border}");
            let u = bordered(kind, &json!({"border": border}), 5, &json!({"follow": "end"}));
            assert_eq!(u.core.scroll_most((1, 2)), 5.0 * 30.0 - (100.0 - top - bottom), "{case}");
            assert_eq!(room_round(&u, 4, top, bottom)[1], 0.0, "{case}: the last row's foot is at the border");
            // (three rows take 90: they fit until the border leaves them less)
            let most = (90.0 - (100.0 - top - bottom)).max(0.0);
            assert_eq!(
                bordered(kind, &json!({"border": border}), 3, &json!({})).core.scroll_most((1, 2)),
                most,
                "{case}"
            );
        }
        // (its padding scrolls with what it holds: all of it shows past the last row)
        let style = json!({"border": border, "padding": 12});
        let u = bordered("Scroll", &style, 5, &json!({"follow": "end"}));
        assert_eq!(room_round(&u, 4, top, bottom)[1], 12.0, "{border}: the padding under the last row");
        assert_eq!(bordered("Scroll", &style, 2, &json!({})).core.scroll_most((1, 2)), 0.0, "{border}: two rows fit");
    }
}

/// What exactly fits inside a border of a fraction of a pixel does not scroll by what rounding the layout adds, wherever
/// the box is.
#[test]
fn what_fits_inside_a_border_of_a_fraction_does_not_scroll() {
    for kind in ["Scroll", "List"] {
        for border in [0.4f32, 0.5, 1.3, 1.5, 2.6] {
            for over in [0.0f32, 0.2, 0.3, 0.5, 0.7] {
                let high = 90.0 + 2.0 * border;
                let style = json!({"border": border, "margin": {"top": over}, "size": {"width": 200, "height": high}});
                let most = bordered(kind, &style, 3, &json!({})).core.scroll_most((1, 2));
                assert_eq!(most, 0.0, "{kind}, a border of {border}, {over} down");
            }
        }
    }
}

/// A List with no height of its own is as tall as its rows and its border: all of each row shows.
#[test]
fn a_bordered_list_with_no_height_is_as_tall_as_its_rows_and_its_border() {
    for sizing in ["borderBox", "contentBox"] {
        for (count, high) in [(3, 90.0), (100, 480.0)] {
            let mut u = Ui::new();
            u.commit(json!([["style", 1, {"border": {"top": 2, "bottom": 5}, "boxSizing": sizing, "flexShrink": 0}],
                ["create", 1, "Window", null], ["create", 2, "List", {"count": count, "itemSize": 30, "style": 1}],
                ["insert", 1, 2, 0], ["mount", 1, "window", {"focus": true}]]));
            u.tick(&Input::default());
            assert_eq!(u.core.layout_of(1, 2).map(|r| r[3]), Some(high + 7.0), "{sizing}, {count}");
            #[allow(clippy::cast_precision_loss)]
            let most = count as f32 * 30.0 - high;
            assert_eq!(u.core.scroll_most((1, 2)), most, "{sizing}, {count}");
        }
    }
    // (a border in percent is of its parent's width: 10 of 200)
    for sizing in ["borderBox", "contentBox"] {
        let mut u = Ui::new();
        u.commit(json!([["style", 1, {"border": {"top": "5%", "bottom": "5%"}, "boxSizing": sizing, "flexShrink": 0}],
            ["style", 2, {"size": {"width": 200}, "flexDirection": "column"}], ["create", 1, "Window", null],
            ["create", 3, "Box", {"style": 2}], ["insert", 1, 3, 0],
            ["create", 2, "List", {"count": 3, "itemSize": 30, "style": 1}], ["insert", 3, 2, 0],
            ["mount", 1, "window", {"focus": true}]]));
        for count in [3, 4] {
            u.commit(json!([["set", 2, {"count": count}]]));
            u.tick(&Input::default());
            #[allow(clippy::cast_precision_loss)]
            let high = count as f32 * 30.0 + 20.0;
            assert_eq!(u.core.layout_of(1, 2).map(|r| r[3]), Some(high), "{sizing}, {count} in percent");
            assert_eq!(u.core.layout_of(1, 3).map(|r| r[3]), Some(high), "{sizing}, {count}: the box round it");
            assert_eq!(u.core.scroll_most((1, 2)), 0.0, "{sizing}, {count} in percent");
        }
    }
}

/// A List that is another List's row keeps the row's height whatever its border, and scrolls to its own last row.
#[test]
fn a_bordered_list_in_a_lists_row_keeps_the_rows_height() {
    for (border, edges) in [(json!({"top": "5%", "bottom": "5%"}), 20.0), (json!({"top": 10, "bottom": 10}), 20.0)] {
        let mut u = Ui::new();
        u.commit(json!([["style", 1, {"border": border}], ["style", 2, {"size": {"width": 200, "height": 160}}],
            ["create", 1, "Window", null], ["create", 2, "List", {"count": 2, "itemSize": 60, "style": 2}],
            ["insert", 1, 2, 0], ["create", 3, "List", {"count": 3, "itemSize": 30, "style": 1}], ["insert", 2, 3, 0],
            ["create", 4, "Box", {}], ["insert", 2, 4, 0], ["mount", 1, "window", {"focus": true}]]));
        u.tick(&Input::default());
        let at = |id| u.core.layout_of(1, id).unwrap();
        assert_eq!(at(3)[3], 60.0, "{border}: as tall as the row");
        assert_eq!(at(3)[1] + at(3)[3], at(4)[1], "{border}: the next row under it");
        assert_eq!(u.core.scroll_most((1, 3)), 90.0 - (60.0 - edges), "{border}: to its last row");
    }
}

/// A bordered List's scroll bar, partly out of the view of the Scroll round it, is taken where it is painted: a click on
/// what shows of its thumb is no click on a row.
#[test]
fn a_scrollbar_cut_by_the_view_round_it_is_taken_where_it_is_painted() {
    let mut u = Ui::new();
    u.commit(json!([
        ["style", 1, {"size": {"width": 300, "height": 200}, "flexShrink": 0, "flexDirection": "column"}],
        ["style", 2, {"size": {"width": 200, "height": 100}, "border": 8, "flexShrink": 0}],
        ["style", 3, {"size": {"height": 400}, "flexShrink": 0}],
        ["create", 1, "Window", null], ["create", 3, "Scroll", {"style": 1}], ["insert", 1, 3, 0],
        ["create", 2, "List", {"count": 3, "itemSize": 30, "style": 2, "onChange": true}], ["insert", 3, 2, 0],
        ["create", 4, "Box", {"style": 3}], ["insert", 3, 4, 0], ["mount", 1, "window", {"focus": true}]
    ]));
    let at = |p: [f32; 2]| Input { pointer: p, flags: flag::POINTER_IN, ..Input::default() };
    u.tick(&at([0.0; 2]));
    // (the outer view 30 down: the list's box is cut by 30, its thumb, from 16 down in it, by 14)
    u.core.ease_scroll((1, 3), 30.0);
    for _ in 0..4 {
        u.tick(&Input { dt: 1.0, ..at([0.0; 2]) });
    }
    u.core.take_events();
    let h = u.core.hit((1, 2)).unwrap();
    assert!((h.visible[1] - h.rect[1] - 30.0).abs() < 0.01, "cut by the view round it: {h:?}");
    let p = [h.rect[2] - 14.0, h.rect[1] + 33.0];
    u.tick(&Input { pressed: button::LEFT, buttons: button::LEFT, ..at(p) });
    let e = u.core.take_events();
    assert!(!e.iter().any(|e| e.kind == Ev::Change), "no row chosen: {e:?}");
    assert!(matches!(u.core.widgets.drag, Some(Drag::Scroll((1, 2), ..))), "its thumb held");
}

/// A Scroll's `selected` child, a List's row the D-pad goes to, and a control in a bordered Scroll that is itself in
/// another Scroll are brought in to the border's inner edge, not under the border.
#[test]
fn a_row_brought_into_a_bordered_view_shows_whole() {
    let style = json!({"border": {"top": 8, "bottom": 10}});
    let inside = |u: &Ui, n: u32, at: usize, case: &str| {
        let room = room_round(u, n, 8.0, 10.0);
        assert!(room[at].abs() < 0.01, "{case}: {room:?} round row {n}");
    };
    let mut u = bordered("Scroll", &style, 6, &json!({"selected": 0}));
    // (down to it: its foot at the view's; back up: its top at the view's)
    for (row, at) in [(4, 1), (1, 0)] {
        u.commit(json!([["set", 2, {"selected": row}]]));
        at_rest(&mut u);
        inside(&u, row, at, "Scroll");
    }
    let mut u = bordered("List", &style, 6, &json!({"onChange": true}));
    for (key, row, at) in [(navb::DOWN, 5, 1), (navb::UP, 0, 0)] {
        for _ in 0..6 {
            u.tick(&Input { nav: key, ..Input::default() });
        }
        at_rest(&mut u);
        inside(&u, row, at, "by the D-pad");
    }
}

/// The same for a control in a bordered Scroll in another Scroll: its row shows whole at both ends.
#[test]
fn the_focus_in_a_bordered_scroll_in_another_shows_whole() {
    let mut b = vec![
        json!(["style", 1, {"size": {"width": 300, "height": 400}, "flexShrink": 0, "flexDirection": "column"}]),
        json!(["style", 2, {"size": {"width": 200, "height": 100}, "flexShrink": 0, "flexDirection": "column",
            "border": 40}]),
        json!(["style", 3, {"size": {"height": 18}, "flexShrink": 0}]),
        json!(["create", 1, "Window", null]),
        json!(["create", 3, "Scroll", {"style": 1}]),
        json!(["insert", 1, 3, 0]),
        json!(["create", 2, "Scroll", {"style": 2}]),
        json!(["insert", 3, 2, 0]),
    ];
    for id in 10..16 {
        b.push(json!(["create", id, "Pressable", {"style": 3, "onPress": true}]));
        b.push(json!(["insert", 2, id, 0]));
    }
    b.push(json!(["mount", 1, "window", {"focus": true}]));
    let mut u = Ui::new();
    u.commit(Value::Array(b));
    at_rest(&mut u);
    for (key, row) in [(navb::DOWN, 15), (navb::UP, 10)] {
        for _ in 0..6 {
            u.tick(&Input { nav: key, ..Input::default() });
            at_rest(&mut u);
            let h = u.core.hit(u.core.focus.expect("a focus")).expect("on screen");
            let shown = h.visible[3] - h.visible[1];
            assert!((shown - 18.0).abs() < 0.01, "{shown} of node {} shows", h.id);
        }
        assert_eq!(u.core.focus, Some((1, row)));
    }
}

/// The row under the pointer in a List with a border is the one painted there, up to each row's last pixel.
#[test]
fn the_row_under_the_pointer_in_a_bordered_list_is_the_one_shown_there() {
    // (from the box's top: the rows start 8 down)
    for (y, row) in [(9.0, 0.0), (37.0, 0.0), (39.0, 1.0), (67.0, 1.0), (69.0, 2.0)] {
        let mut u = bordered("List", &json!({"border": 8}), 6, &json!({"onChange": true}));
        let r = u.core.hit((1, 2)).unwrap().rect;
        u.core.take_events();
        let p = [r[0] + 60.0, r[1] + y];
        u.tick(&Input {
            pointer: p,
            pressed: button::LEFT,
            buttons: button::LEFT,
            flags: flag::POINTER_IN,
            ..Input::default()
        });
        let e = u.core.take_events();
        assert!(e.iter().any(|e| e.kind == Ev::Change && e.payload == Payload::Number(row)), "{y} down: {e:?}");
    }
}

#[test]
fn a_list_that_grows_changes_and_is_emptied_lays_out_again() {
    // (link-hud's rupee log: a row, then a new one before it, then all gone. Its rows are out of flow, which taffy keeps
    //  in a list of the List's own; laid out with no children the List kept the removed rows there and rounding the
    //  layout read them: "invalid SlotMap key used")
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", null], ["style", 1, {"size": {"height": 200}}],
        ["create", 2, "List", {"count": 1, "itemSize": 40, "style": 1}], ["insert", 1, 2, 0],
        ["create", 10, "Box", null], ["insert", 2, 10, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    u.commit(json!([["set", 2, {"count": 2}], ["create", 11, "Box", null], ["insert", 2, 11, 10]]));
    u.tick(&Input::default());
    assert_eq!(u.core.layout_of(1, 10).map(|r| r[3]), Some(40.0), "a row is an item high");
    u.commit(json!([["set", 2, {"count": 0}], ["remove", 10], ["remove", 11]]));
    u.tick(&Input::default());
    assert!(u.core.layout_of(1, 10).is_none());
    u.commit(json!([["set", 2, {"count": 1}], ["create", 12, "Box", null], ["insert", 2, 12, 0]]));
    u.tick(&Input::default());
    assert!(u.core.layout_of(1, 12).is_some(), "a row again");
}

#[test]
fn layout_events_say_a_nodes_size_once() {
    let mut u = Ui::new();
    u.commit(
        json!([["style", 1, {"size": {"width": 120, "height": 30}}], ["create", 1, "Box", {"style": 1, "onLayout": true}],
        ["mount", 1, "hud", null]]),
    );
    u.tick(&Input::default());
    let e = u.core.take_events();
    assert_eq!(e.iter().filter(|e| e.kind == Ev::Layout).count(), 1);
    assert!(e.iter().any(|e| e.payload == Payload::Size(120.0, 30.0)));
    u.commit(json!([["set", 1, {"style": 1}]]));
    u.tick(&Input::default());
    assert!(u.core.take_events().is_empty(), "the same size: no event");
}

#[test]
fn a_hud_root_hides_with_the_games_hud_unless_alone() {
    let mut u = Ui::new();
    u.commit(json!([["style", 1, {"size": {"width": 10, "height": 10}, "background": "#ff0000"}],
        ["create", 1, "Box", {"style": 1}], ["create", 2, "Box", {"style": 1}],
        ["mount", 1, "hud", null], ["mount", 2, "hud", {"hideWithGame": false}]]));
    let f = u.tick(&Input::default()).unwrap();
    assert_eq!(f.list.quads.len(), 2);
    u.core.apply(Msg::HudHidden(true));
    let f = u.tick(&Input::default()).unwrap();
    assert_eq!(f.list.quads.len(), 1);
}

#[test]
fn the_screen_is_1080_high_and_wider_on_a_wide_one() {
    let (s, v) = screen_for(3840, 2160);
    assert_eq!((s, v), (2.0, [1920.0, 1080.0]));
    let (s, v) = screen_for(3440, 1440);
    assert!((s - 1440.0 / 1080.0).abs() < 1e-5);
    assert!(v[0] > 1920.0);
}

#[test]
fn a_window_painted_before_its_controls_takes_the_focus_when_the_first_shows() {
    // (the Insert menu's page is "Loading…" for a frame or two: its Tabs, when they come, get the focus)
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W"}], ["create", 2, "Text", {}],
        ["insert", 1, 2, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    assert_eq!(u.core.output().focus, None, "nothing to focus yet");
    u.commit(json!([["remove", 2], ["create", 3, "Tabs", {"titles": ["Video", "Audio"], "selected": 0}],
        ["insert", 1, 3, 0]]));
    u.tick(&Input::default());
    assert_eq!(u.core.output().focus.as_deref(), Some("Video"), "the first control that shows");
}

#[test]
fn the_focused_controls_name_is_its_label_else_its_tabs_shown_title_else_its_focus_key() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W"}],
        ["create", 2, "Tabs", {"titles": ["Video", "Audio"], "selected": 1}],
        ["insert", 1, 2, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    let o = u.core.output();
    assert_eq!((o.label.as_deref(), o.focus.as_deref()), (None, Some("Audio")), "a Tabs: no help box title, its tab");
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W"}], ["create", 2, "Pressable", {"focusKey": "@back"}],
        ["insert", 1, 2, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    let o = u.core.output();
    assert_eq!((o.label.as_deref(), o.focus.as_deref()), (None, Some("@back")));
    let c = o.c();
    assert_eq!(c.nfocus, 5);
}

#[test]
fn a_fields_selection_is_copied_once_and_the_focused_controls_label_and_help_are_said() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W"}],
        ["style", 91, {"size": {"width": 540, "height": 60}}], ["create", 2, "TextInput", {"style": 91, "value": "hello world", "label": "Name", "help": "Who it is", "onChange": true}],
        ["insert", 1, 2, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    let o = u.core.output();
    assert_eq!((o.label.as_deref(), o.help.as_deref()), (Some("Name"), Some("Who it is")));
    assert_eq!(o.focus.as_deref(), Some("Name"), "the status's name: its label");
    u.tick(&Input { nav: navb::CONFIRM, ..Input::default() });
    assert!(u.core.output().flags & out::TEXT != 0, "typed into");
    let ctrl = |k: u16| Input { flags: flag::CTRL, keys: vec![k], ..Input::default() };
    u.tick(&ctrl(vk::A));
    u.tick(&ctrl(vk::C));
    let o = u.core.output();
    assert_eq!(o.copy.as_deref(), Some("hello world"));
    assert!(o.c().flags & out::COPY != 0 && o.c().ncopy == 11);
    assert_eq!(u.core.output().copy, None, "said once");
    u.tick(&ctrl(vk::X));
    assert_eq!(u.core.output().copy.as_deref(), Some("hello world"), "cut");
    let evs = u.core.take_events();
    assert!(
        evs.iter().any(|e| e.node == 2 && e.kind == Ev::Change && e.payload == Payload::Text(String::new())),
        "the cut emptied it: {evs:?}"
    );
}

#[test]
fn a_world_root_shows_where_the_main_thread_placed_it_in_a_group_of_its_own() {
    let mut u = Ui::new();
    u.commit(json!([["style", 1, {"size": {"width": 100, "height": 20}}],
        ["create", 1, "World", {"at": {"x": 1, "y": 2, "z": 3}, "occlude": "fade", "style": 1}],
        ["mount", 1, "world", null]]));
    assert!(u.tick(&Input::default()).is_none_or(|f| f.roots.is_empty()), "not placed yet: not shown");
    let place = WorldPlace { fx: 0.5, fy: 0.5, depth: 4.0, alpha: 0.75, metres_px: 0.0, point: [1.0, 2.0, 3.0] };
    u.core.apply(Msg::World { mod_serial: 1, id: 1, place: Some(place) });
    let f = u.tick(&Input::default()).expect("a frame");
    let g = f.roots.first().expect("its group");
    assert_eq!((g.kind, g.occlude, g.alpha), (root::WORLD, u32::from(crate::ops::occlude::FADE), 0.75));
    assert_eq!(g.anchor, [960.0, 540.0]);
    assert_eq!(u.core.layout_of(1, 1).map(|r| [r[0], r[1]]), Some([910.0, 520.0]), "centred above its point");
    u.core.apply(Msg::World { mod_serial: 1, id: 1, place: None });
    assert!(u.tick(&Input::default()).expect("a frame without it").roots.is_empty());
}

#[test]
fn a_slot_is_filled_by_another_mods_root_and_the_focus_walks_into_it() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W"}],
        ["create", 2, "Pressable", {"onPress": true}], ["create", 3, "Slot", {"name": "body"}],
        // (a width of its own: a window is as wide as what it holds, and a slot as wide as its window, so with no width
        //  the filler's control would be laid out 0 wide, never shown to the focus)
        ["style", 1, {"size": {"width": 120, "height": 40}}], ["set", 2, {"style": 1}],
        ["insert", 1, 2, 0], ["insert", 1, 3, 0], ["mount", 1, "window", {"focus": true}]]));
    let hash = format!("{:x}", crate::ops::slot_hash("test", "body"));
    let mut other = Shadow::default();
    // (the filler's page runs down, as a page does: a Box's row would leave its Pressable no width to be reached)
    let b = json!([["style", 1, {"size": {"height": 30}}], ["style", 2, {"flexDirection": "column"}],
        ["create", 5, "Box", {"style": 2}],
        ["create", 6, "Pressable", {"onPress": true, "style": 1}], ["insert", 5, 6, 0],
        ["mount", 5, "slot", {"hash": hash}]]);
    let changes = other.commit(&b, ALL, &|_| Ok(())).unwrap();
    u.core.apply(Msg::Batch { mod_serial: 2, id: Arc::from("other"), name: Arc::from("Other"), changes });
    for _ in 0..3 {
        u.tick(&Input::default());
    }
    assert_eq!(u.core.focused().1, Some((1, 2)));
    u.tick(&Input { nav: navb::DOWN, ..Input::default() });
    assert_eq!(u.core.focused().1, Some((2, 6)), "into the filler's control");
    u.tick(&Input { nav: navb::CONFIRM, ..Input::default() });
    assert!(u.core.take_events().iter().any(|e| e.mod_serial == 2 && e.node == 6 && e.kind == Ev::Press));
    let slot = u.core.layout_of(1, 3).unwrap();
    assert_eq!(slot[3], 30.0, "as tall as what fills it");
}

/// A control the filler of a window's slot newly asks the focus for (the Mods tab's, led there by the menu's search)
/// takes it from the window's own control; one already asking does not take it back. Another mod's filler takes none.
#[test]
fn a_fillers_new_autofocus_takes_the_focus_from_its_windows_control() {
    fillers_autofocus("system/other", true);
    fillers_autofocus("other", false);
}

fn fillers_autofocus(filler: &str, takes: bool) {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W"}],
        ["create", 2, "Pressable", {"onPress": true}], ["create", 3, "Slot", {"name": "body"}],
        ["style", 1, {"size": {"width": 120, "height": 40}}], ["set", 2, {"style": 1}],
        ["insert", 1, 2, 0], ["insert", 1, 3, 0], ["mount", 1, "window", {"focus": true}]]));
    let hash = format!("{:x}", crate::ops::slot_hash("test", "body"));
    let mut other = Shadow::default();
    let b = json!([["style", 1, {"size": {"height": 30}}], ["style", 2, {"flexDirection": "column"}],
        ["create", 5, "Box", {"style": 2}],
        ["create", 6, "Pressable", {"onPress": true, "style": 1}], ["insert", 5, 6, 0],
        ["mount", 5, "slot", {"hash": hash}]]);
    let mut send = |u: &mut Ui, b: serde_json::Value| {
        let changes = other.commit(&b, ALL, &|_| Ok(())).unwrap();
        u.core.apply(Msg::Batch { mod_serial: 2, id: Arc::from(filler), name: Arc::from("Other"), changes });
        for _ in 0..3 {
            u.tick(&Input::default());
        }
    };
    send(&mut u, b);
    assert_eq!(u.core.focused().1, Some((1, 2)), "the window's own");
    send(&mut u, json!([["set", 6, {"autoFocus": true}]]));
    if !takes {
        assert_eq!(u.core.focused().1, Some((1, 2)), "another mod's filler takes nothing");
        return;
    }
    assert_eq!(u.core.focused().1, Some((2, 6)), "the filler's, newly asking");
    u.tick(&Input { nav: navb::UP, ..Input::default() });
    send(&mut u, json!([["set", 6, {"label": "again"}]]));
    assert_eq!(u.core.focused().1, Some((1, 2)), "still asking, not newly: the focus stays");
    // (hidden and shown again, its layout kept meanwhile: back, its control asks anew and takes the focus, as when the
    //  filler first came)
    send(&mut u, json!([["unmount", 5]]));
    assert_eq!(u.core.focused().1, Some((1, 2)));
    send(&mut u, json!([["mount", 5, "slot", {"hash": hash}]]));
    assert_eq!(u.core.focused().1, Some((2, 6)), "shown again: its control's ask is new again");
}

/// A slot's epoch moved on (its host chose it again: a tab chosen again) tells each root filling it, onOpen at its root.
#[test]
fn a_slots_epoch_moved_on_opens_its_filler_again() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W"}], ["create", 3, "Slot", {"name": "body", "epoch": 0}],
        ["insert", 1, 3, 0], ["mount", 1, "window", {"focus": true}]]));
    let hash = format!("{:x}", crate::ops::slot_hash("test", "body"));
    let mut other = Shadow::default();
    let b = json!([["create", 5, "Box", {"onOpen": true}], ["mount", 5, "slot", {"hash": hash}]]);
    let changes = other.commit(&b, ALL, &|_| Ok(())).unwrap();
    u.core.apply(Msg::Batch { mod_serial: 2, id: Arc::from("other"), name: Arc::from("Other"), changes });
    for _ in 0..3 {
        u.tick(&Input::default());
    }
    let opened =
        |u: &mut Ui| u.core.take_events().iter().any(|e| e.mod_serial == 2 && e.node == 5 && e.kind == Ev::Open);
    assert!(!opened(&mut u), "not at first");
    u.commit(json!([["set", 3, {"epoch": 1}]]));
    u.tick(&Input::default());
    assert!(opened(&mut u), "its epoch moved on: opened again");
    u.tick(&Input::default());
    assert!(!opened(&mut u), "once");
}

#[test]
fn the_hosted_page_takes_the_menus_input_and_says_back_it_did_not_take() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Box", null], ["create", 2, "Pressable", {"onPress": true}],
        ["insert", 1, 2, 0], ["mount", 1, "settings", null]]));
    let host = Some(Host {
        rect: [100.0, 100.0, 900.0, 700.0],
        mod_id: "test".into(),
        surface: 1,
        bar: None,
        fallback: None,
        unhosted: None,
        hint_bar: 0.0,
        lift: false,
        action: None,
        density: 1.0,
    });
    let menu = |nav| Input { flags: flag::MENU_OPEN | flag::HOSTED, nav, host: host.clone(), ..Input::default() };
    let f = u.tick(&menu(0)).expect("a frame");
    assert!(f.roots.iter().any(|g| g.kind == root::HOSTED));
    assert_eq!(u.core.layout_of(1, 1).map(|r| [r[0], r[1]]), Some([100.0, 100.0]), "laid into its rect");
    u.tick(&menu(0));
    assert_eq!(u.core.focused(), (Some((1, 1)), Some((1, 2))));
    u.tick(&menu(navb::BACK));
    assert!(u.core.output().flags & out::BACK != 0, "no @back control: the menu goes back");
    assert!(u.core.output().flags & out::BACK == 0, "said once");
}

/// The Insert menu's page clicked, then the menu closed: the page is gone from the frame, not left over the game as a
/// window of its own (the click raised it among the windows, and the menu's close never took it out of them).
#[test]
fn the_hosted_page_clicked_is_gone_from_the_frame_when_the_menu_closes() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Box", null], ["create", 2, "Pressable", {"onPress": true}],
        ["insert", 1, 2, 0], ["mount", 1, "settings", null]]));
    let host = Some(Host {
        rect: [100.0, 100.0, 900.0, 700.0],
        mod_id: "test".into(),
        surface: 1,
        bar: None,
        fallback: None,
        unhosted: None,
        hint_bar: 0.0,
        lift: false,
        action: None,
        density: 1.0,
    });
    let menu = |pressed, released| Input {
        flags: flag::MENU_OPEN | flag::HOSTED | flag::POINTER_IN,
        pointer: [200.0, 150.0],
        pressed,
        released,
        host: host.clone(),
        ..Input::default()
    };
    u.tick(&menu(0, 0));
    u.tick(&menu(button::LEFT, 0));
    u.tick(&menu(0, button::LEFT));
    assert!(u.core.layout_of(1, 2).is_some(), "the page shows while the menu is open");
    let closed: Vec<Frame> = (0..3).filter_map(|_| u.tick(&Input::default())).collect();
    assert!(u.core.layout_of(1, 2).is_none(), "the page is not shown with the menu closed");
    let f = closed.last().expect("the menu's close changes the frame");
    assert!(!f.roots.iter().any(|g| g.key == 1 << 32 | 1), "no root of the page with the menu closed: {:?}", f.roots);
}

#[test]
fn the_hosted_pages_top_tabs_are_drawn_in_its_hosts_banner_and_clicked_there() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Box", null], ["create", 2, "Tabs", {"titles": ["A", "B"], "onChange": true}],
        ["create", 3, "Pressable", {"onPress": true}], ["insert", 1, 2, 0], ["insert", 2, 3, 0],
        ["mount", 1, "settings", null]]));
    let bar = [0.0, 0.0, 1920.0, 80.0];
    let host = |bar| {
        Some(Host {
            rect: [100.0, 100.0, 900.0, 700.0],
            mod_id: "test".into(),
            surface: 1,
            bar,
            fallback: None,
            unhosted: None,
            hint_bar: 0.0,
            lift: false,
            action: None,
            density: 1.0,
        })
    };
    let menu = |bar, pressed, released| Input {
        flags: flag::MENU_OPEN | flag::HOSTED | flag::POINTER_IN,
        pointer: [975.0, 40.0], // (B: the right one of the two titles centred in the banner)
        pressed,
        released,
        host: host(bar),
        ..Input::default()
    };
    u.tick(&menu(None, 0, 0));
    let strip = u.core.layout_of(1, 3).unwrap()[1] - u.core.layout_of(1, 2).unwrap()[1];
    assert!(strip > 0.0, "its own strip of titles without a banner");
    let f = u.tick(&menu(Some(bar), 0, 0)).expect("a frame");
    let g = f.roots.iter().find(|g| g.kind == root::HOSTED_BAR).expect("the titles' group");
    assert_eq!(g.rect, bar);
    assert!(g.count > 0);
    assert_eq!(u.core.layout_of(1, 3).unwrap()[1], u.core.layout_of(1, 2).unwrap()[1], "no strip in the page");
    u.tick(&menu(Some(bar), button::LEFT, 0));
    let evs = u.core.take_events();
    assert!(
        evs.iter().any(|e| e.node == 2 && e.kind == Ev::Change && matches!(e.payload, Payload::Number(v) if v == 1.0)),
        "B, clicked in the banner: {evs:?}"
    );
}

/// The menu's script in a headless run (RX_VK_MENU_SCRIPT: its TABR and TABL, the renderer's ui_host_nav) moves the
/// hosted page's top Tabs drawn in its host's banner, as Q and E do: l8's boot walk stayed on its first tab.
#[test]
fn the_hosted_pages_banner_tabs_move_by_the_tab_keys() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Box", null], ["create", 2, "Tabs", {"titles": ["A", "B"], "onChange": true}],
        ["create", 3, "Pressable", {"onPress": true}], ["insert", 1, 2, 0], ["insert", 2, 3, 0],
        ["mount", 1, "settings", null]]));
    let bar = [0.0, 0.0, 1920.0, 80.0];
    let host = Some(Host {
        rect: [100.0, 100.0, 900.0, 700.0],
        mod_id: "test".into(),
        surface: 1,
        bar: Some(bar),
        fallback: None,
        unhosted: None,
        hint_bar: 0.0,
        lift: false,
        action: None,
        density: 1.0,
    });
    let menu = |nav| Input { flags: flag::MENU_OPEN | flag::HOSTED, nav, host: host.clone(), ..Input::default() };
    u.tick(&menu(0));
    u.tick(&menu(0));
    u.core.take_events();
    u.tick(&menu(navb::TAB_NEXT));
    let evs = u.core.take_events();
    assert!(
        evs.iter().any(|e| e.node == 2 && e.kind == Ev::Change && matches!(e.payload, Payload::Number(v) if v == 1.0)),
        "B, by the next tab's key: {evs:?}"
    );
}

/// A page as the Insert menu's: Tabs whose page chooses the one shown, a row in each, and the banner's Exit after them.
struct TabRing {
    u: Ui,
    shown: u32,
}

impl TabRing {
    const TABS: Key = (1, 2);
    const EXIT: Key = (1, 3);

    fn new(tabs: u32, shown: u32, exit: bool) -> Self {
        let titles: Vec<String> = (0..tabs).map(|t| format!("Tab {t}")).collect();
        let mut ops = vec![
            json!(["style", 1, {"size": {"width": 300, "height": 50}}]),
            json!(["create", 1, "Box", null]),
            json!(["create", 2, "Tabs", {"titles": titles, "selected": shown, "onChange": true}]),
            json!(["insert", 1, 2, 0]),
        ];
        for t in 0..tabs {
            ops.push(json!(["create", 10 + t, "Box", null]));
            ops.push(json!(["create", 20 + t, "Pressable", {"style": 1, "onPress": true}]));
            ops.push(json!(["insert", 10 + t, 20 + t, 0]));
            ops.push(json!(["insert", 2, 10 + t, 0]));
        }
        if exit {
            ops.push(json!(["create", 3, "Choice", {"options": ["Save", "Quit"], "value": -1, "banner": true,
                "name": "power", "label": "Exit", "onChange": true}]));
            ops.push(json!(["insert", 1, 3, 0]));
        }
        ops.push(json!(["mount", 1, "settings", null]));
        let mut u = Ui::new();
        u.commit(Value::Array(ops));
        let mut ring = Self { u, shown };
        ring.press(&menu_input(false, 0));
        ring.press(&menu_input(false, 0));
        ring
    }

    /// The tabs `input` asks for, each shown as it is asked.
    fn press(&mut self, input: &Input) -> Vec<u32> {
        let asked = self.ask(input);
        for t in &asked {
            self.show(*t);
        }
        asked
    }

    /// The tabs `input` asks for, none shown yet.
    fn ask(&mut self, input: &Input) -> Vec<u32> {
        self.u.tick(input);
        let asked = changes(&mut self.u)
            .into_iter()
            .map(|p| {
                let Payload::Number(n) = p else { panic!("a tab's number: {p:?}") };
                (0..10).find(|t| f64::from(*t) == n).expect("a tab")
            })
            .collect();
        self.u.tick(&menu_input(false, 0));
        asked
    }

    /// The page shows tab `t`.
    fn show(&mut self, t: u32) {
        self.shown = t;
        self.u.commit(json!([["set", 2, {"selected": t}]]));
        self.u.tick(&menu_input(false, 0));
    }

    /// Where `count` presses of `input` stop: a tab's number, or None for Exit.
    fn walk(&mut self, input: &Input, count: usize) -> Vec<Option<u32>> {
        (0..count)
            .map(|_| {
                self.press(input);
                (self.focus() != Some(Self::EXIT)).then_some(self.shown)
            })
            .collect()
    }

    fn focus(&self) -> Option<Key> {
        self.u.core.focused().1
    }
}

/// The tab keys go all the way round, Exit between the last tab and the first, both ways: Q (the pad's LB) on Exit
/// went back to the first tab it came from, and on to Exit again. Left and Right on the tab bar go the same way round.
#[test]
fn the_tab_keys_and_the_tab_bars_arrows_go_all_the_way_round_both_ways() {
    let nav = |nav| menu_input(false, nav);
    let key = |k| Input { keys: vec![k], ..menu_input(false, 0) };
    let on = [Some(1), Some(2), Some(3), None, Some(0)].repeat(2);
    let back = [None, Some(3), Some(2), Some(1), Some(0)].repeat(2);
    for (what, next, prev, bar) in [
        ("RB and LB", nav(navb::TAB_NEXT), nav(navb::TAB_PREV), false),
        ("E and Q", key(0x45), key(0x51), false),
        ("End and Home", key(vk::END), key(vk::HOME), false),
        ("Right and Left on the tab bar", nav(navb::RIGHT), nav(navb::LEFT), true),
    ] {
        let mut ring = TabRing::new(4, 0, true);
        if bar {
            ring.u.core.set_focus(Some(TabRing::TABS));
        }
        assert_eq!(ring.walk(&next, 10), on, "{what}: on");
        assert_eq!(ring.walk(&prev, 10), back, "{what}: back");
    }
    let mut bare = TabRing::new(4, 0, false);
    assert_eq!(bare.walk(&nav(navb::TAB_PREV), 5), [3, 2, 1, 0, 3].map(Some), "no Exit: from tab to tab");
    assert_eq!(bare.walk(&nav(navb::TAB_NEXT), 5), [0, 1, 2, 3, 0].map(Some));
}

/// From Exit the tab keys and the arrows go to the tab on that side of it, whichever is shown (a click can leave the
/// focus on Exit from any), and the focus to the tab bar. Going back to the last tab, shown already, does not ask for
/// it again: the menu would take it as a press on its title, and leave the page open in it.
#[test]
fn exit_leads_to_the_last_tab_and_the_first_whichever_is_shown() {
    for tabs in [4, 1] {
        for shown in 0..tabs {
            for (nav, to) in [(navb::TAB_PREV, tabs - 1), (navb::LEFT, tabs - 1), (navb::TAB_NEXT, 0), (navb::RIGHT, 0)]
            {
                let mut ring = TabRing::new(tabs, shown, true);
                ring.u.core.set_focus(Some(TabRing::EXIT));
                let asked = ring.press(&menu_input(false, nav));
                let case = format!("{nav} on Exit, tab {shown} of {tabs} shown");
                let back = nav == navb::TAB_PREV || nav == navb::LEFT;
                assert_eq!(asked, if back && to == shown { vec![] } else { vec![to] }, "{case}");
                assert_eq!((ring.shown, ring.focus()), (to, Some(TabRing::TABS)), "{case}");
            }
        }
    }
    // (a right-to-left page's tabs run from the right: its Left is the way on, its Right the way back)
    for (nav, to) in [(navb::LEFT, 0), (navb::RIGHT, 3)] {
        let mut ring = TabRing::new(4, 1, true);
        ring.u.commit(json!([["style", 2, {"direction": "rtl"}], ["set", 1, {"style": 2}]]));
        ring.press(&menu_input(false, 0));
        ring.u.core.set_focus(Some(TabRing::EXIT));
        assert_eq!(ring.press(&menu_input(false, nav)), [to], "{nav} on Exit, right to left");
    }
}

/// The wheel over the hosted page's titles: a tab a notch from the one last asked for, halves of a notch added up, no
/// further than either end, and nothing of it scrolls the page under them. Below the titles it scrolls the page, and a
/// Keybind that listens keeps the page it is on.
#[test]
fn the_wheel_over_the_hosted_pages_titles_switches_its_tabs() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Box", null],
        ["create", 2, "Tabs", {"titles": ["A", "B", "C", "D"], "selected": 0, "onChange": true}],
        ["style", 1, {"size": {"width": 400, "height": 300}}], ["style", 2, {"size": {"height": 60}, "flexShrink": 0}],
        ["create", 3, "Scroll", {"style": 1}], ["insert", 1, 2, 0], ["insert", 2, 3, 0], ["mount", 1, "settings", null]]));
    for i in 0..12 {
        u.commit(json!([["create", 10 + i, "Keybind", {"style": 2, "onChange": true}], ["insert", 3, 10 + i, 0]]));
    }
    let host = Some(Host {
        rect: [100.0, 100.0, 900.0, 700.0],
        mod_id: "test".into(),
        surface: 1,
        bar: Some([0.0, 0.0, 1920.0, 80.0]),
        fallback: None,
        unhosted: None,
        hint_bar: 0.0,
        lift: false,
        action: None,
        density: 1.0,
    });
    let menu = |pointer: [f32; 2], wheel: f32| Input {
        flags: flag::MENU_OPEN | flag::HOSTED | flag::POINTER_IN,
        dt: 1.0 / 60.0,
        pointer,
        wheel: [0.0, wheel],
        host: host.clone(),
        ..Input::default()
    };
    let asked = |u: &mut Ui| -> Vec<f64> {
        let evs = u.core.take_events();
        evs.iter()
            .filter(|e| e.node == 2 && e.kind == Ev::Change)
            .filter_map(|e| if let Payload::Number(v) = e.payload { Some(v) } else { None })
            .collect()
    };
    let title = [960.0, 40.0]; // (among the titles, centred in the banner)
    u.tick(&menu(title, 0.0));
    u.tick(&menu(title, 0.0));
    asked(&mut u);
    u.tick(&menu(title, -0.5));
    assert!(asked(&mut u).is_empty(), "half a notch");
    u.tick(&menu(title, -0.5));
    assert_eq!(asked(&mut u), [1.0], "and the other half");
    u.tick(&menu(title, -1.0));
    assert_eq!(asked(&mut u), [2.0], "from the tab asked for, not shown yet");
    u.commit(json!([["set", 2, {"selected": 1}]]));
    u.tick(&menu(title, -1.0));
    assert_eq!(asked(&mut u), [3.0], "one of the two shown by now");
    u.commit(json!([["set", 2, {"selected": 3}]]));
    u.tick(&menu(title, -3.0));
    assert!(asked(&mut u).is_empty(), "the last");
    u.tick(&menu(title, 2.0));
    assert_eq!(asked(&mut u), [1.0], "two notches back");
    u.commit(json!([["set", 2, {"selected": 0}]])); // (another input's tab since: the one with the page)
    for _ in 0..60 {
        u.tick(&menu(title, 0.0));
    }
    assert!(u.core.scroll_of((1, 3)).0.abs() < 0.01, "the page under them is not scrolled");
    u.tick(&menu([1800.0, 40.0], -1.0));
    assert!(asked(&mut u).is_empty(), "beside the titles");
    let page = u.core.layout_of(1, 10).map(|r| [r[0] + r[2] / 2.0, r[1] + r[3] / 2.0]).unwrap();
    u.tick(&menu(page, -1.0));
    for _ in 0..60 {
        u.tick(&menu(page, 0.0));
    }
    assert!(asked(&mut u).is_empty(), "over the page");
    assert!(u.core.scroll_of((1, 3)).0 > 1.0, "the page scrolls");
    let press = |pressed, released| Input { pressed, released, ..menu(page, 0.0) };
    u.tick(&press(button::LEFT, 0));
    u.tick(&press(0, button::LEFT));
    assert!(u.core.widgets.listening.is_some(), "a Keybind listens");
    u.tick(&menu(title, -1.0));
    assert!(asked(&mut u).is_empty(), "while it does, no other page");
}

#[test]
fn a_slider_shows_its_value_and_a_compare_moves_by_the_arrows() {
    let mut p = crate::ops::NodeProps { min: 0.0, max: 2.0, step: 1.0, ..Default::default() };
    p.options = Arc::from([Arc::from("Off"), Arc::from("Low"), Arc::from("High")]);
    assert_eq!(crate::paint::slider_text(&p, 1.0).as_deref(), Some("Low"));
    p.options = Arc::from([]);
    p.unit = Some(Arc::from("%"));
    assert_eq!(crate::paint::slider_text(&p, 50.0).as_deref(), Some("50 %"));
    p.unit = Some(Arc::from("x"));
    p.scale = Some(0.1);
    assert_eq!(crate::paint::slider_text(&p, 40.0).as_deref(), Some("4.0 x"), "times its displayScale, one decimal");
    p.scale = Some(0.01);
    assert_eq!(crate::paint::slider_text(&p, 5.0).as_deref(), Some("0.05 x"));
    assert_eq!(crate::ops::decimals(0.00001), None, "more decimals than a slider writes");
    p.scale = None;
    p.unit = Some(Arc::from("%"));
    let mut u = Ui::new();
    u.commit(
        json!([["create", 1, "Window", {"title": "W"}], ["create", 2, "Compare", {"value": 0.5, "onChange": true}],
        ["create", 3, "Box", null], ["create", 4, "Box", null], ["insert", 2, 3, 0], ["insert", 2, 4, 0],
        ["insert", 1, 2, 0], ["mount", 1, "window", {"focus": true}]]),
    );
    u.tick(&Input::default());
    u.tick(&Input { nav: navb::RIGHT, ..Input::default() });
    let evs = u.core.take_events();
    assert!(
        evs.iter().any(|e| e.node == 2
            && e.kind == Ev::Change
            && matches!(e.payload, Payload::Number(v) if (v - 0.55).abs() < 1e-9)),
        "{evs:?}"
    );
}

#[test]
fn down_on_a_scrolling_page_reaches_the_controls_past_its_view_and_reveals_them() {
    let mut u = Ui::new();
    let mut b = vec![
        json!(["create", 1, "Window", {"title": "W"}]),
        // (rows that keep their height: an empty control has no content to stop flex shrinking it into the view)
        json!(["style", 1, {"size": {"height": 60}, "flexShrink": 0}]),
        json!(["style", 2, {"size": {"height": 130}}]),
        json!(["create", 2, "Scroll", {"style": 2}]),
        json!(["insert", 1, 2, 0]),
    ];
    for i in 0..6 {
        b.push(json!(["create", 10 + i, "Pressable", {"onPress": true, "style": 1}]));
        b.push(json!(["insert", 2, 10 + i, 0]));
    }
    b.push(json!(["mount", 1, "window", {"focus": true}]));
    u.commit(Value::Array(b));
    u.tick(&Input::default());
    assert_eq!(u.core.focused().1, Some((1, 10)));
    let past = u.core.hit((1, 13)).unwrap().visible;
    assert!(past[3] <= past[1], "the fourth row starts wholly past the view");
    for row in 11..16 {
        u.tick(&Input { nav: navb::DOWN, ..Input::default() });
        u.tick(&Input { dt: 1.0, ..Input::default() }); // (the scroll eased there)
        assert_eq!(u.core.focused().1, Some((1, row)), "Down reaches row {row}");
        let v = u.core.hit((1, row)).unwrap().visible;
        assert!(v[3] > v[1], "row {row} scrolled into the view");
    }
}

#[test]
fn a_canvas_is_told_the_pointers_moves_over_it_and_its_leaving() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W"}], ["style", 1, {"size": {"width": 200, "height": 100}}],
        ["create", 2, "Canvas", {"style": 1, "onPointer": true}], ["insert", 1, 2, 0],
        ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    u.core.take_events();
    let r = u.core.hit((1, 2)).unwrap().rect;
    let at = |dx: f32| Input { pointer: [r[0] + dx, r[1] + 10.0], flags: flag::POINTER_IN, ..Input::default() };
    let kinds = |u: &mut Ui| -> Vec<&'static str> {
        u.core
            .take_events()
            .into_iter()
            .filter(|e| e.node == 2)
            .filter_map(|e| match e.payload {
                Payload::Pointer(_, _, k) => Some(k),
                _ => None,
            })
            .collect()
    };
    u.tick(&at(10.0));
    assert_eq!(kinds(&mut u), ["move"]);
    u.tick(&at(10.0));
    assert!(kinds(&mut u).is_empty(), "no move while the pointer stays");
    u.tick(&at(30.0));
    assert_eq!(kinds(&mut u), ["move"]);
    u.tick(&Input { released: button::LEFT, ..at(30.0) });
    assert_eq!(kinds(&mut u), ["up"]);
    u.tick(&Input { pointer: [1900.0, 1000.0], flags: flag::POINTER_IN, ..Input::default() });
    assert_eq!(kinds(&mut u), ["leave"]);
    u.tick(&at(30.0));
    assert_eq!(kinds(&mut u), ["move"]);
    u.tick(&Input { pointer: [r[0] + 30.0, r[1] + 10.0], ..Input::default() });
    assert_eq!(kinds(&mut u), ["leave"], "the pointer out of the picture");
}

#[test]
fn a_windows_close_on_action_closes_it_only_while_it_has_the_focus() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W", "onClose": true, "closeOn": "toggle"}],
        ["create", 2, "Pressable", {"onPress": true}], ["insert", 1, 2, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    assert_eq!(u.core.focused().0, Some((1, 1)));
    u.core.take_events();
    let close_on = |a: &str| Msg::CloseOn { mod_serial: 1, action: Arc::from(a) };
    u.core.apply(close_on("other"));
    u.core.apply(Msg::CloseOn { mod_serial: 2, action: Arc::from("toggle") });
    u.tick(&Input::default());
    assert!(!u.core.take_events().iter().any(|e| e.kind == Ev::Close), "another action, another mod's: no close");
    assert_eq!(u.core.focused().0, Some((1, 1)));
    u.core.apply(close_on("toggle"));
    u.tick(&Input::default());
    assert!(u.core.take_events().iter().any(|e| e.node == 1 && e.kind == Ev::Close));
    assert_eq!(u.core.focused().0, None, "the game has the input back");
}

/// The host's hint bar ends the hosted page's room at its top while it shows (keys and pad), eased with its slide: a
/// focused row and the next are kept above it, never under it; the pointer's mode gives the room back.
#[test]
fn the_hint_bar_shrinks_the_hosted_pages_room_and_the_focus_stays_clear_of_it() {
    let mut u = Ui::new();
    let mut b = vec![
        json!(["style", 1, {"flexDirection": "column", "size": {"width": "100%", "height": "100%"}}]),
        json!(["style", 2, {"flexGrow": 1, "minSize": {"height": 0}}]),
        json!(["style", 3, {"size": {"height": 60}, "flexShrink": 0}]),
        json!(["create", 1, "Box", {"style": 1}]),
        json!(["create", 2, "Scroll", {"style": 2}]),
        json!(["insert", 1, 2, 0]),
    ];
    for i in 0..20 {
        b.push(json!(["create", 10 + i, "Pressable", {"onPress": true, "style": 3}]));
        b.push(json!(["insert", 2, 10 + i, 0]));
    }
    b.push(json!(["mount", 1, "settings", null]));
    u.commit(Value::Array(b));
    let bar = 80.0;
    let host = Some(Host {
        rect: [100.0, 100.0, 900.0, 700.0],
        mod_id: "test".into(),
        surface: 1,
        bar: None,
        fallback: None,
        unhosted: None,
        hint_bar: bar,
        lift: false,
        action: None,
        density: 1.0,
    });
    let menu = |nav, dt, pointer: [f32; 2]| Input {
        flags: flag::MENU_OPEN | flag::HOSTED,
        host: host.clone(),
        nav,
        dt,
        pointer,
        ..Input::default()
    };
    for _ in 0..4 {
        u.tick(&menu(0, 0.0, [0.0; 2]));
    }
    // (nothing focused: the bar has nothing to say, the page keeps its room)
    u.core.set_focus(None);
    for _ in 0..10 {
        u.tick(&menu(0, 0.05, [0.0; 2]));
    }
    assert!((u.core.layout_of(1, 2).unwrap()[3] - 600.0).abs() < 0.5, "no focus: no bar");
    u.core.set_focus(Some((1, 10)));
    // (the keys' mode, a control focused: the bar slides in over 0.18 s, the room easing with it)
    u.tick(&menu(0, 0.05, [0.0; 2]));
    let mid = u.core.layout_of(1, 2).unwrap()[3];
    assert!(mid < 600.0 && mid > 520.0, "easing: {mid}");
    for _ in 0..20 {
        u.tick(&menu(0, 0.05, [0.0; 2]));
    }
    assert!((u.core.layout_of(1, 2).unwrap()[3] - 520.0).abs() < 0.5, "the room above the bar");
    let bar_top = 700.0 - bar;
    u.tick(&menu(0, 0.05, [0.0; 2]));
    for i in 1..12 {
        u.tick(&menu(navb::DOWN, 0.05, [0.0; 2]));
        for _ in 0..20 {
            u.tick(&menu(0, 0.05, [0.0; 2]));
        }
        assert_eq!(u.core.focused().1, Some((1, 10 + i)));
        let r = u.core.hit((1, 10 + i)).unwrap().rect;
        assert!(r[3] + 60.0 <= bar_top + 0.5, "row {i} and the next above the bar: {r:?}");
    }
    // (the pointer's mode: the bar slides out, the room grows back, the focused row still shown)
    for _ in 0..20 {
        u.tick(&menu(0, 0.05, [400.0, 400.0]));
        u.tick(&menu(0, 0.05, [420.0, 420.0]));
    }
    assert!((u.core.layout_of(1, 2).unwrap()[3] - 600.0).abs() < 0.5, "the room back");
    let r = u.core.hit((1, 21)).unwrap().rect;
    assert!(r[1] >= 100.0 - 0.5 && r[3] <= 700.0 + 0.5, "the focused row in view: {r:?}");
}

/// Compact (`Host::lift`): the hint bar pushes the whole page up as it slides in, eased with it, its room kept; the
/// pointer's mode brings it back down.
#[test]
fn the_hint_bar_pushes_a_lifted_page_up_and_keeps_its_room() {
    let mut u = Ui::new();
    let mut b = vec![
        json!(["style", 1, {"flexDirection": "column", "size": {"width": "100%", "height": "100%"}}]),
        json!(["style", 2, {"flexGrow": 1, "minSize": {"height": 0}}]),
        json!(["style", 3, {"size": {"height": 60}, "flexShrink": 0}]),
        json!(["create", 1, "Box", {"style": 1}]),
        json!(["create", 2, "Scroll", {"style": 2}]),
        json!(["insert", 1, 2, 0]),
    ];
    for i in 0..20 {
        b.push(json!(["create", 10 + i, "Pressable", {"onPress": true, "style": 3}]));
        b.push(json!(["insert", 2, 10 + i, 0]));
    }
    b.push(json!(["mount", 1, "settings", null]));
    u.commit(Value::Array(b));
    let bar = 80.0;
    let host = Some(Host {
        rect: [100.0, 100.0, 900.0, 700.0],
        mod_id: "test".into(),
        surface: 1,
        hint_bar: bar,
        lift: true,
        density: 1.0,
        ..Host::default()
    });
    let menu = |dt, pointer: [f32; 2]| Input {
        flags: flag::MENU_OPEN | flag::HOSTED,
        host: host.clone(),
        dt,
        pointer,
        ..Input::default()
    };
    for _ in 0..4 {
        u.tick(&menu(0.0, [0.0; 2]));
    }
    u.core.set_focus(None);
    for _ in 0..10 {
        u.tick(&menu(0.05, [0.0; 2]));
    }
    let top = |u: &mut Ui| u.core.hit((1, 10)).unwrap().rect[1];
    assert!((top(&mut u) - 100.0).abs() < 0.5, "no bar: at its rect");
    u.core.set_focus(Some((1, 10)));
    u.tick(&menu(0.05, [0.0; 2]));
    let mid = top(&mut u);
    assert!(mid < 100.0 && mid > 100.0 - bar, "easing up: {mid}");
    for _ in 0..20 {
        u.tick(&menu(0.05, [0.0; 2]));
    }
    assert!((top(&mut u) - (100.0 - bar)).abs() < 0.5, "pushed up by the bar");
    assert!((u.core.layout_of(1, 2).unwrap()[3] - 600.0).abs() < 0.5, "its room kept");
    for _ in 0..20 {
        u.tick(&menu(0.05, [400.0, 400.0]));
        u.tick(&menu(0.05, [420.0, 420.0]));
    }
    assert!((top(&mut u) - 100.0).abs() < 0.5, "back down");
}

/// A Scroll's scrollbar (the pointer's mode): its thumb dragged 1:1, held off the track, at its ends at most.
#[test]
fn a_scrollbars_thumb_drags_its_scroll_one_to_one() {
    let mut u = Ui::new();
    let mut b = vec![
        json!(["create", 1, "Window", {"title": "W"}]),
        json!(["style", 1, {"size": {"height": 60}, "flexShrink": 0}]),
        json!(["style", 2, {"size": {"width": 400, "height": 300}}]),
        json!(["create", 2, "Scroll", {"style": 2}]),
        json!(["insert", 1, 2, 0]),
    ];
    for i in 0..20 {
        b.push(json!(["create", 10 + i, "Pressable", {"onPress": true, "style": 1}]));
        b.push(json!(["insert", 2, 10 + i, 0]));
    }
    b.push(json!(["mount", 1, "window", {"focus": true}]));
    u.commit(Value::Array(b));
    u.tick(&Input::default());
    let move_to = |u: &mut Ui, p: [f32; 2], pressed: u32| {
        u.tick(&Input { pointer: p, pressed, buttons: button::LEFT, flags: flag::POINTER_IN, ..Input::default() })
    };
    move_to(&mut u, [5.0, 5.0], 0);
    move_to(&mut u, [9.0, 9.0], 0);
    assert!(u.core.pointer_mode());
    let (thumb, track) = u.core.scrollbar_of((1, 2)).expect("a scrollbar");
    let most = u.core.scroll_most((1, 2));
    // (its track inset from the scroll's top and bottom, the thumb inside it at both ends)
    let view = u.core.hit((1, 2)).unwrap().visible;
    assert!(track[1] >= view[1] + 6.0 && track[3] <= view[3] - 6.0, "inset: {track:?} in {view:?}");
    let (vh, ch) = (view[3] - view[1], view[3] - view[1] + most);
    let end = paint::scrollbar_thumb(view, vh, ch, most, 1.0).unwrap();
    assert!(thumb[1] >= track[1] - 0.01 && (end[3] - track[3]).abs() < 0.01, "the thumb's travel is the track");
    let travel = (track[3] - track[1]) - (thumb[3] - thumb[1]);
    let at = [(thumb[0] + thumb[2]) * 0.5, thumb[1] + 5.0];
    move_to(&mut u, at, button::LEFT);
    let layouts = u.core.work.layouts;
    for dy in [10.0, 50.0, 120.0] {
        move_to(&mut u, [at[0] + 300.0, at[1] + dy], 0);
        let (now, _) = u.core.scroll_of((1, 2));
        assert!((now - dy / travel * most).abs() < 0.5, "{dy}: {now}");
    }
    assert_eq!(u.core.work.layouts, layouts, "the thumb dragged: the page painted again, not laid out");
    move_to(&mut u, [at[0], at[1] + 5000.0], 0);
    assert!((u.core.scroll_of((1, 2)).0 - most).abs() < 0.5, "at its end at most");
}

/// The row highlight is every page's by default: a control beside a label (a row-wise Box, its first child a Text) lights
/// that row in the keys' mode with no focusRow, and none with the pointer.
#[test]
fn a_labelled_rows_control_lights_its_row_by_default() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W"}],
        ["style", 1, {"flexDirection": "row", "size": {"width": 600, "height": 60}}],
        ["create", 2, "Box", {"style": 1}], ["create", 3, "Text", null], ["text", 3, "Name"],
        ["create", 4, "Pressable", {"onPress": true}],
        ["insert", 2, 3, 0], ["insert", 2, 4, 0], ["insert", 1, 2, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    u.core.set_focus(Some((1, 4)));
    u.tick(&Input { nav: navb::LEFT, ..Input::default() });
    assert_eq!(u.core.lit_row(), Some((1, 2)), "the keys: its row");
    u.tick(&Input { pointer: [300.0, 300.0], flags: flag::POINTER_IN, ..Input::default() });
    u.tick(&Input { pointer: [320.0, 320.0], flags: flag::POINTER_IN, ..Input::default() });
    assert_eq!(u.core.lit_row(), None, "the pointer: none");
}

/// W, A, S and D move the focus on a hosted page as the arrows do; in a text field they type.
#[test]
fn wasd_are_the_arrows_on_a_hosted_page_but_not_in_a_text_field() {
    let mut u = Ui::new();
    u.commit(json!([["style", 2, {"flexDirection": "column"}], ["create", 1, "Box", {"style": 2}],
        ["style", 1, {"size": {"height": 60}}],
        ["create", 2, "Pressable", {"onPress": true, "style": 1, "autoFocus": true}],
        ["create", 3, "Pressable", {"onPress": true, "style": 1}],
        ["create", 4, "TextInput", {"style": 1}],
        ["insert", 1, 2, 0], ["insert", 1, 3, 0], ["insert", 1, 4, 0], ["mount", 1, "settings", null]]));
    let host = Some(Host { rect: [100.0, 100.0, 900.0, 700.0], mod_id: "test".into(), surface: 1, ..Host::default() });
    let menu =
        |keys: Vec<u16>| Input { flags: flag::MENU_OPEN | flag::HOSTED, host: host.clone(), keys, ..Input::default() };
    u.tick(&menu(vec![]));
    u.tick(&menu(vec![]));
    u.core.set_focus(Some((1, 2)));
    u.tick(&menu(vec![0x53]));
    assert_eq!(u.core.focused().1, Some((1, 3)), "S: down");
    u.tick(&menu(vec![0x57]));
    assert_eq!(u.core.focused().1, Some((1, 2)), "W: up");
    u.tick(&menu(vec![0x20]));
    assert!(u.core.take_events().iter().any(|e| e.node == 2 && e.kind == Ev::Press), "Space: pressed, as Enter");
    u.core.set_focus(Some((1, 4)));
    u.tick(&Input { nav: navb::CONFIRM, ..menu(vec![]) });
    assert!(u.core.editor.is_some(), "typing into it");
    u.tick(&menu(vec![0x57]));
    assert_eq!(u.core.focused().1, Some((1, 4)), "typing: W is a letter");
}

/// One highlight, by the input's mode: with the keys and the pad the focus lights its whole row (a focusRow Box);
/// with the pointer only the control under it shows, never the row.
#[test]
fn the_keys_light_the_focused_controls_row_and_the_pointer_its_control() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W"}],
        ["style", 1, {"flexDirection": "row", "size": {"width": 600, "height": 60}}],
        ["style", 2, {"size": {"width": 100, "height": 40}}],
        ["create", 2, "Box", {"style": 1, "focusRow": true}], ["create", 3, "Text", null], ["text", 3, "Name"],
        ["create", 4, "Pressable", {"onPress": true, "style": 2}],
        ["insert", 2, 3, 0], ["insert", 2, 4, 0], ["insert", 1, 2, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    let focus = u.core.color("$focus").unwrap();
    let edged = |f: &crate::core::Frame, r: [f32; 4]| {
        f.list.quads.iter().any(|q| {
            q.border[0] > 0.0
                && (0..3).all(|i| (q.border_color[i] - focus[i] * q.border_color[3] / focus[3].max(1e-3)).abs() < 0.02)
                && (0..4).all(|i| (q.rect[i] - r[i]).abs() < 0.5)
        })
    };
    let row = u.core.layout_of(1, 2).unwrap();
    let row = [row[0], row[1], row[0] + row[2], row[1] + row[3]];
    let ctl = u.core.hit((1, 4)).unwrap().rect;
    u.core.set_focus(Some((1, 4)));
    let f = u.tick(&Input { nav: navb::LEFT, ..Input::default() }).unwrap();
    assert!(edged(&f, row) && !edged(&f, ctl), "keys: the row lit, not the control alone");
    let at = [(ctl[0] + ctl[2]) * 0.5, (ctl[1] + ctl[3]) * 0.5];
    let f = u.tick(&Input { pointer: at, flags: flag::POINTER_IN, ..Input::default() }).unwrap();
    assert!(u.core.pointer_mode());
    assert!(edged(&f, ctl) && !edged(&f, row), "pointer: the control under it, not its row");
}

#[test]
fn the_fallback_page_is_hosted_in_the_mods_place_while_it_has_one() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Box", null], ["mount", 1, "settings", null]]));
    let fallback = |b: Value| {
        let mut sh = Shadow::default();
        let changes = sh.commit(&b, ALL, &|_| Ok(())).expect("kept");
        Msg::Batch { mod_serial: 2, id: Arc::from("engine:fb"), name: Arc::from("fb"), changes }
    };
    let host = Some(Host {
        rect: [100.0, 100.0, 900.0, 700.0],
        mod_id: "test".into(),
        surface: 1,
        bar: None,
        fallback: Some("engine:fb".into()),
        unhosted: None,
        hint_bar: 0.0,
        lift: false,
        action: None,
        density: 1.0,
    });
    let menu = Input { flags: flag::MENU_OPEN | flag::HOSTED, host, ..Input::default() };
    u.tick(&menu);
    assert_eq!(u.core.hosted.map(|h| h.0), Some((1, 1)), "no fallback page: the mod's");
    u.core.apply(fallback(json!([["create", 5, "Box", null], ["mount", 5, "settings", null]])));
    u.tick(&menu);
    assert_eq!(u.core.hosted.map(|h| h.0), Some((2, 5)), "the fallback's, first");
    u.core.apply(fallback(json!([["reset"]])));
    u.tick(&menu);
    assert_eq!(u.core.hosted.map(|h| h.0), Some((1, 1)), "taken down: the mod's again");
}

#[test]
fn an_unhosted_screen_shows_only_in_a_tick_that_hosts_no_page() {
    let mut u = Ui::new();
    let mut sh = Shadow::default();
    let mut changes = sh.commit(&json!([["create", 4, "Box", null]]), ALL, &|_| Ok(())).expect("kept");
    changes.push(Change::Mount(4, Surface::Screen));
    u.core.apply(Msg::Batch { mod_serial: 3, id: Arc::from("engine:line"), name: Arc::from("line"), changes });
    let host = Some(Host {
        rect: [100.0, 100.0, 900.0, 700.0],
        mod_id: "test".into(),
        surface: 1,
        bar: None,
        fallback: None,
        unhosted: Some("engine:line".into()),
        hint_bar: 0.0,
        lift: false,
        action: None,
        density: 1.0,
    });
    let menu = Input { flags: flag::MENU_OPEN | flag::HOSTED, host, ..Input::default() };
    u.tick(&menu);
    assert!(u.core.hosted.is_none() && u.core.roots.contains_key(&(3, 4)), "no page: the screen shows");
    u.commit(json!([["create", 1, "Box", null], ["mount", 1, "settings", null]]));
    u.tick(&menu);
    assert_eq!(u.core.hosted.map(|h| h.0), Some((1, 1)));
    assert!(!u.core.roots.contains_key(&(3, 4)), "the page hosted in this tick: the screen is not drawn over it");
    u.commit(json!([["reset"]]));
    u.tick(&menu);
    assert!(u.core.hosted.is_none() && u.core.roots.contains_key(&(3, 4)), "the page gone: the screen again");
}

// ---- animation (crate::anim): stepped by the presents' dt, no batch a frame ----

fn at(dt: f32) -> Input {
    Input { dt, ..Input::default() }
}

fn opacity(u: &Ui, id: u32) -> f32 {
    #[allow(clippy::cast_possible_truncation)]
    let o = u.core.look_of(1, id).expect("laid out")["opacity"].as_f64().unwrap() as f32;
    o
}

#[test]
fn a_transition_eases_a_style_change_painting_again_without_laying_out() {
    let mut u = Ui::new();
    u.commit(json!([
        ["style", 1, {"size": {"width": 100, "height": 40}, "background": "#ffffff",
            "transition": {"opacity": {"duration": 1, "easing": "linear"}}}],
        ["style", 2, {"opacity": 0}],
        ["create", 1, "Box", {"style": [1]}], ["mount", 1, "hud", null]]));
    u.tick(&at(0.0));
    assert_eq!(opacity(&u, 1), 1.0, "first shown: no transition");
    u.commit(json!([["set", 1, {"style": [1, 2]}]]));
    u.tick(&at(0.0));
    let (layouts, paints) = (u.core.work.layouts, u.core.work.paints);
    assert!(u.core.output().flags & out::ANIMATING != 0, "it asks for the next present");
    assert!(u.tick(&at(0.5)).is_some());
    assert!((opacity(&u, 1) - 0.5).abs() < 1e-3, "{}", opacity(&u, 1));
    assert_eq!((u.core.work.layouts, u.core.work.paints), (layouts, paints + 1), "painted again, not laid out");
    u.tick(&at(0.6));
    assert_eq!(opacity(&u, 1), 0.0);
    assert!(u.core.output().flags & out::ANIMATING == 0, "over");
    assert!(u.tick(&at(0.1)).is_none(), "idle again");
}

#[test]
fn a_size_transition_lays_out_each_step() {
    let mut u = Ui::new();
    u.commit(json!([
        ["style", 1, {"size": {"width": 100, "height": 40}, "transition": {"size": {"duration": 1, "easing": "linear"}}}],
        ["style", 2, {"size": {"width": 300}}],
        ["create", 1, "Box", {"style": [1]}], ["mount", 1, "hud", null]]));
    u.tick(&at(0.0));
    u.commit(json!([["set", 1, {"style": [1, 2]}]]));
    u.tick(&at(0.0));
    assert_eq!(u.core.layout_of(1, 1).unwrap()[2], 100.0, "laid out where it eases from");
    u.tick(&at(0.5));
    let w = u.core.layout_of(1, 1).unwrap()[2];
    assert!((w - 200.0).abs() < 1.0, "{w}");
    assert_eq!(u.core.layout_of(1, 1).unwrap()[3], 40.0);
    u.tick(&at(1.0));
    assert_eq!(u.core.layout_of(1, 1).unwrap()[2], 300.0);
}

#[test]
fn an_enter_plays_as_a_root_first_shows_and_an_exit_as_it_goes() {
    let mut u = Ui::new();
    u.commit(json!([
        ["style", 1, {"size": {"width": 100, "height": 40}, "background": "#ffffff",
            "enter": {"opacity": 0, "translate": {"y": -20}, "duration": 1, "easing": "linear"},
            "exit": {"opacity": 0, "scale": 0.5, "duration": 2, "easing": "linear"}}],
        ["create", 1, "Box", {"style": 1}], ["mount", 1, "hud", null]]));
    u.tick(&at(0.0));
    assert_eq!(opacity(&u, 1), 0.0);
    u.tick(&at(0.25));
    let l = u.core.look_of(1, 1).unwrap();
    assert!((opacity(&u, 1) - 0.25).abs() < 1e-3);
    assert!((l["translate"][1].as_f64().unwrap() + 15.0).abs() < 1e-3, "{l}");
    let f = u.tick(&at(0.25)).unwrap();
    let q = f.list.quads[0];
    assert!((q.rect[1] - (32.0 - 10.0)).abs() < 0.01, "moved up by what is left of the enter's move: {:?}", q.rect);
    assert!((q.color[3] - 0.5).abs() < 1e-3);
    u.tick(&at(1.0));
    assert_eq!(opacity(&u, 1), 1.0);
    // (unmounted and removed: gone from the mod's tree at once, its exit drawn from its last list)
    u.commit(json!([["unmount", 1], ["remove", 1]]));
    let f = u.tick(&at(0.0)).unwrap();
    assert_eq!(f.roots.len(), 1, "its exit's group");
    assert!(u.core.tree().as_array().unwrap().is_empty());
    let f = u.tick(&at(1.0)).unwrap();
    let q = f.list.quads[0];
    assert!((q.color[3] - 0.5).abs() < 1e-3, "half faded: {:?}", q.color);
    assert!(((q.rect[2] - q.rect[0]) - 75.0).abs() < 0.01, "scaled about its middle: {:?}", q.rect);
    let l = u.core.look_of(1, 1).expect("a test sees it leave");
    assert_eq!(l["leaving"], true);
    assert!((l["opacity"].as_f64().unwrap() - 0.5).abs() < 1e-3);
    assert!(u.core.output().flags & out::ANIMATING != 0);
    let f = u.tick(&at(1.0)).unwrap();
    assert!(f.roots.is_empty() && f.list.quads.is_empty(), "over");
    assert!(u.core.look_of(1, 1).is_none());
    assert!(u.tick(&at(1.0)).is_none());
}

#[test]
fn a_root_with_no_exit_goes_at_once() {
    let mut u = Ui::new();
    u.commit(json!([["style", 1, {"size": {"width": 10, "height": 10}, "background": "#ffffff"}],
        ["create", 1, "Box", {"style": 1}], ["mount", 1, "hud", null]]));
    u.tick(&at(0.0));
    u.commit(json!([["remove", 1]]));
    assert!(u.tick(&at(0.0)).unwrap().roots.is_empty());
}

#[test]
fn a_mount_for_seconds_plays_its_exit_and_tells_its_mod() {
    let mut u = Ui::new();
    u.commit(json!([
        ["style", 1, {"size": {"width": 100, "height": 40}, "background": "#ffffff",
            "exit": {"opacity": 0, "duration": 1, "easing": "linear"}}],
        ["create", 1, "Box", {"style": 1}], ["mount", 1, "hud", null], ["lifetime", 1, 3]]));
    u.tick(&at(0.0));
    for _ in 0..29 {
        u.tick(&at(0.1));
    }
    assert!(u.core.take_events().is_empty(), "2.9 s: still shown");
    assert_eq!(opacity(&u, 1), 1.0);
    u.tick(&at(0.1));
    let ev = u.core.take_events();
    assert_eq!((ev.len(), ev[0].node, ev[0].kind), (1, 1, Ev::Expire), "its mod hears its time ran out");
    assert_eq!(u.core.tree()[0]["closed"], true, "not shown, though its mod has it till it unmounts it");
    u.tick(&at(0.5));
    assert!((opacity(&u, 1) - 0.5).abs() < 1e-3, "fading");
    // (the reconciler unmounts it: the exit already playing goes on, not again)
    u.commit(json!([["unmount", 1], ["remove", 1]]));
    let f = u.tick(&at(0.0)).unwrap();
    assert_eq!(f.roots.len(), 1);
    u.tick(&at(0.5));
    assert!(u.core.look_of(1, 1).is_none(), "gone at 4 s");
}

#[test]
fn a_lifetime_is_a_mounted_roots() {
    let mut s = Shadow::default();
    let e = s.commit(&json!([["create", 1, "Box", null], ["lifetime", 1, 3]]), ALL, &|_| Ok(())).unwrap_err();
    assert!(e.to_string().contains("not mounted"), "{e}");
}

#[test]
fn translate_and_scale_move_a_node_and_its_children_as_painted() {
    let mut u = Ui::new();
    u.commit(json!([
        ["style", 1, {"size": {"width": 100, "height": 100}, "translate": {"x": 50}, "scale": 2}],
        ["style", 2, {"size": {"width": 10, "height": 10}, "background": "#ffffff"}],
        ["create", 1, "Box", {"style": 1}], ["create", 2, "Box", {"style": 2}], ["insert", 1, 2, 0],
        ["mount", 1, "hud", {"region": "top-left", "margin": 0}]]));
    let f = u.tick(&at(0.0)).unwrap();
    // (the child at 0..10 of the box, scaled 2 about the box's middle (50, 50), then 50 across)
    assert_eq!(f.list.quads[0].rect, [0.0, -50.0, 20.0, -30.0]);
    assert_eq!(u.core.layout_of(1, 2).unwrap()[..2], [0.0, 0.0], "its place in the layout kept");
}

#[test]
fn a_click_on_a_rows_name_focuses_its_control() {
    // (a Field: its label, then its control on the same line. The label is no control: a click on it focuses the
    // control beside it, as an HTML label's does; the Insert menu's rows are Fields)
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W"}],
        ["style", 1, {"flexDirection": "row", "size": {"width": 600, "height": 40}}], ["style", 2, {"size": {"width": 200}}],
        ["create", 2, "Box", {"style": 1}], ["create", 3, "Text", {"style": 2}], ["text", 3, "Sharpness"],
        ["create", 4, "Slider", {"min": 0, "max": 10, "step": 1, "value": 5, "onChange": true, "style": 2}],
        ["create", 5, "Pressable", {"onPress": true, "autoFocus": true}],
        ["insert", 2, 3, 0], ["insert", 2, 4, 0], ["insert", 1, 2, 0], ["insert", 1, 5, 0],
        ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    let field = u.core.hit((1, 4)).unwrap().rect;
    assert_eq!(u.core.focused().1, Some((1, 5)), "its autoFocus control first");
    let p = [field[0] - 100.0, (field[1] + field[3]) * 0.5]; // (on the name, left of the slider)
    u.tick(&Input {
        pointer: p,
        pressed: button::LEFT,
        buttons: button::LEFT,
        flags: flag::POINTER_IN,
        ..Input::default()
    });
    u.tick(&Input { pointer: p, released: button::LEFT, flags: flag::POINTER_IN, ..Input::default() });
    assert_eq!(u.core.focused().1, Some((1, 4)), "the name's control focused");
    assert!(!u.core.take_events().iter().any(|e| e.node == 4 && e.kind == Ev::Change), "focused only, not changed");
}

/// A Slider's drag is exact: the thumb's centre under the pointer at every point, the ends too, and off the track
/// the drag still holds (clamped); a press beside the thumb jumps it there.
#[test]
fn a_slider_drag_keeps_the_thumbs_centre_under_the_pointer() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W"}], ["style", 2, {"size": {"width": 600, "height": 60}}],
        ["create", 4, "Slider", {"min": 0, "max": 1000, "step": 0.001, "value": 500, "onChange": true, "style": 2}],
        ["insert", 1, 4, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    let r = u.core.hit((1, 4)).unwrap().rect;
    let y = (r[1] + r[3]) * 0.5;
    let props = u.core.mods.get(&1).and_then(|d| d.nodes.get(&4)).map(|n| Arc::clone(&n.props)).unwrap();
    let thumb = |u: &Ui| {
        let v = u.core.widgets.pending.get(&(1, 4)).copied().unwrap_or(props.value);
        let t = paint::slider_track(r, paint::slider_text(&props, v).is_some(), false);
        #[allow(clippy::cast_possible_truncation)]
        let share = (v / 1000.0) as f32;
        (t, t[0] + (t[1] - t[0]) * share)
    };
    let (t, _) = thumb(&u);
    let x0 = t[0] + 40.0;
    u.tick(&Input {
        pointer: [x0, y],
        pressed: button::LEFT,
        buttons: button::LEFT,
        flags: flag::POINTER_IN,
        ..Input::default()
    });
    assert!((thumb(&u).1 - x0).abs() < 1.0, "a press beside it: the thumb jumps under the pointer");
    for x in [t[0], t[0] + 1.0, (t[0] + t[1]) * 0.5, t[1] - 3.0, t[1], t[0] + 123.4] {
        u.tick(&Input { pointer: [x, y], buttons: button::LEFT, flags: flag::POINTER_IN, ..Input::default() });
        assert!((thumb(&u).1 - x).abs() < 1.0, "at {x}: the thumb at {}", thumb(&u).1);
    }
    // (off the track and off the control: held, at its end)
    u.tick(&Input {
        pointer: [r[2] + 200.0, y + 300.0],
        buttons: button::LEFT,
        flags: flag::POINTER_IN,
        ..Input::default()
    });
    assert!((thumb(&u).1 - t[1]).abs() < 1.0, "past the end: at its end");
}

#[test]
fn a_control_gone_from_an_open_window_gives_the_focus_to_its_autofocus_one() {
    // (the Insert menu's restart question: the page's rows swapped for its two buttons in the same hosted page)
    let mut u = Ui::new();
    window(&mut u);
    u.tick(&Input::default());
    assert_eq!(u.core.focused().1, Some((1, 2)));
    u.commit(json!([["remove", 2], ["remove", 3], ["remove", 4],
        ["create", 6, "Pressable", {"onPress": true}], ["create", 7, "Pressable", {"onPress": true, "autoFocus": true}],
        ["insert", 1, 6, 0], ["insert", 1, 7, 0]]));
    u.tick(&Input::default());
    assert_eq!(u.core.focused().1, Some((1, 7)), "the autoFocus control");
    u.tick(&Input { nav: navb::CONFIRM, ..Input::default() });
    assert!(u.core.take_events().iter().any(|e| e.node == 7 && e.kind == Ev::Press), "Enter presses it");
}

#[test]
fn a_tab_switched_from_a_row_focuses_the_new_pages_first_row() {
    // (the Insert menu: E on a row switches the tab; the row goes with its page, and the focus lands on the new page's
    // first row, not nowhere; on the tab strip it stays there)
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W"}],
        ["create", 2, "Tabs", {"titles": ["Video", "Audio"], "selected": 0}],
        ["create", 3, "Pressable", {"onPress": true, "autoFocus": true}],
        ["insert", 1, 2, 0], ["insert", 1, 3, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    assert_eq!(u.core.focused().1, Some((1, 3)), "a row of Video");
    u.commit(json!([["set", 2, {"selected": 1}], ["remove", 3], ["create", 4, "Pressable", {"onPress": true}],
        ["create", 5, "Pressable", {"onPress": true}], ["insert", 1, 4, 0], ["insert", 1, 5, 0]]));
    u.tick(&Input::default());
    assert_eq!(u.core.focused().1, Some((1, 4)), "Audio's first row");
    u.tick(&Input { nav: navb::UP, ..Input::default() });
    assert_eq!(u.core.focused().1, Some((1, 2)), "up to the strip");
    u.commit(json!([["set", 2, {"selected": 0}], ["remove", 4], ["remove", 5],
        ["create", 6, "Pressable", {"onPress": true}], ["insert", 1, 6, 0]]));
    u.tick(&Input::default());
    assert_eq!(u.core.focused().1, Some((1, 2)), "on the strip: it stays there");
}

#[test]
fn a_trees_going_makes_a_frame_without_it() {
    // (the start-up screen and the menu's frame end with `Msg::Gone`; with nothing else changing, the renderer was
    // given the last frame, theirs still in it, again)
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Box", null], ["create", 2, "Text", null], ["insert", 1, 2, 0],
        ["text", 2, "Hello"], ["mount", 1, "hud", {"region": "top-left"}]]));
    let idle = Input::default();
    assert!(!u.tick(&idle).expect("the first frame").list.batches.is_empty());
    u.core.apply(Msg::Gone(1));
    let f = u.tick(&idle).expect("a frame for the tree gone");
    assert!(f.list.batches.is_empty(), "nothing of it drawn");
    assert!(u.tick(&idle).is_none(), "then idle");
}

#[test]
fn an_autofocus_list_drawn_after_the_window_opened_takes_the_focus() {
    // (the mod inspector: its window's first controls drawn in one flush, its table, a List with autoFocus, in the next
    // (a render slice cut short); the table takes the focus from the first control, as it would have had it come first)
    let mut u = Ui::new();
    window(&mut u);
    u.tick(&Input::default());
    assert_eq!(u.core.focused().1, Some((1, 2)), "the first control, none asking");
    u.commit(json!([["style", 2, {"size": {"height": 200}}],
        ["create", 9, "List", {"count": 3, "itemSize": 40, "style": 2, "onChange": true, "autoFocus": true}],
        ["insert", 1, 9, 3]]));
    u.tick(&Input::default());
    assert_eq!(u.core.focused().1, Some((1, 9)), "the autoFocus List");
}

/// A box's shadow is one SHADOW quad: the box moved by its offset and grown by its spread, its blur's sigma half the
/// blur, its corners the box's; drawn (the reference, as the renderer's shader) as the Gaussian in closed form: whole
/// inside, half at its edge, nothing three sigma past it.
#[test]
fn a_box_shadow_is_one_quad_of_the_blurred_shape() {
    let mut u = Ui::new();
    u.commit(json!([["style", 1, {"size": {"width": 100, "height": 40}, "background": "#ffffff", "borderRadius": 8,
            "boxShadow": {"x": 4, "y": 6, "blur": 20, "spread": 2, "color": "#00000080"}}],
        ["create", 1, "Box", {"style": 1}], ["mount", 1, "hud", null]]));
    let f = u.tick(&Input::default()).unwrap();
    let b = u.core.layout_of(1, 1).unwrap();
    let q = f.list.quads[0];
    assert_eq!(q.kind, crate::draw::quad::SHADOW);
    let want = [b[0] + 4.0 - 2.0, b[1] + 6.0 - 2.0, b[0] + b[2] + 4.0 + 2.0, b[1] + b[3] + 6.0 + 2.0];
    for k in 0..4 {
        assert!((q.rect[k] - want[k]).abs() < 0.01, "{:?} against {want:?}", q.rect);
    }
    assert!((q.blur - 10.0).abs() < 1e-3, "sigma: half the blur");
    assert_eq!(q.radii, [8.0; 4]);
    assert!((q.color[3] - 128.0 / 255.0).abs() < 0.01);
    #[cfg(feature = "reference")]
    {
        let mid = [(q.rect[0] + q.rect[2]) * 0.5, (q.rect[1] + q.rect[3]) * 0.5];
        let wide = [q.rect[0] - 200.0, q.rect[1] - 200.0, q.rect[2] + 200.0, q.rect[3] + 200.0];
        assert!(crate::reference::shadow(wide, mid, q.blur, 8.0) > 0.99);
        let edge = crate::reference::shadow(q.rect, [mid[0], q.rect[1]], q.blur, 8.0);
        assert!((edge - 0.5).abs() < 0.15, "half at the edge: {edge}");
        assert!(crate::reference::shadow(q.rect, [mid[0], q.rect[1] - 3.0 * q.blur - 1.0], q.blur, 8.0) < 0.01);
    }
}

/// Tabs with a control on each panel, in a window with the focus: (its Tabs is node 2, the panels' controls 10 and 20).
fn tabbed(u: &mut Ui) {
    u.commit(json!([["create", 1, "Window", {"title": "W"}],
        ["create", 2, "Tabs", {"titles": ["A", "B"], "onChange": true}],
        ["create", 3, "Box", null], ["create", 4, "Box", null],
        ["style", 1, {"size": {"width": 200, "height": 60}}],
        ["create", 10, "Pressable", {"onPress": true, "style": 1}], ["create", 20, "Pressable", {"onPress": true, "style": 1}],
        ["create", 21, "Pressable", {"onPress": true, "style": 1}],
        ["insert", 1, 2, 0], ["insert", 2, 3, 0], ["insert", 2, 4, 0], ["insert", 3, 10, 0], ["insert", 4, 20, 0],
        ["insert", 4, 21, 0], ["mount", 1, "window", {"focus": true}]]));
}

#[test]
fn a_tab_switched_to_gives_the_focus_to_its_first_control_not_the_tabs() {
    let mut u = Ui::new();
    tabbed(&mut u);
    u.tick(&Input::default());
    u.tick(&Input::default());
    // (Right on the tab bar: the next tab, the focus staying on the bar; Down: that tab's first control)
    u.core.set_focus(Some((1, 2)));
    u.tick(&Input { nav: navb::RIGHT, ..Input::default() });
    u.tick(&Input::default());
    assert_eq!(u.core.focused().1, Some((1, 2)), "still the tab bar");
    u.tick(&Input { nav: navb::DOWN, ..Input::default() });
    assert_eq!(u.core.focused().1, Some((1, 20)), "B's first control");
    u.tick(&Input { nav: navb::RIGHT, ..Input::default() });
    assert_eq!(u.core.focused().1, Some((1, 21)));
    u.tick(&Input { nav: navb::TAB_NEXT, ..Input::default() });
    u.tick(&Input::default());
    assert_eq!(u.core.focused().1, Some((1, 10)), "A's first control");
}

/// A click shows no focus ring, in the very frame it lands, as `:focus-visible`: the click is the pointer's mode at
/// once, the ring the keys' and the pad's alone (the ring flashed on a clicked tab for a frame).
#[test]
fn a_click_in_the_keys_mode_draws_no_focus_ring_in_its_frame() {
    let mut u = Ui::new();
    tabbed(&mut u);
    u.tick(&Input::default());
    u.core.set_focus(Some((1, 2)));
    let focus = u.core.color("$focus").unwrap();
    let rings = |f: &crate::core::Frame| {
        f.list
            .quads
            .iter()
            .filter(|q| q.border[0] > 0.0 && (0..4).all(|i| (q.border_color[i] - focus[i]).abs() < 1e-3))
            .count()
    };
    let f = u.tick(&Input { nav: navb::RIGHT, ..Input::default() }).unwrap();
    assert!(!u.core.pointer_mode());
    assert!(rings(&f) > 0, "the keys' mode: the tab bar's ring shows");
    let r = u.core.hit((1, 2)).unwrap().rect;
    let at = [r[0] + 12.0, r[1] + 6.0];
    let f = u.tick(&Input { pointer: at, pressed: button::LEFT, flags: flag::POINTER_IN, ..Input::default() }).unwrap();
    assert!(u.core.pointer_mode(), "the click: the pointer's mode");
    assert_eq!(rings(&f), 0, "no ring in the click's frame");
    if let Some(f) = u.tick(&Input { pointer: at, released: button::LEFT, flags: flag::POINTER_IN, ..Input::default() })
    {
        assert_eq!(rings(&f), 0, "nor after");
    }
}

#[test]
fn the_focus_scrolls_into_view_eased_and_a_held_pad_retargets() {
    let mut u = Ui::new();
    let mut b = vec![
        json!(["create", 1, "Window", {"title": "W"}]),
        json!(["style", 1, {"size": {"height": 60}, "flexShrink": 0}]),
        json!(["style", 2, {"size": {"height": 130}}]),
        json!(["create", 2, "Scroll", {"style": 2}]),
        json!(["insert", 1, 2, 0]),
    ];
    for i in 0..8 {
        b.push(json!(["create", 10 + i, "Pressable", {"onPress": true, "style": 1}]));
        b.push(json!(["insert", 2, 10 + i, 0]));
    }
    b.push(json!(["mount", 1, "window", {"focus": true}]));
    u.commit(Value::Array(b));
    u.tick(&Input::default());
    u.tick(&Input { nav: navb::DOWN, ..Input::default() });
    u.tick(&Input { nav: navb::DOWN, ..Input::default() });
    let (now, to) = u.core.scroll_of((1, 2));
    assert!(to > now, "it eases to where the third row shows: {now} to {to}");
    let first = to;
    // (a held pad's next repeat, before it got there: the target moves on, from where it was going)
    u.tick(&Input { nav: navb::DOWN, dt: 0.03, ..Input::default() });
    let (mid, to) = u.core.scroll_of((1, 2));
    assert!(to > first && mid > now && mid < to, "{now} {mid} {first} {to}");
    let row = u.core.hit((1, 13)).unwrap().rect;
    u.tick(&Input { dt: 1.0, ..Input::default() });
    let (end, _) = u.core.scroll_of((1, 2));
    assert!((end - to).abs() < 1e-3, "there: {end} {to}");
    assert!(u.core.output().flags & out::ANIMATING == 0, "nothing eases now");
    let v = u.core.hit((1, 13)).unwrap().visible;
    assert!(v[3] > v[1] && (v[3] - v[1] - (row[3] - row[1])).abs() < 1.0, "the fourth row wholly in view");
}

#[test]
fn the_pointer_hovers_a_control_and_leaves_it_and_the_focus_stays() {
    let mut u = Ui::new();
    window(&mut u);
    u.tick(&Input::default());
    let r = u.core.hit((1, 3)).unwrap().rect;
    let over = [(r[0] + r[2]) * 0.5, (r[1] + r[3]) * 0.5];
    u.tick(&Input { pointer: over, flags: flag::POINTER_IN, ..Input::default() });
    assert_eq!(u.core.hovered(), Some((1, 3)));
    assert_eq!(u.core.focused().1, Some((1, 2)), "hover is not the focus (HOVER_FOCUSES off)");
    assert!(u.core.pointer_mode());
    u.tick(&Input { pointer: [1900.0, 1070.0], flags: flag::POINTER_IN, ..Input::default() });
    assert_eq!(u.core.hovered(), None);
    u.tick(&Input { pointer: [1900.0, 1070.0], nav: navb::DOWN, ..Input::default() });
    assert!(!u.core.pointer_mode(), "a key: the keys' look again");
}

/// A dropdown shows up to POPUP_ROWS options at once where they fit, flipping up when there is more room above.
#[test]
fn a_dropdown_shows_up_to_eleven_rows_where_they_fit() {
    let (r, row) = crate::widgets::popup_rect([100.0, 100.0, 500.0, 160.0], 30, [0.0, 0.0, 1920.0, 1080.0], 1.0);
    assert!((r[3] - r[1] - 11.0 * row).abs() < 0.5, "eleven rows under it: {r:?}");
    let (r, _) = crate::widgets::popup_rect([100.0, 900.0, 500.0, 960.0], 30, [0.0, 0.0, 1920.0, 1080.0], 1.0);
    assert!(r[3] <= 900.0 && (r[3] - r[1] - 11.0 * row).abs() < 0.5, "near the bottom: above it, eleven rows: {r:?}");
    let (r, _) = crate::widgets::popup_rect([100.0, 100.0, 500.0, 160.0], 4, [0.0, 0.0, 1920.0, 1080.0], 1.0);
    assert!((r[3] - r[1] - 4.0 * row).abs() < 0.5, "a short list: as long as it is");
}

/// A long dropdown's list scrolls as every Scroll does: its scrollbar (the shared one) dragged 1:1, the wheel's glide.
#[test]
fn a_long_dropdowns_list_has_the_shared_scrollbar_dragged_one_to_one() {
    let mut u = Ui::new();
    let options: Vec<String> = (0..30).map(|i| format!("Option {i}")).collect();
    u.commit(json!([["create", 1, "Window", {"title": "W"}],
        ["style", 90, {"size": {"width": 540, "height": 60}}],
        ["create", 2, "Choice", {"style": 90, "options": options, "value": 0, "onChange": true}],
        ["insert", 1, 2, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    let r = u.core.hit((1, 2)).unwrap().rect;
    let mid = [(r[0] + r[2]) * 0.5, (r[1] + r[3]) * 0.5];
    let at = |p: [f32; 2], pressed: u32| Input {
        pointer: p,
        pressed,
        buttons: if pressed != 0 { button::LEFT } else { 0 },
        flags: flag::POINTER_IN,
        ..Input::default()
    };
    u.tick(&at(mid, button::LEFT));
    u.tick(&Input { pointer: mid, released: button::LEFT, flags: flag::POINTER_IN, ..Input::default() });
    let (_, list, _) = u.core.dropdown().expect("open");
    let all = 30.0 * crate::widgets::POPUP_ROW;
    let view = list[3] - list[1];
    let thumb = paint::scrollbar_thumb(list, view, all, 0.0, 1.0).expect("its scrollbar");
    let track = paint::scrollbar_track(list, 1.0);
    let travel = (track[3] - track[1]) - (thumb[3] - thumb[1]);
    let grab = [(thumb[0] + thumb[2]) * 0.5, thumb[1] + 4.0];
    u.tick(&at(grab, button::LEFT));
    assert!(u.core.dropdown().is_some(), "a press on its scrollbar keeps it open");
    for dy in [20.0, 80.0] {
        u.tick(&Input {
            pointer: [grab[0], grab[1] + dy],
            buttons: button::LEFT,
            flags: flag::POINTER_IN,
            ..Input::default()
        });
        let now = u.core.widgets.popup.unwrap().scroll;
        assert!((now - dy / travel * (all - view)).abs() < 0.5, "{dy}: {now}");
    }
}

#[test]
fn a_click_opens_a_choice_as_a_dropdown_and_a_click_on_an_option_chooses_it() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W"}],
        ["style", 90, {"size": {"width": 540, "height": 60}}],
        ["create", 2, "Choice", {"style": 90, "options": ["Low", "Medium", "High", "Ultra"], "value": 1, "onChange": true}],
        ["insert", 1, 2, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    let r = u.core.hit((1, 2)).unwrap().rect;
    let mid = [(r[0] + r[2]) * 0.5, (r[1] + r[3]) * 0.5];
    let click = |p: [f32; 2]| Input {
        pointer: p,
        pressed: button::LEFT,
        buttons: button::LEFT,
        flags: flag::POINTER_IN,
        ..Input::default()
    };
    let up = |p: [f32; 2]| Input { pointer: p, released: button::LEFT, flags: flag::POINTER_IN, ..Input::default() };
    u.tick(&click(mid));
    u.tick(&up(mid));
    let (k, list, row) = u.core.dropdown().expect("open");
    assert_eq!(k, (1, 2));
    assert!(list[1] >= r[3], "under its control");
    assert!(!u.core.take_events().iter().any(|e| e.kind == Ev::Change), "opening it changes nothing");
    // (the third option, High: index 2)
    let p = [(list[0] + list[2]) * 0.5, list[1] + row * 2.5];
    u.tick(&Input { pointer: p, flags: flag::POINTER_IN, ..Input::default() });
    u.tick(&click(p));
    u.tick(&up(p));
    let evs = u.core.take_events();
    assert!(evs.iter().any(|e| e.node == 2 && e.kind == Ev::Change && e.payload == Payload::Number(2.0)), "{evs:?}");
    assert!(u.core.dropdown().is_none(), "closed");
    // (a click outside it closes it, choosing nothing; so does Back)
    u.tick(&click(mid));
    u.tick(&up(mid));
    assert!(u.core.dropdown().is_some());
    u.tick(&click([1900.0, 1070.0]));
    assert!(u.core.dropdown().is_none());
    assert!(!u.core.take_events().iter().any(|e| e.kind == Ev::Change));
    u.tick(&click(mid));
    u.tick(&up(mid));
    u.tick(&Input { pointer: mid, nav: navb::BACK, ..Input::default() });
    assert!(u.core.dropdown().is_none());
    assert_eq!(u.core.focused().0, Some((1, 1)), "Back closed the dropdown, not the window");
}

/// The hosted page has no title bar: a click on its first row, at its top, was taken as a drag of a window's title bar
/// and the row never heard it (the Insert menu's top Choice could not be clicked).
#[test]
fn a_click_at_the_hosted_pages_top_is_its_rows_and_opens_its_dropdown() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Box", null],
        ["style", 90, {"size": {"width": 540, "height": 60}}],
        ["create", 2, "Choice", {"style": 90, "options": ["A", "B", "C"], "value": 0, "onChange": true}],
        ["insert", 1, 2, 0], ["mount", 1, "settings", null]]));
    let host = Some(Host {
        rect: [100.0, 100.0, 900.0, 700.0],
        mod_id: "test".into(),
        surface: 1,
        bar: Some([0.0, 0.0, 1920.0, 80.0]),
        fallback: None,
        unhosted: None,
        hint_bar: 0.0,
        lift: false,
        action: None,
        density: 1.0,
    });
    let at = |p: [f32; 2], pressed, released| Input {
        flags: flag::MENU_OPEN | flag::HOSTED | flag::POINTER_IN,
        pointer: p,
        pressed,
        released,
        host: host.clone(),
        ..Input::default()
    };
    u.tick(&at([0.0, 0.0], 0, 0));
    u.tick(&at([0.0, 0.0], 0, 0));
    let r = u.core.hit((1, 2)).unwrap().rect;
    assert!(r[1] - 100.0 < TITLE_BAR, "the row at the page's top");
    let m = [(r[0] + r[2]) * 0.5, (r[1] + r[3]) * 0.5];
    u.tick(&at(m, 0, 0));
    u.tick(&at(m, button::LEFT, 0));
    u.tick(&at(m, 0, button::LEFT));
    assert_eq!(u.core.dropdown().map(|d| d.0), Some((1, 2)), "open");
    let p = u.core.dropdown_option_at(1).unwrap();
    u.tick(&at(p, button::LEFT, 0));
    u.tick(&at(p, 0, button::LEFT));
    assert!(
        u.core.take_events().iter().any(|e| e.node == 2 && e.kind == Ev::Change && e.payload == Payload::Number(1.0))
    );
    assert!(u.core.dropdown().is_none());
}

/// The Insert menu's Mods tab (#3348): the hosted page (mod 1) holds a Slot, another mod (2) fills it with a Choice (6)
/// and six rows (11 on) under it, which its open list covers. The host's input at `p`, pressed and released.
fn mods_tab_choice(u: &mut Ui) -> impl Fn([f32; 2], u32, u32) -> Input + use<> {
    mods_tab(u, plain_page(), ChoiceAt { over: 0, under: 6, nested: false }).1
}

/// The hosted page of [`mods_tab`]: a Box the card's size, the Slot (3) in it.
fn plain_page() -> Value {
    let column = json!({"flexDirection": "column", "size": {"width": "100%", "height": "100%"}});
    json!([["style", 1, column], ["create", 1, "Box", {"style": 1}],
        ["create", 3, "Slot", {"name": "body"}], ["insert", 1, 3, 0], ["mount", 1, "settings", null]])
}

/// Where [`mods_tab`]'s Choice is in its filler's column: `over` and `under` it rows (Pressables 60 high, 10 on, its
/// own place skipped); in a filler (mod 3) of a slot of the filler's own (mod 2) when `nested`.
struct ChoiceAt {
    over: u32,
    under: u32,
    nested: bool,
}

/// [`mods_tab_choice`] with the hosted page `page` (mod 1's ops: a Slot "body" in it) and the Choice where `c` says,
/// opened by a click on the part of it shown. The Choice's key, and the host's input at `p`, pressed and released.
fn mods_tab(u: &mut Ui, page: Value, c: ChoiceAt) -> (Key, impl Fn([f32; 2], u32, u32) -> Input + use<>) {
    u.commit(page);
    let mount = |u: &mut Ui, serial: u32, id: &str, b: Vec<Value>| {
        let changes = Shadow::default().commit(&Value::Array(b), ALL, &|_| Ok(())).unwrap();
        u.core.apply(Msg::Batch { mod_serial: serial, id: Arc::from(id), name: Arc::from(id), changes });
    };
    let column = json!(["style", 1, {"flexDirection": "column", "size": {"width": "100%"}}]);
    let body = format!("{:x}", crate::ops::slot_hash("test", "body"));
    let (serial, hash) = if c.nested {
        // (the Mods tab's page a Slot of its own, which a third mod fills)
        let inner = json!(["create", 4, "Slot", {"name": "inner"}]);
        let b = [inner, json!(["insert", 5, 4, 0]), json!(["mount", 5, "slot", {"hash": body}])];
        mount(
            u,
            2,
            "mods-tab",
            [column.clone(), json!(["create", 5, "Box", {"style": 1}])].into_iter().chain(b).collect(),
        );
        (3, format!("{:x}", crate::ops::slot_hash("mods-tab", "inner")))
    } else {
        (2, body)
    };
    let mut b = vec![
        column,
        json!(["style", 2, {"size": {"width": 540, "height": 60}, "flexShrink": 0}]),
        json!(["create", 5, "Box", {"style": 1}]),
    ];
    let choice = json!({"style": 2, "options": ["Small", "Medium", "Large", "Huge"], "value": 0, "onChange": true});
    let row = json!({"onPress": true, "style": 2});
    for i in 0..=c.over + c.under {
        let (id, kind, props) = if i == c.over { (6, "Choice", &choice) } else { (10 + i, "Pressable", &row) };
        b.extend([json!(["create", id, kind, props]), json!(["insert", 5, id, 0])]);
    }
    b.push(json!(["mount", 5, "slot", {"hash": hash}]));
    mount(u, serial, "filler", b);
    let host = Some(Host {
        rect: [100.0, 100.0, 900.0, 700.0],
        mod_id: "test".into(),
        surface: 1,
        bar: None,
        fallback: None,
        unhosted: None,
        hint_bar: 0.0,
        lift: false,
        action: None,
        density: 1.0,
    });
    let at = move |p: [f32; 2], pressed, released| Input {
        flags: flag::MENU_OPEN | flag::HOSTED | flag::POINTER_IN,
        pointer: p,
        pressed,
        released,
        buttons: if pressed != 0 { button::LEFT } else { 0 },
        host: host.clone(),
        ..Input::default()
    };
    for _ in 0..5 {
        u.tick(&at([0.0, 0.0], 0, 0));
    }
    let k = (serial, 6);
    let r = u.core.hit(k).expect("the filler's Choice is shown").visible;
    let m = [(r[0] + r[2]) * 0.5, (r[1] + r[3]) * 0.5];
    u.tick(&at(m, 0, 0));
    u.tick(&at(m, button::LEFT, 0));
    u.tick(&at(m, 0, button::LEFT));
    assert_eq!(u.core.dropdown().map(|d| d.0), Some(k), "open");
    (k, at)
}

/// #3348: a click on an option of a Choice in a slot's filler (a mod's setting in the Insert menu's Mods tab) chooses
/// it, as the keys do; the hosted page under the pointer is the filler's window, not another mod's over the list.
#[test]
fn a_click_on_an_option_of_a_choice_in_a_slots_filler_chooses_it() {
    let mut u = Ui::new();
    let at = mods_tab_choice(&mut u);
    u.core.take_events();
    let p = u.core.dropdown_option_at(2).unwrap();
    u.tick(&at(p, 0, 0));
    u.tick(&at(p, button::LEFT, 0));
    u.tick(&at(p, 0, button::LEFT));
    let evs = u.core.take_events();
    assert!(
        evs.iter()
            .any(|e| e.mod_serial == 2 && e.node == 6 && e.kind == Ev::Change && e.payload == Payload::Number(2.0)),
        "the clicked option reaches the filler's Choice: {evs:?}"
    );
    assert!(!evs.iter().any(|e| e.kind == Ev::Press), "the rows under the list hear nothing: {evs:?}");
    assert!(u.core.dropdown().is_none(), "closed");
}

/// #3348: the pointer over the open list of a filler's Choice is the list's: its cursor follows it, and the filler's
/// rows under the list are not hovered.
#[test]
fn the_pointer_over_the_list_of_a_choice_in_a_slots_filler_is_the_lists() {
    let mut u = Ui::new();
    let at = mods_tab_choice(&mut u);
    let p = u.core.dropdown_option_at(3).unwrap();
    assert!((10..20).filter_map(|id| u.core.hit((2, id))).any(|h| inside(h.visible, p)), "the list covers a row");
    u.tick(&at(p, 0, 0));
    assert_eq!(u.core.hover, None, "no row under the list hovered");
    assert_eq!(u.core.dropdown_cursor(), Some(3), "the cursor under the pointer");
}

/// #3348's rule kept: where another mod's window is over the open list of a Choice in a window's slot filler, the
/// pointer there is that window's (its row hovered), and a click there chooses nothing.
#[test]
fn another_mods_window_over_the_list_of_a_fillers_choice_has_the_pointer() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W", "width": 600, "x": 100, "y": 100}],
        ["create", 3, "Slot", {"name": "body"}], ["insert", 1, 3, 0], ["mount", 1, "window", {"focus": true}]]));
    let hash = format!("{:x}", crate::ops::slot_hash("test", "body"));
    let mount = |u: &mut Ui, serial, id: &str, b: Value| {
        let changes = Shadow::default().commit(&b, ALL, &|_| Ok(())).unwrap();
        u.core.apply(Msg::Batch { mod_serial: serial, id: Arc::from(id), name: Arc::from(id), changes });
        for _ in 0..3 {
            u.tick(&Input::default());
        }
    };
    mount(
        &mut u,
        2,
        "filler",
        json!([["style", 1, {"size": {"width": 540, "height": 60}}],
        ["create", 6, "Choice", {"style": 1, "options": ["A", "B", "C", "D", "E", "F"], "value": 0, "onChange": true}],
        ["mount", 6, "slot", {"hash": hash}]]),
    );
    // (a third mod's window just under the first, which the list opens over)
    let below = u.core.window_frame((1, 1)).unwrap()[3] + 5.0;
    mount(
        &mut u,
        3,
        "third",
        json!([["style", 1, {"size": {"width": 600, "height": 400}}],
        ["create", 1, "Window", {"title": "T", "width": 600, "x": 100, "y": below}],
        ["create", 2, "Pressable", {"onPress": true, "style": 1}], ["insert", 1, 2, 0], ["mount", 1, "window", null]]),
    );
    let r = u.core.hit((2, 6)).unwrap().rect;
    click(&mut u, &Input::default(), [(r[0] + r[2]) * 0.5, (r[1] + r[3]) * 0.5]);
    assert_eq!(u.core.dropdown().map(|d| d.0), Some((2, 6)), "open");
    let row = u.core.hit((3, 2)).unwrap().visible;
    let p = (0..6).filter_map(|i| u.core.dropdown_option_at(i)).find(|p| inside(row, *p)).expect("an option over it");
    assert_eq!(u.core.window_at(p), Some((3, 1)), "the other window over the list there");
    u.core.take_events();
    u.tick(&Input { pointer: p, flags: flag::POINTER_IN, ..Input::default() });
    assert_eq!(u.core.hover, Some((3, 2)), "its row hovered");
    click(&mut u, &Input::default(), p);
    let evs = u.core.take_events();
    assert!(!evs.iter().any(|e| e.kind == Ev::Change), "nothing chosen: {evs:?}");
    assert!(u.core.dropdown().is_none(), "closed");
}

/// #3348, as deep as fillers go: a click on an option of a Choice in a filler of the Mods tab's own slot (a third mod's
/// page in it) chooses it too.
#[test]
fn a_click_on_an_option_of_a_choice_in_a_fillers_filler_chooses_it() {
    let mut u = Ui::new();
    let (k, at) = mods_tab(&mut u, plain_page(), ChoiceAt { over: 0, under: 6, nested: true });
    u.core.take_events();
    let p = u.core.dropdown_option_at(2).unwrap();
    u.tick(&at(p, 0, 0));
    assert_eq!(u.core.dropdown_cursor(), Some(2), "the cursor under the pointer");
    u.tick(&at(p, button::LEFT, 0));
    u.tick(&at(p, 0, button::LEFT));
    let evs = u.core.take_events();
    assert!(
        evs.iter().any(|e| (e.mod_serial, e.node) == k && e.kind == Ev::Change && e.payload == Payload::Number(2.0)),
        "the clicked option reaches the inner filler's Choice: {evs:?}"
    );
    assert!(!evs.iter().any(|e| e.kind == Ev::Press), "the rows under the list hear nothing: {evs:?}");
}

/// The hosted page of [`mods_tab`] as the Insert menu's: its Slot (3) in a Scroll (2) `view` high, a Pressable (4)
/// `above` high over it and one (7) 250 high under it.
fn scroll_page(above: f32, view: f32) -> Value {
    let column = json!({"flexDirection": "column", "size": {"width": "100%", "height": "100%"}});
    let tall = |h: f32| json!({"flexShrink": 0, "size": {"width": "100%", "height": h}});
    json!([["style", 1, column], ["style", 2, tall(view)], ["style", 3, tall(above)], ["style", 4, tall(250.0)],
        ["create", 1, "Box", {"style": 1}], ["create", 4, "Pressable", {"onPress": true, "style": 3}],
        ["create", 2, "Scroll", {"style": 2}], ["create", 3, "Slot", {"name": "body"}],
        ["create", 7, "Pressable", {"onPress": true, "style": 4}],
        ["insert", 2, 3, 0], ["insert", 1, 4, 0], ["insert", 1, 2, 0], ["insert", 1, 7, 0],
        ["mount", 1, "settings", null]])
}

/// The box of [`scroll_page`]'s Scroll, target px.
fn scroll_box(u: &Ui) -> [f32; 4] {
    let v = u.core.layout_of(1, 2).unwrap();
    let s = u.core.scale;
    [v[0] * s, v[1] * s, (v[0] + v[2]) * s, (v[1] + v[3]) * s]
}

/// #3348: a filler's list is drawn cut to what its slot shows (the menu's Scroll): the part of it the Scroll hides is
/// not the list's but the page's under it. Here the Scroll shows less of the Choice than a row of its list, so the list
/// is all outside it: the pointer there hovers the page's control and a click there chooses nothing.
#[test]
fn the_part_of_a_fillers_list_its_slot_hides_has_no_pointer() {
    let mut u = Ui::new();
    let (_, at) = mods_tab(&mut u, scroll_page(250.0, 40.0), ChoiceAt { over: 0, under: 0, nested: false });
    let shown = scroll_box(&u);
    let p = u.core.dropdown_option_at(0).unwrap();
    assert!(!inside(shown, p), "the option outside the Scroll: {p:?} {shown:?}");
    let under = [4, 7].into_iter().find(|id| inside(u.core.hit((1, *id)).unwrap().visible, p));
    assert!(under.is_some(), "a control of the page under it");
    u.core.take_events();
    u.tick(&at(p, 0, 0));
    assert_eq!(u.core.hover, under.map(|id| (1, id)), "the page's control hovered");
    u.tick(&at(p, button::LEFT, 0));
    u.tick(&at(p, 0, button::LEFT));
    let evs = u.core.take_events();
    assert!(!evs.iter().any(|e| e.kind == Ev::Change), "nothing chosen: {evs:?}");
    assert!(u.core.dropdown().is_none(), "closed");
}

/// #3348: the list of a filler's Choice low in the menu's Scroll turns up, inside the card and the Scroll (which it is
/// drawn cut to), rather than run down out of it over the page's control below; its options are then the pointer's.
#[test]
fn the_list_of_a_fillers_choice_low_in_its_scroll_turns_up_inside_it() {
    let mut u = Ui::new();
    let (k, at) = mods_tab(&mut u, scroll_page(0.0, 400.0), ChoiceAt { over: 5, under: 0, nested: false });
    let c = u.core.hit(k).unwrap().rect;
    let shown = scroll_box(&u);
    let s = u.core.scale;
    let (_, r, _) = u.core.dropdown().unwrap();
    assert!(r[3] <= c[1], "over its Choice: {r:?} {c:?}");
    for room in [[100.0 * s, 100.0 * s, 900.0 * s, 700.0 * s], shown] {
        assert!(r[0] >= room[0] && r[1] >= room[1] && r[2] <= room[2] && r[3] <= room[3], "inside {room:?}: {r:?}");
    }
    u.core.take_events();
    let p = u.core.dropdown_option_at(3).unwrap();
    u.tick(&at(p, 0, 0));
    u.tick(&at(p, button::LEFT, 0));
    u.tick(&at(p, 0, button::LEFT));
    let evs = u.core.take_events();
    assert!(evs.iter().any(|e| (e.mod_serial, e.node) == k && e.payload == Payload::Number(3.0)), "chosen: {evs:?}");
}

#[test]
fn tab_titles_take_their_texts_width_and_scroll_to_the_selected_one_when_they_pass_the_strip() {
    let mut f = crate::text::Fonts::new();
    let titles: Vec<Arc<str>> = ["NFC", "A much longer title", "Mods"].into_iter().map(Arc::from).collect();
    let (c, _) = paint::tab_cells(&mut f, &titles, 0, [0.0, 2000.0], 1.0, true, false, 0.0, 1.0);
    let w = |c: [f32; 2]| c[1] - c[0];
    assert!(w(c[1]) > w(c[0]) * 2.0, "as wide as its text: {c:?}");
    assert!((c[0][0] - (2000.0 - c[2][1])).abs() < 1.0, "the group centred: {c:?}");
    // (a strip narrower than them: the last selected shows whole, the first scrolled out)
    let (c, _) = paint::tab_cells(&mut f, &titles, 2, [0.0, 300.0], 1.0, true, false, 0.0, 1.0);
    assert!(c[2][0] >= 0.0 && c[2][1] <= 300.5, "the selected one in view: {c:?}");
    assert!(c[0][0] < 0.0);
}

#[test]
fn switching_tabs_moves_no_tab_title_whether_they_fit_tight_or_scroll() {
    let mut f = crate::text::Fonts::new();
    let titles: Vec<Arc<str>> =
        ["General", "Graphics", "Audio", "Controls", "Mods"].into_iter().map(Arc::from).collect();
    let (wide, _) = paint::tab_cells(&mut f, &titles, 0, [0.0, 4000.0], 1.0, true, false, 0.0, 1.0);
    let natural = wide[4][1] - wide[0][0];
    // (they fit; they fit only with less room either side; they pass the strip and scroll)
    for (case, room) in [4000.0, natural - 40.0, natural * 0.5].into_iter().enumerate() {
        let (first, mut off) = paint::tab_cells(&mut f, &titles, 0, [0.0, room], 1.0, true, false, 0.0, 1.0);
        if case == 1 {
            assert!(first[0][0] >= 0.0 && first[4][1] <= room + 0.5, "less room either side, no scroll: {first:?}");
        }
        let mut cells = first.clone();
        for sel in 1..5 {
            let (c, o) = paint::tab_cells(&mut f, &titles, sel, [0.0, room], 1.0, true, false, off, 1.0);
            let whole = cells[sel][0] >= -0.5 && cells[sel][1] <= room + 0.5;
            if whole {
                assert_eq!(c, cells, "tab {sel} was in view: nothing moves (room {room})");
            } else {
                assert!(c[sel][0] >= -0.5 && c[sel][1] <= room + 0.5, "tab {sel} brought into view: {c:?}");
            }
            (cells, off) = (c, o);
        }
        // (back to the first and on to the second: the second, whole in view, moves nothing)
        let (c, o) = paint::tab_cells(&mut f, &titles, 0, [0.0, room], 1.0, true, false, off, 1.0);
        let (d, _) = paint::tab_cells(&mut f, &titles, 1, [0.0, room], 1.0, true, false, o, 1.0);
        if c[1][0] >= -0.5 && c[1][1] <= room + 0.5 {
            assert_eq!(c, d, "room {room}");
        }
    }
}

/// A Choice with the focus, in a window: (its Choice is node 2, value 1 of 8).
fn choice(u: &mut Ui) {
    u.commit(json!([["create", 1, "Window", {"title": "W"}],
        ["style", 90, {"size": {"width": 540, "height": 60}}],
        ["create", 2, "Choice", {"style": 90, "options": ["A", "B", "C", "D", "E", "F", "G", "H"], "value": 1, "onChange": true}],
        ["insert", 1, 2, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    u.tick(&Input::default());
    u.core.set_focus(Some((1, 2)));
}

fn changes(u: &mut Ui) -> Vec<Payload> {
    u.core.take_events().into_iter().filter(|e| e.node == 2 && e.kind == Ev::Change).map(|e| e.payload).collect()
}

#[test]
fn enter_opens_a_choice_on_its_value_down_moves_and_enter_picks_with_the_focus_staying() {
    let mut u = Ui::new();
    choice(&mut u);
    u.tick(&Input { nav: navb::CONFIRM, ..Input::default() });
    assert_eq!(u.core.dropdown().map(|d| d.0), Some((1, 2)), "open");
    assert_eq!(u.core.dropdown_cursor(), Some(1), "on its value");
    assert!(u.core.output().flags & out::DROPDOWN != 0);
    assert!(changes(&mut u).is_empty(), "opening it changes nothing");
    u.tick(&Input { nav: navb::DOWN, ..Input::default() });
    u.tick(&Input { nav: navb::DOWN, ..Input::default() });
    // (Left and Right are eaten while it is open)
    u.tick(&Input { nav: navb::RIGHT, ..Input::default() });
    assert_eq!(u.core.dropdown_cursor(), Some(3));
    assert!(changes(&mut u).is_empty());
    u.tick(&Input { nav: navb::CONFIRM, ..Input::default() });
    assert_eq!(changes(&mut u), vec![Payload::Number(3.0)]);
    assert!(u.core.dropdown().is_none(), "closed");
    assert!(u.core.output().flags & out::DROPDOWN == 0);
    assert_eq!(u.core.focused().1, Some((1, 2)), "the focus on the row");
}

#[test]
fn the_cursor_stops_at_the_ends_and_the_list_eases_to_keep_it_in_view() {
    let mut u = Ui::new();
    choice(&mut u);
    u.tick(&Input { nav: navb::CONFIRM, ..Input::default() });
    u.tick(&Input { nav: navb::UP, ..Input::default() });
    u.tick(&Input { nav: navb::UP, ..Input::default() });
    assert_eq!(u.core.dropdown_cursor(), Some(0));
    for _ in 0..12 {
        u.tick(&Input { nav: navb::DOWN, dt: 0.016, ..Input::default() });
    }
    assert_eq!(u.core.dropdown_cursor(), Some(7));
    u.tick(&Input { dt: 1.0, ..Input::default() });
    assert!(u.core.dropdown_option_at(7).is_some(), "the last row in view");
    // (eight options: all of them shown at once, up to eleven; nothing scrolls)
    assert!(u.core.dropdown_option_at(0).is_some(), "the first in view too");
}

#[test]
fn back_closes_an_open_choice_unchanged_and_left_right_on_the_closed_one_step() {
    let mut u = Ui::new();
    choice(&mut u);
    u.tick(&Input { nav: navb::CONFIRM, ..Input::default() });
    u.tick(&Input { nav: navb::DOWN, ..Input::default() });
    u.tick(&Input { nav: navb::BACK, ..Input::default() });
    assert!(u.core.dropdown().is_none());
    assert!(changes(&mut u).is_empty(), "Back chooses nothing");
    assert_eq!(u.core.focused(), (Some((1, 1)), Some((1, 2))), "Back closed the dropdown, not the window");
    u.tick(&Input { nav: navb::RIGHT, ..Input::default() });
    assert_eq!(changes(&mut u), vec![Payload::Number(2.0)]);
    u.tick(&Input { nav: navb::LEFT, ..Input::default() });
    assert_eq!(changes(&mut u), vec![Payload::Number(0.0)]);
    assert!(u.core.dropdown().is_none(), "the closed row steps, it does not open");
}

#[test]
fn up_from_a_panels_first_control_reaches_the_tabs_titles_and_down_comes_back_and_the_panel_is_no_stop() {
    let mut u = Ui::new();
    tabbed(&mut u);
    u.tick(&Input::default());
    u.tick(&Input::default());
    assert_eq!(u.core.focused().1, Some((1, 10)));
    let tabs = u.core.hit((1, 2)).unwrap().rect;
    let row = u.core.hit((1, 10)).unwrap().rect;
    assert!(tabs[3] <= row[1] + 0.5, "the Tabs' hit is its strip of titles, above its panel: {tabs:?} {row:?}");
    u.tick(&Input { nav: navb::UP, ..Input::default() });
    assert_eq!(u.core.focused().1, Some((1, 2)), "Up: the titles");
    u.tick(&Input { nav: navb::DOWN, ..Input::default() });
    assert_eq!(u.core.focused().1, Some((1, 10)), "Down: the first control again");
    // (a click on the panel's ground, under the titles and beside the control, is no stop)
    let p = [row[2] + 5.0, row[1] + 5.0];
    u.tick(&Input {
        pointer: p,
        pressed: button::LEFT,
        buttons: button::LEFT,
        flags: flag::POINTER_IN,
        ..Input::default()
    });
    assert_ne!(u.core.focused().1, Some((1, 2)), "the panel never takes the focus");
}

/// The Insert menu's page shows its tab bar alone for a frame or two ("Loading…"): the titles take the focus then, and
/// hand it to the first row once the rows show.
#[test]
fn a_page_whose_tab_bar_shows_first_gives_the_focus_to_its_first_row_when_it_comes() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W"}],
        ["create", 2, "Tabs", {"titles": ["A", "B"], "onChange": true}], ["create", 3, "Box", null],
        ["insert", 1, 2, 0], ["insert", 2, 3, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    assert_eq!(u.core.focused().1, Some((1, 2)), "the titles, all it has");
    u.commit(json!([["style", 1, {"size": {"width": 200, "height": 60}}],
        ["create", 10, "Pressable", {"onPress": true, "style": 1}], ["insert", 3, 10, 0]]));
    u.tick(&Input::default());
    u.tick(&Input::default());
    assert_eq!(u.core.focused().1, Some((1, 10)), "its first row");
}

#[test]
fn a_reveal_keeps_the_next_row_in_view_too() {
    let mut u = Ui::new();
    let mut b = vec![
        json!(["create", 1, "Window", {"title": "W"}]),
        json!(["style", 1, {"size": {"height": 60}, "flexShrink": 0}]),
        json!(["style", 2, {"size": {"height": 400}}]),
        json!(["create", 2, "Scroll", {"style": 2}]),
        json!(["insert", 1, 2, 0]),
    ];
    for i in 0..12 {
        b.push(json!(["create", 10 + i, "Pressable", {"onPress": true, "style": 1}]));
        b.push(json!(["insert", 2, 10 + i, 0]));
    }
    b.push(json!(["mount", 1, "window", {"focus": true}]));
    u.commit(Value::Array(b));
    u.tick(&Input::default());
    for _ in 0..7 {
        u.tick(&Input { nav: navb::DOWN, ..Input::default() });
        u.tick(&Input { dt: 1.0, ..Input::default() });
    }
    assert_eq!(u.core.focused().1, Some((1, 17)));
    // (the row after the focused one shows whole: a reveal keeps REVEAL_MARGIN past it)
    let next = u.core.hit((1, 18)).unwrap();
    assert!(next.visible[3] - next.visible[1] >= 59.0, "the next row in view: {:?}", next.visible);
    // (at the last row the offset is the end's: nothing past it)
    for _ in 0..6 {
        u.tick(&Input { nav: navb::DOWN, ..Input::default() });
        u.tick(&Input { dt: 1.0, ..Input::default() });
    }
    assert_eq!(u.core.focused().1, Some((1, 21)));
    let last = u.core.hit((1, 21)).unwrap();
    assert!(last.visible[3] - last.visible[1] >= 59.0);
}

/// The Insert menu's host on a 1920 x 1080 target, full size or compact (`menu_layout`).
fn menu_of(compact: bool) -> Host {
    let m = crate::menu_layout::Screen { w: 1920.0, h: 1080.0, unit: 1.35, safe: 27.0, compact, bar: false };
    Host {
        rect: m.page(),
        mod_id: "test".into(),
        surface: 1,
        bar: Some(m.tabs()),
        action: Some(m.action()),
        hint_bar: m.hint_bar(),
        lift: compact,
        density: m.density(),
        ..Host::default()
    }
}

fn menu_input(compact: bool, nav: u32) -> Input {
    Input {
        flags: flag::MENU_OPEN | flag::HOSTED,
        nav,
        dt: 1.0 / 60.0,
        host: Some(menu_of(compact)),
        ..Input::default()
    }
}

/// Whether the player's asks so far leave the menu compact.
fn is_compact(u: &mut Ui) -> bool {
    u.core.output().compacts % 2 == 1
}

#[test]
fn the_compact_key_toggles_the_hosted_menu_but_not_while_typing_or_binding() {
    let mut u = Ui::new();
    u.commit(json!([["style", 1, {"flexDirection": "column"}], ["create", 1, "Box", {"style": 1}],
        ["style", 91, {"size": {"width": 540, "height": 60}}], ["create", 2, "TextInput", {"style": 91, "onChange": true}], ["create", 3, "Keybind", {"style": 91, "onChange": true}], ["insert", 1, 2, 0], ["insert", 1, 3, 0],
        ["mount", 1, "settings", null]]));
    u.tick(&Input { nav: navb::COMPACT, ..Input::default() });
    assert!(!is_compact(&mut u), "no menu: nothing");
    u.tick(&menu_input(false, 0));
    u.tick(&menu_input(false, 0));
    assert_eq!(u.core.focused().1, Some((1, 2)));
    u.tick(&menu_input(false, navb::COMPACT));
    assert!(is_compact(&mut u));
    assert_eq!(u.core.focused().1, Some((1, 2)), "the focus stays");
    u.tick(&menu_input(true, navb::COMPACT));
    assert!(!is_compact(&mut u), "and back");
    u.tick(&menu_input(false, navb::CONFIRM));
    assert_ne!(u.core.output().flags & out::TEXT, 0, "typing");
    u.tick(&menu_input(false, navb::COMPACT));
    assert!(!is_compact(&mut u), "not while a text is typed");
    assert_ne!(u.core.output().flags & out::TEXT, 0, "still typing");
    u.tick(&menu_input(false, navb::BACK));
    u.tick(&menu_input(false, navb::DOWN));
    assert_eq!(u.core.focused().1, Some((1, 3)));
    u.tick(&menu_input(false, navb::CONFIRM));
    u.tick(&menu_input(false, navb::COMPACT));
    assert!(!is_compact(&mut u), "not while a Keybind listens");
    u.tick(&menu_input(false, navb::BACK));
    u.tick(&menu_input(false, navb::COMPACT));
    assert!(is_compact(&mut u), "once it has its key");
    // (an output read twice asks once)
    assert_eq!(u.core.output().compacts, u.core.output().compacts);
}

#[test]
fn a_hosted_pages_density_scales_it_eased_with_one_layout() {
    let mut u = Ui::new();
    u.commit(json!([["style", 1, {"size": {"height": 60, "width": 400}, "flexShrink": 0}], ["create", 1, "Box", null],
        ["create", 2, "Pressable", {"style": 1, "onPress": true}], ["insert", 1, 2, 0], ["mount", 1, "settings", null]]));
    for _ in 0..3 {
        u.tick(&menu_input(false, 0));
    }
    let full = u.core.layout_of(1, 2).unwrap();
    u.tick(&menu_input(true, 0));
    let small = u.core.layout_of(1, 2).unwrap();
    assert!(
        (small[2] - full[2] * 0.625).abs() < 0.01 && (small[3] - full[3] * 0.625).abs() < 0.01,
        "{full:?} {small:?}"
    );
    let h = u.core.hit((1, 2)).unwrap().rect;
    assert!((h[2] - h[0] - 250.0).abs() < 0.5, "the pointer's and the focus's box too: {h:?}");
    // (its picture eases from the full size: frames, no more layouts)
    let (layouts, frames) = (u.core.work.layouts, u.core.work.frames);
    for _ in 0..30 {
        u.tick(&menu_input(true, 0));
    }
    assert!(u.core.work.frames > frames + 5, "it moved");
    assert_eq!(u.core.work.layouts, layouts, "laid out once");
    let frames = u.core.work.frames;
    u.tick(&menu_input(true, 0));
    assert_eq!(u.core.work.frames, frames, "and still");
    // (toggled back on its way: its picture goes on from where it shows, no jump)
    let shown = |f: &Frame| f.list.quads[0].rect[2] - f.list.quads[0].rect[0];
    u.tick(&menu_input(false, 0));
    let mut was = shown(&u.tick(&menu_input(false, 0)).unwrap());
    for _ in 0..3 {
        was = shown(&u.tick(&menu_input(false, 0)).unwrap());
    }
    let turned = shown(&u.tick(&menu_input(true, 0)).unwrap());
    assert!((turned - was).abs() < 60.0, "no jump: {was} to {turned}");
}

#[test]
fn compact_is_not_toggled_while_the_pointer_holds_a_slider() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Box", null], ["style", 1, {"size": {"width": 400, "height": 60}}],
        ["create", 2, "Slider", {"style": 1, "min": 0, "max": 10, "value": 5, "onChange": true}], ["insert", 1, 2, 0],
        ["mount", 1, "settings", null]]));
    u.tick(&menu_input(false, 0));
    u.tick(&menu_input(false, 0));
    let p = u.core.middle_of((1, 2)).unwrap();
    let held = |nav, pressed| Input {
        flags: flag::MENU_OPEN | flag::HOSTED | flag::POINTER_IN,
        pointer: p,
        pressed,
        buttons: button::LEFT,
        ..menu_input(false, nav)
    };
    u.tick(&held(0, button::LEFT));
    u.tick(&held(navb::COMPACT, 0));
    assert!(!is_compact(&mut u), "the thumb held: not now");
}

#[test]
fn a_control_that_is_its_own_row_has_no_edge_under_the_pointer() {
    for compact in [false, true] {
        let mut u = Ui::new();
        u.commit(
            json!([["style", 1, {"flexDirection": "column"}], ["style", 2, {"size": {"width": 200, "height": 60}}],
            ["create", 1, "Box", {"style": 1}],
            ["create", 2, "Pressable", {"style": 2, "onPress": true, "focusKey": "first"}],
            ["create", 3, "Pressable", {"style": 2, "onPress": true, "focusKey": "check", "focusRow": true}],
            ["insert", 1, 2, 0], ["insert", 1, 3, 0], ["mount", 1, "settings", null]]),
        );
        let tick = |u: &mut Ui, i: Input| {
            u.tick(&i);
            u.tick(&Input { nav: 0, pressed: 0, released: 0, keys: Vec::new(), ..i });
        };
        let outlined = |u: &Ui, id: u32| {
            let r = u.core.hit((1, id)).unwrap().rect;
            let painted = &u.core.roots[&(1, 1)].painted;
            painted.list.quads.iter().any(|q| q.rect == r && q.border[0] > 0.0 && q.border_color[3] > 0.0)
        };
        tick(&mut u, menu_input(compact, 0));
        let i = Input {
            flags: flag::MENU_OPEN | flag::HOSTED | flag::POINTER_IN,
            pointer: u.core.middle_of((1, 3)).unwrap(),
            ..menu_input(compact, 0)
        };
        tick(&mut u, i);
        assert!(!outlined(&u, 3), "hovered: no edge");
        tick(&mut u, menu_input(compact, navb::DOWN));
        assert!(outlined(&u, 3), "a key: the focus's edge");
    }
}

#[test]
fn a_sections_title_is_outlined_by_the_keys_and_the_pads_focus_alone() {
    for compact in [false, true] {
        let mut u = Ui::new();
        u.commit(
            json!([["style", 1, {"flexDirection": "column"}], ["style", 2, {"size": {"width": 200, "height": 60}}],
            ["create", 1, "Box", {"style": 1}],
            ["create", 2, "Pressable", {"style": 2, "onPress": true, "selected": true, "focusKey": "@section:A"}],
            ["create", 3, "Pressable", {"style": 2, "onPress": true, "focusKey": "row"}],
            ["insert", 1, 2, 0], ["insert", 1, 3, 0], ["mount", 1, "settings", null]]),
        );
        let tick = |u: &mut Ui, i: Input| {
            u.tick(&i);
            u.tick(&Input { nav: 0, pressed: 0, released: 0, keys: Vec::new(), ..i });
        };
        // (its box's edge, drawn: the quads of it with a border that shows)
        let outlined = |u: &Ui, id: u32| {
            let r = u.core.hit((1, id)).unwrap().rect;
            let painted = &u.core.roots[&(1, 1)].painted;
            painted.list.quads.iter().any(|q| q.rect == r && q.border[0] > 0.0 && q.border_color[3] > 0.0)
        };
        let at = |u: &Ui, id: u32, pressed: u32, released: u32| Input {
            flags: flag::MENU_OPEN | flag::HOSTED | flag::POINTER_IN,
            pointer: u.core.middle_of((1, id)).unwrap(),
            pressed,
            released,
            ..menu_input(compact, 0)
        };
        tick(&mut u, menu_input(compact, 0));
        assert!(!outlined(&u, 2) && outlined(&u, 3), "the focus starts on the row");
        let i = at(&u, 2, 0, 0);
        tick(&mut u, i);
        assert!(!outlined(&u, 2), "hovered: no outline");
        let i = at(&u, 3, 0, 0);
        tick(&mut u, i);
        assert!(outlined(&u, 3), "a row's is the pointer's too");
        let i = at(&u, 2, button::LEFT, 0);
        tick(&mut u, i);
        let i = at(&u, 2, 0, button::LEFT);
        tick(&mut u, i);
        assert!(!outlined(&u, 2), "clicked: no outline");
        assert_eq!(u.core.focused().1, Some((1, 2)), "its row was the focus's: the keys go on from the title");
        tick(&mut u, menu_input(compact, navb::UP));
        assert!(outlined(&u, 2), "a key: the focus's");
        let i = at(&u, 3, 0, 0);
        tick(&mut u, i);
        assert!(!outlined(&u, 2), "the mouse takes over: gone");
        let pad = Input { flags: flag::MENU_OPEN | flag::HOSTED | flag::PAD, ..menu_input(compact, navb::UP) };
        tick(&mut u, pad);
        assert!(outlined(&u, 2), "the pad: the focus's");
    }
}

#[test]
fn what_is_not_shown_costs_nothing_and_a_page_keeps_its_place() {
    let mut u = Ui::new();
    let mut ops = vec![
        json!(["style", 1, {"size": {"width": 400, "height": 200}}]),
        json!(["style", 2, {"display": "none"}]),
        json!(["style", 3, {"size": {"width": 200, "height": 60}, "flexShrink": 0}]),
        json!(["create", 1, "Box", null]),
        json!(["mount", 1, "settings", null]),
    ];
    for (page, first) in [("a", 10u32), ("b", 30u32)] {
        ops.push(json!(["create", first, "Scroll", {"style": if page == "a" { json!([1]) } else { json!([1, 2]) }, "page": page}]));
        ops.push(json!(["insert", 1, first, 0]));
        for n in 1..=8 {
            let id = first + n;
            ops.push(
                json!(["create", id, "Pressable", {"style": 3, "onPress": true, "focusKey": format!("{page}{n}")}]),
            );
            ops.push(json!(["insert", first, id, 0]));
        }
    }
    u.commit(json!(ops));
    let settle = |u: &mut Ui| {
        for _ in 0..90 {
            u.tick(&menu_input(false, 0));
        }
    };
    settle(&mut u);
    assert!(u.core.layout_of(1, 31).is_none(), "the page not shown: not laid out");
    assert_eq!(u.core.focused().1, Some((1, 11)));
    for _ in 0..5 {
        u.tick(&menu_input(false, navb::DOWN));
    }
    settle(&mut u);
    let off = u.core.scroll_of((1, 10)).0;
    assert!(off > 10.0, "scrolled: {off}");
    u.commit(json!([["set", 10, {"style": [1, 2]}], ["set", 30, {"style": [1]}]]));
    u.tick(&menu_input(false, 0));
    assert_eq!(u.core.focused().1, Some((1, 31)), "the other page's first");
    assert!(u.core.layout_of(1, 11).is_none());
    u.commit(json!([["set", 30, {"style": [1, 2]}], ["set", 10, {"style": [1]}]]));
    u.tick(&menu_input(false, 0));
    assert_eq!(u.core.focused().1, Some((1, 16)), "come back to: its control");
    assert!((u.core.scroll_of((1, 10)).0 - off).abs() < 0.01, "and its scroll, from the first frame");
    // (a Scroll made anew for the page: its place by its name)
    u.commit(json!([["remove", 10], ["create", 50, "Scroll", {"style": [1], "page": "a"}], ["insert", 1, 50, 0]]));
    for n in 1..=8 {
        u.commit(json!([["create", 50 + n, "Pressable", {"style": 3, "onPress": true, "focusKey": format!("a{n}")}],
            ["insert", 50, 50 + n, 0]]));
    }
    u.tick(&menu_input(false, 0));
    assert!((u.core.scroll_of((1, 50)).0 - off).abs() < 0.01, "{:?}", u.core.scroll_of((1, 50)));
    assert_eq!(u.core.focused().1, Some((1, 56)));
}

#[test]
fn a_windows_density_scales_its_box_and_its_controls() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W", "width": 600, "x": 100, "y": 100, "density": 0.5}],
        ["create", 2, "Pressable", {"onPress": true}], ["insert", 1, 2, 0], ["mount", 1, "window", null]]));
    u.tick(&Input::default());
    let w = u.core.windows();
    assert_eq!(w[0]["width"].as_f64(), Some(300.0), "{w}");
    assert_eq!(w[0]["x"].as_f64(), Some(100.0), "where it was put");
    let h = u.core.hit((1, 2)).unwrap().rect;
    assert!(h[0] >= 100.0 && h[2] <= 400.0, "inside it: {h:?}");
}

#[test]
fn an_inert_boxs_controls_take_no_focus_and_no_pointer() {
    let mut u = Ui::new();
    u.commit(json!([["style", 1, {"size": {"width": 200, "height": 60}}], ["create", 1, "Window", {"title": "W"}],
        ["create", 2, "Pressable", {"style": 1, "onPress": true}], ["create", 3, "Box", {"inert": true}],
        ["create", 4, "Pressable", {"style": 1, "onPress": true}],
        ["create", 5, "Pressable", {"style": 1, "onPress": true}], ["insert", 1, 2, 0], ["insert", 1, 3, 0], ["insert", 3, 4, 0],
        ["insert", 1, 5, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    assert!(u.core.hit((1, 4)).is_none(), "no place to hit");
    u.tick(&Input { nav: navb::DOWN, ..Input::default() });
    assert_eq!(u.core.focused().1, Some((1, 5)), "walked past");
    u.commit(json!([["set", 3, {"inert": null}]]));
    u.tick(&Input::default());
    assert!(u.core.hit((1, 4)).is_some());
}

#[test]
fn a_pages_focus_starts_at_its_first_row_not_its_sections_title() {
    let mut u = Ui::new();
    u.commit(json!([["style", 1, {"flexDirection": "column"}], ["style", 2, {"size": {"width": 200, "height": 60}}],
        ["create", 1, "Box", {"style": 1}],
        ["create", 2, "Pressable", {"style": 2, "onPress": true, "focusKey": "@section:A"}],
        ["create", 3, "Pressable", {"style": 2, "onPress": true}], ["insert", 1, 2, 0], ["insert", 1, 3, 0], ["mount", 1, "settings", null]]));
    u.tick(&menu_input(false, 0));
    u.tick(&menu_input(false, 0));
    assert_eq!(u.core.focused().1, Some((1, 3)));
    u.tick(&menu_input(false, navb::UP));
    assert_eq!(u.core.focused().1, Some((1, 2)), "Up reaches the title");
}

#[test]
fn a_pages_focus_starts_at_its_first_row_not_a_search_over_it() {
    let mut u = Ui::new();
    u.commit(json!([["style", 1, {"flexDirection": "column"}], ["style", 2, {"size": {"width": 200, "height": 60}}],
        ["create", 1, "Box", {"style": 1}],
        ["create", 2, "TextInput", {"style": 2, "value": "", "focusKey": "@search"}],
        ["create", 3, "Pressable", {"style": 2, "onPress": true}], ["insert", 1, 2, 0], ["insert", 1, 3, 0], ["mount", 1, "settings", null]]));
    u.tick(&menu_input(false, 0));
    u.tick(&menu_input(false, 0));
    assert_eq!(u.core.focused().1, Some((1, 3)));
    u.tick(&menu_input(false, navb::UP));
    assert_eq!(u.core.focused().1, Some((1, 2)), "Up reaches the search");
}

#[test]
fn down_from_a_tab_bar_passes_a_search_over_the_rows_and_up_reaches_it() {
    let mut u = Ui::new();
    u.commit(json!([["style", 1, {"flexDirection": "column"}], ["style", 2, {"size": {"width": 200, "height": 60}}],
        ["create", 1, "Box", {"style": 1}], ["create", 2, "Tabs", {"titles": ["A", "B"], "selected": 0}],
        ["create", 5, "Box", {"style": 1}], ["create", 3, "TextInput", {"style": 2, "value": "", "focusKey": "@search"}],
        ["create", 4, "Pressable", {"style": 2, "onPress": true}], ["insert", 1, 2, 0], ["insert", 2, 5, 0],
        ["insert", 5, 3, 0], ["insert", 5, 4, 0], ["mount", 1, "settings", null]]));
    u.tick(&menu_input(false, 0));
    u.tick(&menu_input(false, 0));
    assert_eq!(u.core.focused().1, Some((1, 4)), "the first row");
    u.tick(&menu_input(false, navb::UP));
    assert_eq!(u.core.focused().1, Some((1, 3)), "Up: the search");
    u.tick(&menu_input(false, navb::UP));
    assert_eq!(u.core.focused().1, Some((1, 2)), "Up again: the tab bar");
    u.tick(&menu_input(false, navb::DOWN));
    assert_eq!(u.core.focused().1, Some((1, 4)), "Down: the first row, the search passed");
}

#[test]
fn a_search_drawn_before_the_rows_does_not_take_the_pages_first_focus() {
    // (the Insert menu's first paint: the search and the tab bar, its rows read a frame later)
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Box", null], ["create", 2, "TextInput", {"value": "", "focusKey": "@search"}],
        ["create", 3, "Tabs", {"titles": ["A", "B"], "selected": 0}], ["insert", 1, 2, 0], ["insert", 1, 3, 0],
        ["mount", 1, "settings", null]]));
    u.tick(&menu_input(false, 0));
    u.tick(&menu_input(false, 0));
    assert_ne!(u.core.focused().1, Some((1, 2)), "not the search");
    u.commit(json!([["create", 4, "Pressable", {"onPress": true}], ["insert", 3, 4, 0]]));
    u.tick(&menu_input(false, 0));
    u.tick(&menu_input(false, 0));
    assert_eq!(u.core.focused().1, Some((1, 4)), "the first row, once drawn");
}

#[test]
fn a_header_tabs_button_is_lower_than_the_bar_and_as_the_launchers() {
    let theme = crate::style::Theme::default();
    for (bar, s) in [(76.0, 1.0), (57.0, 0.625), (50.0, 0.667), (102.0, 1.333)] {
        let b = crate::paint::tab_button(&theme, [100.0, 220.0], [0.0, bar], s);
        assert!(b[3] - b[1] < bar && b[1] > 0.0 && b[3] < bar, "in {bar}: {b:?}");
        assert!(b[0] > 100.0 && b[2] < 220.0, "a gap between two");
    }
    let b = crate::paint::tab_button(&theme, [0.0, 100.0], [0.0, 94.5], 1.0);
    assert_eq!(b[3] - b[1], 57.0, "42 of the launcher's px in its 70 high header");
}

#[test]
fn a_cards_tokens_are_the_launchers_black_at_90_and_70_percent() {
    let u = Ui::new();
    let is = |t: &str, hex: &str| assert_eq!(u.core.color(t), u.core.color(hex), "{t}");
    is("$card", "#0d0a08e6");
    is("$cardCompact", "#0d0a08b3");
    for n in 0..3 {
        let t = crate::style::Theme::by_number(n, 1);
        let a = |k| t.color(crate::style::Color::Token(k))[3];
        assert!((a(crate::style::ColorToken::Card) - 0.9).abs() < 0.005, "theme {n}");
        assert!((a(crate::style::ColorToken::CardCompact) - 0.7).abs() < 0.005, "theme {n}");
    }
}

#[test]
fn a_shadow_is_cut_out_under_its_box() {
    let mut u = Ui::new();
    u.commit(json!([["style", 1, {"size": {"width": 300, "height": 200}, "background": "$card",
        "boxShadow": {"x": 0, "y": 6, "blur": 24, "color": "#000000"}}], ["create", 1, "Box", {"style": 1}],
        ["mount", 1, "hud", {"region": "center"}]]));
    let f = u.tick(&Input::default()).unwrap();
    let q = f.list.quads.iter().find(|q| q.kind == crate::draw::quad::SHADOW).expect("its shadow");
    let b = f.list.quads.iter().find(|q| q.kind == crate::draw::quad::SHAPE).expect("its fill");
    assert_eq!(q.uv, b.rect, "none of it under the box");
    // (on the screen: the card's own opacity in its middle and near its edge, the shadow as before outside it)
    let at = |f: &Frame, x: f32, y: f32| {
        let p = crate::reference::render(f, &crate::reference::Textures::default());
        p.px[(y as usize) * p.width as usize + x as usize]
    };
    let [x0, y0, x1, y1] = b.rect;
    for (x, y) in [((x0 + x1) * 0.5, (y0 + y1) * 0.5), (x0 + 4.0, (y0 + y1) * 0.5), ((x0 + x1) * 0.5, y1 - 4.0)] {
        let a = at(&f, x, y)[3];
        assert!((a - 0.9).abs() < 0.005, "90% at {x},{y}: {a}");
    }
    let mut whole = f.clone();
    whole.list.quads.iter_mut().filter(|q| q.kind == crate::draw::quad::SHADOW).for_each(|q| q.uv = [0.0; 4]);
    for (x, y) in [(x0 - 2.0, y0 + 50.0), (x1 + 8.0, y1 + 5.0), ((x0 + x1) * 0.5, y1 + 12.0), (x0 + 20.0, y0 - 6.0)] {
        assert_eq!(at(&f, x, y), at(&whole, x, y), "the same outside, at {x},{y}");
    }
    u.commit(json!([["style", 2, {"size": {"width": 300, "height": 200}, "background": "$cardCompact",
        "boxShadow": {"x": 0, "y": 6, "blur": 24, "color": "#000000"}}], ["set", 1, {"style": 2}]]));
    let f = u.tick(&Input::default()).unwrap();
    let a = at(&f, (x0 + x1) * 0.5, (y0 + y1) * 0.5)[3];
    assert!((a - 0.7).abs() < 0.005, "70% compact: {a}");
}

/// The host's input as the renderer sends it (vk_ui.cpp: a pad's D-pad as nav bits with MKW_UI_IN_PAD, a key as its VK
/// in `keys` and nav bits): the output's mode, which the Insert menu's controller bar follows (out::POINTER clear: the
/// keys' or the pad's hints; out::PAD: the pad's).
#[test]
fn the_output_says_the_last_inputs_mode_keys_pad_or_pointer() {
    let mut u = Ui::new();
    window(&mut u);
    u.tick(&Input::default());
    assert_eq!(u.core.output().flags & out::POINTER, 0, "the keys' mode at the start (a key opened it)");
    u.tick(&Input { pointer: [300.0, 300.0], flags: flag::POINTER_IN, ..Input::default() });
    assert_ne!(u.core.output().flags & out::POINTER, 0, "the pointer moved");
    // (a key the renderer took from the window: its VK, Down as a nav bit)
    u.tick(&Input { pointer: [300.0, 300.0], keys: vec![0x28], nav: navb::DOWN, ..Input::default() });
    let f = u.core.output().flags;
    assert_eq!(f & out::POINTER, 0, "a key: the keys' mode");
    assert_eq!(f & out::PAD, 0, "not the pad's");
    u.tick(&Input { pointer: [400.0, 300.0], flags: flag::POINTER_IN, ..Input::default() });
    // (the pad's D-pad: nav bits, MKW_UI_IN_PAD)
    u.tick(&Input { pointer: [400.0, 300.0], nav: navb::UP, flags: flag::PAD, ..Input::default() });
    let f = u.core.output().flags;
    assert_eq!(f & out::POINTER, 0, "the pad: no pointer");
    assert_ne!(f & out::PAD, 0, "the pad's mode");
    // (a key that is no move (a letter): still the keys')
    u.tick(&Input { pointer: [500.0, 300.0], flags: flag::POINTER_IN, ..Input::default() });
    u.tick(&Input { pointer: [500.0, 300.0], keys: vec![u16::from(b'Q')], ..Input::default() });
    assert_eq!(u.core.output().flags & out::POINTER, 0);
}

/// A drift moves a node by the present clock alone: the same time reached by presents of any length (30, 60 or 144 a
/// second, or one long one) gives the same move, and a new `since` takes it over at once; `repeat` starts it again.
#[test]
#[allow(clippy::cast_possible_truncation)]
fn a_drift_moves_by_the_present_clock_whatever_the_frame_rate() {
    let at = |dts: &[f32]| {
        let mut u = Ui::new();
        u.commit(json!([["style", 1, {"size": {"width": 10, "height": 10}, "background": "#ffffff",
                "drift": {"x": -100, "y": 50, "since": 1000}}],
            ["create", 1, "Box", {"style": 1}], ["mount", 1, "hud", null]]));
        let mut now = 1_000_000_000_i64;
        u.tick(&Input { now_ns: now, dt: 0.0, ..Input::default() });
        for &dt in dts {
            now += (f64::from(dt) * 1e9) as i64;
            u.tick(&Input { now_ns: now, dt, ..Input::default() });
        }
        let l = u.core.look_of(1, 1).unwrap();
        (l["translate"][0].as_f64().unwrap(), l["translate"][1].as_f64().unwrap())
    };
    let thirty = at(&[1.0 / 30.0; 30]);
    let sixty = at(&[1.0 / 60.0; 60]);
    let fast = at(&[1.0 / 144.0; 144]);
    let once = at(&[1.0]);
    for (x, y) in [thirty, sixty, fast, once] {
        assert!((x + 100.0).abs() < 0.5 && (y - 50.0).abs() < 0.5, "a second's move: ({x}, {y})");
    }
    // (taken over: a new since moves it from there; repeat starts it again each period)
    let mut u = Ui::new();
    u.commit(json!([["style", 1, {"size": {"width": 10, "height": 10}, "drift": {"x": 10, "since": 0,
            "repeat": {"every": 500}}}],
        ["create", 1, "Box", {"style": 1}], ["mount", 1, "hud", null]]));
    u.tick(&Input { now_ns: 1_250_000_000, dt: 0.0, ..Input::default() });
    let x = u.core.look_of(1, 1).unwrap()["translate"][0].as_f64().unwrap();
    assert!((x - 2.5).abs() < 0.01, "1250 ms modulo 500, at 10 px a second: {x}");
    u.commit(json!([["style", 2, {"size": {"width": 10, "height": 10}, "drift": {"x": 10, "since": 1250}}],
        ["set", 1, {"style": 2}]]));
    u.tick(&Input { now_ns: 1_350_000_000, dt: 0.1, ..Input::default() });
    let x = u.core.look_of(1, 1).unwrap()["translate"][0].as_f64().unwrap();
    assert!((x - 1.0).abs() < 0.01, "from the new since: {x}");
    assert!(u.core.output().flags & out::ANIMATING != 0, "drifting: animating, painted again each present");
}

/// The cursor's shape is what a click under the pointer would do, a node's own `cursor` over its kind's; the arrow
/// with the keys, with the pointer away and over nothing.
#[test]
fn the_cursor_shows_what_a_click_under_the_pointer_does() {
    use crate::input::cursor as c;
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W"}],
        ["style", 1, {"size": {"width": 300, "height": 60}, "flexShrink": 0}],
        ["create", 2, "Pressable", {"onPress": true, "style": 1}],
        ["create", 3, "TextInput", {"value": "x", "onChange": true, "style": 1}],
        ["create", 4, "Slider", {"min": 0, "max": 10, "step": 1, "value": 5, "onChange": true, "style": 1}],
        ["create", 5, "Pressable", {"onPress": true, "disabled": true, "style": 1}],
        ["create", 6, "Canvas", {"style": 1}],
        ["create", 7, "Canvas", {"style": 1, "cursor": "crosshair"}],
        ["create", 8, "Pressable", {"onPress": true, "style": 1, "cursor": "not-allowed"}],
        ["create", 9, "Compare", {"value": 0.5, "style": 1}],
        ["insert", 1, 2, 0], ["insert", 1, 3, 0], ["insert", 1, 4, 0], ["insert", 1, 5, 0], ["insert", 1, 6, 0],
        ["insert", 1, 7, 0], ["insert", 1, 8, 0], ["insert", 1, 9, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    let mid = |u: &Ui, id: u32| {
        let r = u.core.hit((1, id)).unwrap().visible;
        [(r[0] + r[2]) * 0.5, (r[1] + r[3]) * 0.5]
    };
    let over = |u: &mut Ui, p: [f32; 2]| {
        u.tick(&Input { pointer: p, flags: flag::POINTER_IN, ..Input::default() });
        u.core.output().cursor
    };
    for (id, want) in [
        (2, c::POINTER),
        (3, c::TEXT),
        (4, c::POINTER),
        (5, c::DEFAULT),
        (6, c::DEFAULT),
        (7, c::CROSSHAIR),
        (8, c::NOT_ALLOWED),
        (9, c::EW_RESIZE),
    ] {
        let p = mid(&u, id);
        assert_eq!(over(&mut u, p), want, "over {id}");
        assert_eq!(u.core.output().c().cursor, want, "its C view");
    }
    // (a Window's own: the close box a hand, the title bar the arrow; outside every window the arrow)
    let w = u.core.window_frame((1, 1)).unwrap();
    assert_eq!(over(&mut u, [w[2] - 4.0, w[1] + 4.0]), c::POINTER, "the close box");
    assert_eq!(over(&mut u, [w[0] + 40.0, w[1] + 4.0]), c::DEFAULT, "the title bar");
    assert_eq!(over(&mut u, [w[2] + 200.0, w[3] + 200.0]), c::DEFAULT, "outside");
    // (the pointer gone, and the keys' mode, give the arrow back over a button)
    let p = mid(&u, 2);
    assert_eq!(over(&mut u, p), c::POINTER);
    u.tick(&Input { pointer: p, ..Input::default() });
    assert_eq!(u.core.output().cursor, c::DEFAULT, "the pointer left the window");
    assert_eq!(over(&mut u, [p[0] + 10.0, p[1]]), c::POINTER);
    u.tick(&Input { pointer: [p[0] + 10.0, p[1]], flags: flag::POINTER_IN, nav: navb::DOWN, ..Input::default() });
    assert_eq!(u.core.output().cursor, c::DEFAULT, "the keys' mode");
    // (a Slider's thumb dragged: left and right, wherever the pointer goes)
    let s = mid(&u, 4);
    let press =
        Input { pointer: s, pressed: button::LEFT, buttons: button::LEFT, flags: flag::POINTER_IN, ..Input::default() };
    u.tick(&press);
    let away = [s[0], s[1] + 400.0];
    u.tick(&Input { pointer: away, buttons: button::LEFT, flags: flag::POINTER_IN, ..Input::default() });
    assert_eq!(u.core.output().cursor, c::EW_RESIZE, "dragging the slider");
    u.tick(&Input { pointer: away, released: button::LEFT, flags: flag::POINTER_IN, ..Input::default() });
    assert_ne!(u.core.output().cursor, c::EW_RESIZE, "let go");
    // (a row's name beside a checkbox: a click there presses it, so a hand)
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W"}],
        ["style", 1, {"flexDirection": "row", "size": {"width": 500}}],
        ["style", 2, {"size": {"width": 200, "height": 40}}], ["style", 3, {"size": {"width": 40, "height": 40}}],
        ["create", 2, "Box", {"style": 1}], ["create", 3, "Text", {"style": 2}], ["text", 3, "Fullscreen"],
        ["create", 4, "Pressable", {"onPress": true, "style": 3}],
        ["insert", 2, 3, 0], ["insert", 2, 4, 0], ["insert", 1, 2, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    let r = u.core.hit((1, 4)).unwrap().visible;
    assert_eq!(over(&mut u, [r[0] - 100.0, (r[1] + r[3]) * 0.5]), c::POINTER, "its row's name");
}

/// A drift with no `since` starts where the node first drifts, and keeps that start while it drifts on.
#[test]
fn a_drift_with_no_since_starts_when_the_node_first_drifts() {
    let d = crate::anim::drift(&serde_json::json!({"x": 10}), "drift").unwrap();
    let first = d.settle(None, 5000.0);
    assert!((first.since - 5000.0).abs() < 1e-9);
    assert!((d.settle(Some(first), 9000.0).since - 5000.0).abs() < 1e-9);
}

/// B13: a Keybind listening says so to the host (which then sends the modifiers too), takes Shift, Caps Lock and a mouse
/// button pressed after it began as its key, and Delete clears it.
#[test]
fn a_listening_keybind_takes_modifiers_and_mouse_buttons_and_delete_clears_it() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W"}], ["style", 91, {"size": {"width": 540, "height": 60}}], ["create", 2, "Keybind", {"style": 91, "onChange": true}],
        ["insert", 1, 2, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    let listen = |u: &mut Ui| {
        u.tick(&Input { nav: navb::CONFIRM, ..Input::default() });
        assert_ne!(u.core.output().flags & out::LISTENS, 0, "listening, said to the host");
    };
    let changes = |u: &mut Ui| -> Vec<Payload> {
        u.core.take_events().into_iter().filter(|e| e.node == 2 && e.kind == Ev::Change).map(|e| e.payload).collect()
    };
    for (code, name) in [(0x10u16, "Shift"), (0x14, "CapsLock"), (0xA2, "LCtrl")] {
        listen(&mut u);
        u.tick(&Input { keys: vec![code], ..Input::default() });
        assert_eq!(changes(&mut u), [Payload::Text(name.into())]);
        assert_eq!(u.core.output().flags & out::LISTENS, 0, "it has its key");
    }
    listen(&mut u);
    u.tick(&Input { pressed: button::RIGHT, buttons: button::RIGHT, ..Input::default() });
    assert_eq!(changes(&mut u), [Payload::Text("MouseRight".into())]);
    listen(&mut u);
    u.tick(&Input { keys: vec![vk::DELETE], ..Input::default() });
    assert_eq!(changes(&mut u), [Payload::Text(String::new())], "Delete clears it");
}

/// #3226: a Keybind listening takes the mouse's side buttons as Mouse4 and Mouse5, as it takes the other buttons; a side
/// button pressed while no Keybind listens presses nothing (only the left button clicks).
#[test]
fn a_listening_keybind_takes_the_mouse_side_buttons() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W"}], ["style", 91, {"size": {"width": 540, "height": 60}}], ["create", 2, "Keybind", {"style": 91, "onChange": true}],
        ["insert", 1, 2, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    let events = |u: &mut Ui| -> Vec<(Ev, Payload)> {
        u.core.take_events().into_iter().filter(|e| e.node == 2).map(|e| (e.kind, e.payload)).collect()
    };
    for (bit, name) in [(button::X1, "Mouse4"), (button::X2, "Mouse5")] {
        u.tick(&Input { nav: navb::CONFIRM, ..Input::default() });
        assert_ne!(u.core.output().flags & out::LISTENS, 0, "listening");
        events(&mut u);
        u.tick(&Input { pressed: bit, buttons: bit, ..Input::default() });
        assert_eq!(events(&mut u), [(Ev::Change, Payload::Text(name.into()))], "{name}");
        assert_eq!(u.core.output().flags & out::LISTENS, 0, "{name}: it has its key");
        u.tick(&Input { released: bit, ..Input::default() });
    }
    // (not listening: the side button over the Keybind neither starts it listening nor changes it)
    let r = u.core.hit((1, 2)).unwrap().rect;
    let p = [(r[0] + r[2]) * 0.5, (r[1] + r[3]) * 0.5];
    for bit in [button::X1, button::X2] {
        u.tick(&Input { pointer: p, pressed: bit, buttons: bit, flags: flag::POINTER_IN, ..Input::default() });
        u.tick(&Input { pointer: p, released: bit, flags: flag::POINTER_IN, ..Input::default() });
        assert_eq!(u.core.output().flags & out::LISTENS, 0, "a side button is no click");
        assert!(events(&mut u).iter().all(|(k, _)| *k != Ev::Change && *k != Ev::Press));
    }
}

#[test]
fn each_button_prompt_is_as_wide_as_the_cap_it_shows_for_the_keys_and_the_pads_glyphs() {
    // (the menu's hint bar's caps: 16 px bold, 30 px high, at least square, 6 px either side)
    let mut u = Ui::new();
    u.commit(json!([["style", 1, {"flexDirection": "row", "alignItems": "center", "gap": 8}],
        ["style", 2, {"fontSize": 16, "fontWeight": "bold", "background": "$sand", "size": {"height": 30},
            "minSize": {"width": 30}, "padding": {"left": 6, "right": 6}, "flexShrink": 0}],
        ["create", 1, "Box", {"style": 1}],
        ["create", 2, "ButtonPrompt", {"style": 2, "action": "compact"}],
        ["create", 3, "ButtonPrompt", {"style": 2, "action": "confirm"}],
        ["create", 4, "ButtonPrompt", {"style": 2, "action": "compact", "keyName": "Right Ctrl"}],
        ["create", 5, "ButtonPrompt", {"style": 2, "action": "tabs"}],
        ["insert", 1, 2, 0], ["insert", 1, 3, 0], ["insert", 1, 4, 0], ["insert", 1, 5, 0],
        ["mount", 1, "hud", null]]));
    let w = |u: &Ui, id: u32| u.core.layout_of(1, id).unwrap()[2];
    u.tick(&Input::default());
    // (the keyboard's: "Right Shift" wider than "Enter", "Right Ctrl" a little less wide)
    let (shift, enter, ctrl) = (w(&u, 2), w(&u, 3), w(&u, 4));
    assert!(shift > enter + 16.0 && shift > ctrl && ctrl > enter, "{shift} {enter} {ctrl}");
    assert!(shift < 130.0, "Right Shift's cap holds its text and little more: {shift}");
    for glyphs in [1, 2] {
        u.tick(&Input { glyphs, ..Input::default() });
        // (the pad's: Y (or the triangle) and A (or the cross) square caps, whatever key the keyboard's names)
        for id in [2, 3, 4] {
            // (square, or a pixel or two over for a wide letter)
            assert!((30.0..=33.0).contains(&w(&u, id)), "glyphs {glyphs}: node {id} is {} wide, not a cap", w(&u, id));
        }
        assert!(w(&u, 5) > 30.0 && w(&u, 5) < 70.0, "LB RB: {}", w(&u, 5));
    }
    // (back to the keyboard's: as wide as before)
    u.tick(&Input::default());
    assert_eq!(w(&u, 2), shift);
}

#[test]
fn a_page_opened_by_a_key_or_a_button_shows_its_focus_though_the_pointer_jumped_as_it_opened() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Box", null], ["create", 2, "Pressable", {"onPress": true}],
        ["insert", 1, 2, 0], ["mount", 1, "settings", null]]));
    let host = Some(Host {
        rect: [100.0, 100.0, 900.0, 700.0],
        mod_id: "test".into(),
        surface: 1,
        bar: None,
        fallback: None,
        unhosted: None,
        hint_bar: 0.0,
        lift: false,
        action: None,
        density: 1.0,
    });
    let menu = |pointer| Input {
        flags: flag::MENU_OPEN | flag::HOSTED | flag::POINTER_IN,
        pointer,
        host: host.clone(),
        ..Input::default()
    };
    // (in play, the pointer where the game left it; the menu opens by the pad's Home and the host shows the pointer
    //  elsewhere (moved into the menu's column, or back from hiding): no move of the player's)
    u.tick(&Input { flags: flag::POINTER_IN, pointer: [40.0, 30.0], ..Input::default() });
    u.tick(&menu([960.0, 540.0]));
    assert!(!u.core.pointer_mode(), "opened by a key or a button: the keys' look, its focus ring");
    u.tick(&menu([960.0, 540.0]));
    assert_eq!(u.core.focused(), (Some((1, 1)), Some((1, 2))));
    assert!(!u.core.pointer_mode(), "the focused control shows its focus from the first present");
    // (a move of the player's after: the pointer's look, as before)
    u.tick(&menu([1000.0, 600.0]));
    assert!(u.core.pointer_mode());
}

/// The window's key as the host has it (`PopoutAsk::key`, `Popout::key`).
const POPPED: u64 = 1 << 32 | 1;

fn middle(r: [f32; 4]) -> [f32; 2] {
    [(r[0] + r[2]) * 0.5, (r[1] + r[3]) * 0.5]
}

fn pop_box_pressed(u: &mut Ui, base: &Input) {
    let p = middle(u.core.pop_box((1, 1)).expect("its pop-out box"));
    click(u, base, p);
}

fn click(u: &mut Ui, base: &Input, p: [f32; 2]) {
    let at = Input { pointer: p, flags: base.flags | flag::POINTER_IN, ..base.clone() };
    u.tick(&Input { pressed: button::LEFT, buttons: button::LEFT, ..at.clone() });
    u.tick(&Input { released: button::LEFT, ..at });
}

#[test]
fn a_window_has_a_pop_out_box_only_where_its_host_can_pop_windows_out() {
    let mut u = Ui::new();
    window(&mut u);
    u.tick(&Input::default());
    assert_eq!(u.core.pop_box((1, 1)), None, "no host that can: no box");
    let f = u.core.window_frame((1, 1)).unwrap();
    let b = [f[2] - 2.0 * TITLE_BAR * u.core.scale, f[1] + 4.0];
    click(&mut u, &Input::default(), b);
    assert!(u.core.output().popouts.is_empty(), "the title bar there moves nothing out");
    let can = Input { flags: flag::POPOUTS, ..Input::default() };
    let painted = u.core.work.paints;
    u.tick(&can);
    assert!(u.core.work.paints > painted, "its title bar painted again, with the box");
    let pb = u.core.pop_box((1, 1)).expect("its box, left of the close box");
    assert!(pb[2] <= f[2] - TITLE_BAR * u.core.scale + 0.01 && pb[0] >= f[0]);
    // (a fullscreen window has none)
    u.commit(json!([["set", 1, {"title": "W", "onClose": true, "fullscreen": true}]]));
    u.tick(&can);
    assert_eq!(u.core.pop_box((1, 1)), None);
}

#[test]
fn a_window_popped_out_is_its_hosts_system_window_with_its_own_pointer_keys_and_pixels() {
    let mut u = Ui::new();
    window(&mut u);
    let can = Input { flags: flag::POPOUTS, ..Input::default() };
    u.tick(&can);
    let was = u.core.window_frame((1, 1)).unwrap();
    let control = u.core.hit((1, 3)).unwrap().rect;
    // (its box pressed: asked of the host, its size and title bar in its own virtual px)
    pop_box_pressed(&mut u, &can);
    let asks = u.core.output().popouts;
    assert_eq!(asks.len(), 1, "{asks:?}");
    let a = &asks[0];
    assert_eq!(a.key, POPPED);
    assert_eq!(&*a.title, "Test: W");
    let s = u.core.scale;
    assert!((a.size[0] * s - (was[2] - was[0])).abs() < 0.5 && (a.size[1] * s - (was[3] - was[1])).abs() < 0.5);
    assert_eq!(a.drag[1], 0.0);
    assert!((a.drag[3] - TITLE_BAR).abs() < 0.01 && a.drag[2] < a.size[0]);
    // (still in the game's picture until the host shows it)
    assert_eq!(u.core.window_frame((1, 1)), Some(was));
    // (the host shows it at twice the pixels: its top-left at 0, 0 of its own, its group the popped-out kind)
    let shown = Input { popouts: vec![Popout { key: POPPED, scale: 2.0 * s, close: false }], ..can.clone() };
    let fr = u.tick(&shown).expect("a frame with it popped out");
    let g = fr.roots.iter().find(|g| g.key == POPPED).unwrap();
    assert_eq!(g.kind, root::POPOUT);
    let now = u.core.window_frame((1, 1)).unwrap();
    assert_eq!([now[0], now[1]], [0.0, 0.0]);
    assert!(((now[2] - now[0]) - 2.0 * (was[2] - was[0])).abs() < 1.0, "{now:?} {was:?}");
    assert_eq!(g.rect, now);
    assert_eq!(u.core.output().popouts[0].size, a.size, "the same size asked, in its own virtual px");
    // (the game picture's pointer never reaches it; the pointer in its system window does, in its pixels)
    let inner = u.core.hit((1, 3)).unwrap().rect;
    assert!(((inner[2] - inner[0]) - 2.0 * (control[2] - control[0])).abs() < 1.0);
    u.core.take_events();
    click(&mut u, &shown, middle(inner));
    assert!(!u.core.take_events().iter().any(|e| e.node == 3 && e.kind == Ev::Press), "the game's pointer");
    let inside = Input { pointer_in: POPPED, ..shown.clone() };
    click(&mut u, &inside, middle(inner));
    assert!(u.core.take_events().iter().any(|e| e.node == 3 && e.kind == Ev::Press), "its own pointer");
    // (its title bar is its host's to move it by: the UI moves nothing)
    let bar = [now[0] + 40.0, now[1] + 4.0];
    u.tick(&Input { pointer: bar, pressed: button::LEFT, buttons: button::LEFT, ..inside.clone() });
    u.tick(&Input { pointer: [bar[0] + 300.0, bar[1] + 200.0], buttons: button::LEFT, ..inside.clone() });
    u.tick(&Input { pointer: [bar[0] + 300.0, bar[1] + 200.0], released: button::LEFT, ..inside.clone() });
    assert_eq!(u.core.window_frame((1, 1)), Some(now));
    // (the keys: its own while its system window has the system's focus, the game's once it has not)
    u.tick(&Input { focus_in: POPPED, ..shown.clone() });
    assert_eq!(u.core.focused().0, Some((1, 1)));
    u.tick(&shown);
    assert_eq!(u.core.focused().0, None, "the game has the input back");
    // (its system window closed: back in the game's picture where it was, asked no more)
    let fr = u.tick(&Input { popouts: vec![Popout { key: POPPED, scale: 2.0 * s, close: true }], ..can.clone() });
    let g = fr.expect("a frame with it back").roots.into_iter().find(|g| g.key == POPPED).unwrap();
    assert_eq!(g.kind, root::SCREEN);
    assert_eq!(u.core.window_frame((1, 1)), Some(was));
    assert!(u.core.output().popouts.is_empty());
}

#[test]
fn the_pop_in_box_brings_a_popped_out_window_back_and_a_host_that_cannot_any_window() {
    let mut u = Ui::new();
    window(&mut u);
    let can = Input { flags: flag::POPOUTS, ..Input::default() };
    u.tick(&can);
    let was = u.core.window_frame((1, 1)).unwrap();
    pop_box_pressed(&mut u, &can);
    let shown = Input { popouts: vec![Popout { key: POPPED, scale: 1.5, close: false }], ..can.clone() };
    u.tick(&shown);
    assert_eq!(u.core.window_frame((1, 1)).map(|f| [f[0], f[1]]), Some([0.0, 0.0]));
    // (its pop-in box, pressed in its system window)
    let inside = Input { pointer_in: POPPED, ..shown.clone() };
    pop_box_pressed(&mut u, &inside);
    assert!(u.core.output().popouts.is_empty(), "asked no more: its host closes its system window");
    assert_eq!(u.core.window_frame((1, 1)), Some(was));
    // (popped out again, then a host that can no longer: every window back in the picture)
    pop_box_pressed(&mut u, &can);
    u.tick(&shown);
    assert_eq!(u.core.output().popouts.len(), 1);
    u.tick(&Input { popouts: shown.popouts.clone(), ..Input::default() });
    assert!(u.core.output().popouts.is_empty());
    assert_eq!(u.core.window_frame((1, 1)), Some(was));
}

#[test]
fn a_popped_out_windows_picture_holds_its_own_lists_alone_never_a_hud_roots() {
    let mut u = Ui::new();
    window(&mut u);
    // (a mod's corner panel: a HUD root of the same mod, which the game's picture draws under its windows)
    u.commit(json!([["style", 92, {"size": {"width": 420, "height": 120}, "background": "#120f0bec"}],
        ["create", 10, "Box", {"style": 92}], ["mount", 10, "hud", {"region": "right"}]]));
    let can = Input { flags: flag::POPOUTS, ..Input::default() };
    u.tick(&can);
    pop_box_pressed(&mut u, &can);
    let shown = Input { popouts: vec![Popout { key: POPPED, scale: 1.0, close: false }], ..can.clone() };
    let fr = u.tick(&shown).expect("a frame with it popped out");
    let pop = fr.roots.iter().find(|g| g.key == POPPED).expect("its group");
    let hud = fr.roots.iter().find(|g| g.key == 1 << 32 | 10).expect("the panel's group");
    assert_eq!(pop.kind, root::POPOUT);
    assert_eq!(hud.kind, root::SCREEN, "the panel stays in the game's picture");
    let (p, h) = (pop.first..pop.first + pop.count, hud.first..hud.first + hud.count);
    assert!(pop.count > 0 && hud.count > 0);
    assert!(p.end <= h.start || h.end <= p.start, "none of the panel's batches in the window's picture: {p:?} {h:?}");
}

/// Window (1, 1)'s close box, target px.
fn close_box(u: &Ui) -> [f32; 4] {
    let f = u.core.window_frame((1, 1)).expect("its frame");
    [f[2] - TITLE_BAR * u.core.scale_of((1, 1)), f[1], f[2], f[1] + TITLE_BAR * u.core.scale_of((1, 1))]
}

#[test]
fn the_close_box_or_back_of_a_popped_out_window_brings_it_back_open_and_closes_it_once_back() {
    let mut u = Ui::new();
    window(&mut u);
    let can = Input { flags: flag::POPOUTS, ..Input::default() };
    u.tick(&can);
    let was = u.core.window_frame((1, 1)).unwrap();
    for back_key in [false, true] {
        pop_box_pressed(&mut u, &can);
        let shown = Input { popouts: vec![Popout { key: POPPED, scale: 1.5, close: false }], ..can.clone() };
        u.tick(&shown);
        assert_eq!(u.core.window_frame((1, 1)).map(|f| [f[0], f[1]]), Some([0.0, 0.0]), "popped out");
        u.core.take_events();
        if back_key {
            // (Escape, or the controller's B, in its system window that has the system's focus)
            let focused = Input { focus_in: POPPED, ..shown.clone() };
            u.tick(&focused);
            u.tick(&Input { nav: navb::BACK, ..focused });
        } else {
            // (its close box, pressed in its system window)
            let inside = Input { pointer_in: POPPED, ..shown.clone() };
            let p = middle(close_box(&u));
            click(&mut u, &inside, p);
        }
        assert!(!u.core.take_events().iter().any(|e| e.kind == Ev::Close), "not closed (back key: {back_key})");
        assert!(!u.core.widgets.closed.get(&(1, 1)).copied().unwrap_or(false));
        assert!(u.core.output().popouts.is_empty(), "asked no more: its host closes its system window");
        assert_eq!(u.core.window_frame((1, 1)), Some(was), "back where it was in the game's picture");
        u.tick(&can);
    }
    // (back in the game's picture, its close box closes it)
    let p = middle(close_box(&u));
    click(&mut u, &can, p);
    assert!(u.core.take_events().iter().any(|e| e.node == 1 && e.kind == Ev::Close));
    assert!(u.core.widgets.closed.get(&(1, 1)).copied().unwrap_or(false));
}

#[test]
fn a_keys_block_is_the_keys_and_the_pads_mode_and_a_switch_lays_out_every_root_that_has_one() {
    let mut u = Ui::new();
    u.commit(json!([["style", 1, {"size": {"width": 540, "height": 60}}],
        ["style", 2, {"size": {"width": 10, "height": 10}, "keys": {"size": {"width": 20, "height": 10}}}],
        ["create", 1, "Window", {"title": "W"}],
        ["create", 2, "Choice", {"style": 1, "options": ["A", "B"], "value": 0, "onChange": true}],
        ["create", 3, "Box", {"style": 2, "onLayout": true}], ["create", 4, "Box", {}],
        ["insert", 1, 2, 0], ["insert", 4, 3, 0], ["mount", 1, "window", {"focus": true}], ["mount", 4, "hud", null]]));
    let size = |u: &mut Ui| {
        u.core.take_events().iter().rev().find_map(|e| match e.payload {
            Payload::Size(w, _) if e.kind == Ev::Layout => Some(w),
            _ => None,
        })
    };
    u.tick(&Input { pointer: [5.0, 5.0], flags: flag::POINTER_IN, ..Input::default() });
    u.tick(&Input { pointer: [50.0, 50.0], flags: flag::POINTER_IN, ..Input::default() });
    let _ = size(&mut u);
    u.tick(&Input { nav: navb::DOWN, ..Input::default() });
    assert_eq!(size(&mut u), Some(20.0), "the keys' look");
    u.tick(&Input { pointer: [400.0, 400.0], flags: flag::POINTER_IN, ..Input::default() });
    assert_eq!(size(&mut u), Some(10.0), "the pointer's look");
}

#[test]
fn a_choices_children_take_its_states() {
    let mut u = Ui::new();
    u.commit(json!([["style", 1, {"size": {"width": 540, "height": 60}}],
        ["style", 2, {"size": {"width": 10, "height": 10}, "disabled": {"size": {"width": 30, "height": 10}}}],
        ["create", 1, "Window", {"title": "W"}],
        ["create", 2, "Choice", {"style": 1, "options": ["A"], "value": 0, "disabled": true}],
        ["create", 3, "Box", {"style": 2, "onLayout": true}],
        ["insert", 1, 2, 0], ["insert", 2, 3, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    assert!(u.core.take_events().iter().any(|e| e.kind == Ev::Layout && e.payload == Payload::Size(30.0, 10.0)));
}

#[test]
fn a_sliders_parts_are_its_look_its_fill_its_values_share_and_a_drag_maps_onto_its_track() {
    let mut u = Ui::new();
    u.commit(json!([["style", 1, {"size": {"width": 540, "height": 60}, "flexDirection": "row", "padding": {"left": 70}}],
        ["style", 2, {"size": {"width": 400, "height": 12}, "flexDirection": "row"}], ["style", 3, {"size": {"height": 12}}],
        ["create", 1, "Window", {"title": "W"}],
        ["create", 2, "Slider", {"style": 1, "min": 0, "max": 100, "value": 25, "onChange": true}],
        ["create", 3, "Box", {"style": 2, "part": "track"}], ["create", 4, "Box", {"style": 3, "part": "fill", "onLayout": true}],
        ["insert", 1, 2, 0], ["insert", 2, 3, 0], ["insert", 3, 4, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    let widths = |u: &mut Ui| {
        u.core
            .take_events()
            .iter()
            .filter_map(|e| match e.payload {
                Payload::Size(w, _) if e.kind == Ev::Layout && e.node == 4 => Some(w),
                _ => None,
            })
            .next_back()
    };
    assert_eq!(widths(&mut u), Some(100.0), "the fill: a quarter of its track");
    // (a click three quarters along the track, wherever the Slider's own box is: its value from the track)
    let m = u.core.middle_of((1, 2)).unwrap();
    let track_left = m[0] - 270.0 + 70.0;
    let at = [track_left + 300.0, m[1]];
    u.tick(&Input { pointer: at, flags: flag::POINTER_IN, ..Input::default() });
    u.tick(&Input {
        pointer: at,
        pressed: button::LEFT,
        buttons: button::LEFT,
        flags: flag::POINTER_IN,
        ..Input::default()
    });
    let e = u.core.take_events();
    let v = e.iter().find_map(|e| match e.payload {
        Payload::Number(v) if e.kind == Ev::Change => Some(v),
        _ => None,
    });
    assert!(v.is_some_and(|v| (v - 75.0).abs() < 1.5), "{v:?}");
}

#[test]
fn a_box_that_asks_hears_the_help_of_the_control_the_player_is_at_in_its_root() {
    let mut u = Ui::new();
    u.commit(json!([["style", 1, {"size": {"width": 300, "height": 60}}],
        ["create", 1, "Window", {"title": "W"}],
        ["create", 2, "Pressable", {"style": 1, "label": "First", "help": "Does one thing.", "onPress": true}],
        ["create", 3, "Pressable", {"style": 1, "label": "Second", "onPress": true}],
        ["create", 4, "Box", {"onHelp": true}],
        ["insert", 1, 2, 0], ["insert", 1, 3, 0], ["insert", 1, 4, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    let helps = |u: &mut Ui| {
        u.core
            .take_events()
            .into_iter()
            .filter(|e| e.kind == Ev::Help && e.node == 4)
            .map(|e| e.payload)
            .collect::<Vec<_>>()
    };
    assert_eq!(helps(&mut u), vec![Payload::Help("First".into(), "Does one thing.".into())], "the first control's");
    u.tick(&Input { nav: navb::DOWN, ..Input::default() });
    assert_eq!(helps(&mut u), vec![Payload::Help("Second".into(), String::new())], "the next's, with no help");
    u.tick(&Input { nav: navb::DOWN, ..Input::default() });
    assert!(helps(&mut u).is_empty(), "no change, nothing told");
    // (with the pointer: the control under it, the focus left where it was)
    let first = u.core.middle_of((1, 2)).unwrap();
    let over = Input { pointer: first, flags: flag::POINTER_IN, ..Input::default() };
    u.tick(&Input { pointer: [first[0] + 40.0, first[1]], flags: flag::POINTER_IN, ..Input::default() });
    u.tick(&over);
    assert_eq!(helps(&mut u).last(), Some(&Payload::Help("First".into(), "Does one thing.".into())), "the pointer's");
}

#[test]
fn a_hosted_pages_dropdown_stays_in_its_card_above_the_hint_bar_with_the_pointer_and_the_keys() {
    // (a page's card full (the top 100 to 1000) and compact (the bottom half, 540 to 1000), its hint bar 80 high; a
    //  Choice at the card's bottom, its list of 6 too long to fit under it)
    for (card, compact) in [([100.0, 100.0, 900.0, 1000.0], false), ([20.0, 540.0, 500.0, 1000.0], true)] {
        for keys in [false, true] {
            let mut u = Ui::new();
            u.commit(json!([["style", 1, {"flexDirection": "column", "size": {"height": "100%"},
                    "justifyContent": "end"}],
                ["create", 1, "Box", {"style": 1}],
                ["style", 90, {"size": {"width": 400, "height": 60}}],
                ["create", 2, "Choice", {"style": 90, "options": ["A", "B", "C", "D", "E", "F"], "value": 0,
                    "onChange": true}],
                ["insert", 1, 2, 0], ["mount", 1, "settings", null]]));
            let host = Some(Host {
                rect: card,
                mod_id: "test".into(),
                surface: 1,
                bar: None,
                fallback: None,
                unhosted: None,
                hint_bar: 80.0,
                lift: false,
                action: None,
                density: 1.0,
            });
            let at = |p: [f32; 2], nav: u32, pressed, released| Input {
                flags: flag::MENU_OPEN | flag::HOSTED | if keys { 0 } else { flag::POINTER_IN },
                pointer: p,
                nav,
                pressed,
                released,
                host: host.clone(),
                ..Input::default()
            };
            for _ in 0..30 {
                u.tick(&at([0.0, 0.0], 0, 0, 0));
            }
            let r = u.core.hit((1, 2)).unwrap().rect;
            if keys {
                u.tick(&at([0.0, 0.0], navb::CONFIRM, 0, 0));
            } else {
                let m = [(r[0] + r[2]) * 0.5, (r[1] + r[3]) * 0.5];
                u.tick(&at(m, 0, 0, 0));
                u.tick(&at(m, 0, button::LEFT, 0));
                u.tick(&at(m, 0, 0, button::LEFT));
            }
            let (_, list, _) = u.core.dropdown().expect("open");
            let what = format!("compact {compact}, keys {keys}: {list:?}, its control {r:?}");
            assert!(list[3] <= r[1], "over its control, where there is room: {what}");
            assert!(list[1] >= card[1] && list[3] <= card[3] - 80.0, "inside its card, above the bar: {what}");
        }
    }
}

// ---- themes

fn mod_theme(text: &str) -> crate::style::Theme {
    crate::theme::parse(text).expect("a theme").theme
}

/// The built-in themes and one of a mod's: tall rows, red ink.
fn with_a_mods(row: u32) -> Msg {
    let mine = mod_theme(&format!("name = \"Mine\"\n[colors]\nink = \"#ff0000\"\n[sizes]\nrow = {row}"));
    let all: Vec<_> = crate::style::Theme::built_in().into_iter().chain([mine]).collect();
    Msg::Themes(all.into())
}

/// A settings page: a row-high box with a `builtinTheme` box of one under it.
fn themed_page() -> Ui {
    let mut u = Ui::new();
    u.commit(json!([["style", 1, {"size": {"width": 200}, "minSize": {"height": "$row"}, "background": "$ink"}],
        ["style", 2, {"flexDirection": "column"}], ["create", 1, "Box", {"style": 2}], ["create", 2, "Box", {"style": 1}],
        ["create", 3, "Box", {"style": 2, "builtinTheme": true}],
        ["create", 4, "Box", {"style": 1}], ["insert", 1, 2, 0], ["insert", 1, 3, 0], ["insert", 3, 4, 0],
        ["mount", 1, "settings", null]]));
    u
}

#[test]
fn a_themes_sizes_lay_out_again_as_the_list_changes_and_a_builtin_theme_box_keeps_the_built_ins() {
    let mut u = themed_page();
    let heights = |u: &Ui| [2, 4].map(|id| u.core.layout_of(1, id).expect("laid out")[3]);
    u.core.apply(with_a_mods(80));
    u.core.apply(Msg::Theme(0));
    u.tick(&menu_input(false, 0));
    assert_eq!(heights(&u), [52.0, 52.0]);
    u.core.apply(Msg::Theme(3));
    let themed = u.tick(&menu_input(false, 0)).expect("drawn again");
    assert_eq!(heights(&u), [80.0, 52.0], "the mod's rows; the built-in theme's in its box");
    let dark = crate::style::Theme::modern_dark();
    let ink = |t: &crate::style::Theme| t.color(crate::style::Color::Token(crate::style::ColorToken::Ink));
    let filled = |f: &Frame, c: [f32; 4]| f.list.quads.iter().filter(|q| q.color == c).count();
    assert_eq!(filled(&themed, ink(&dark)), 1, "the built-in box's fill is Modern dark's");
    assert_eq!(filled(&themed, [1.0, 0.0, 0.0, 1.0]), 1, "the other's the mod's");
    // (the file saved: the same place in the list, other values)
    u.core.apply(with_a_mods(40));
    u.tick(&menu_input(false, 0)).expect("drawn again");
    assert_eq!(heights(&u), [40.0, 52.0]);
    // (the mod gone from the list: Modern dark)
    u.core.apply(Msg::Themes(crate::style::Theme::built_in().into()));
    u.tick(&menu_input(false, 0));
    assert_eq!(heights(&u), [52.0, 52.0]);
}

#[test]
fn f10_or_the_compact_button_five_times_asks_for_modern_dark_back_from_a_mods_theme() {
    let mut u = themed_page();
    u.core.apply(with_a_mods(80));
    u.core.apply(Msg::Theme(3));
    u.tick(&menu_input(false, 0));
    u.tick(&Input { keys: vec![0x79], ..menu_input(false, 0) });
    assert_eq!(u.core.output().theme_resets, 1, "F10");
    for n in 1..=5 {
        u.tick(&menu_input(false, navb::COMPACT));
        assert_eq!(u.core.output().theme_resets, if n < 5 { 1 } else { 2 }, "press {n}");
    }
    assert_eq!(u.core.output().compacts, 4, "the fifth is no compact: the menu ends as it began");
    // (presses further apart than three seconds do not count together)
    for _ in 0..8 {
        u.tick(&menu_input(false, navb::COMPACT));
        for _ in 0..60 {
            u.tick(&Input { dt: 0.025, ..menu_input(false, 0) });
        }
    }
    assert_eq!(u.core.output().theme_resets, 2);
    // (a built-in theme: nothing to get back from)
    u.core.apply(Msg::Theme(1));
    u.tick(&Input { keys: vec![0x79], ..menu_input(false, 0) });
    for _ in 0..5 {
        u.tick(&menu_input(false, navb::COMPACT));
    }
    assert_eq!(u.core.output().theme_resets, 2);
}

/// The Insert menu as the Mods tab is in it: the hosted page (mod 1) has Tabs (2), the first tab a Scroll (3) round a
/// Slot, the second a row (9); the Mods tab (mod 2) fills the Slot with one of its own, and a mod's page (mod 3) that one:
/// a Scroll (5) as tall as what it holds (the kit's PageBody), a long text (6), then thirty rows (10 on).
fn mods_page() -> (Ui, impl Fn(u32) -> Input) {
    let mut u = Ui::new();
    let fill = json!({"flexGrow": 1, "flexDirection": "column", "size": {"width": "100%"}, "minSize": {"height": 0}});
    let page = json!({"flexDirection": "column", "size": {"width": "100%", "height": "100%"}});
    let row = json!({"size": {"height": 50}, "flexShrink": 0});
    u.commit(json!([["style", 1, page], ["style", 2, fill], ["style", 3, row], ["create", 1, "Box", {"style": 1}],
        ["create", 2, "Tabs", {"titles": ["Mods", "Other"], "selected": 0, "onChange": true, "style": 2}],
        ["create", 7, "Box", {"style": 2}], ["create", 8, "Box", {"style": 2}],
        ["create", 3, "Scroll", {"style": 2}], ["create", 4, "Slot", {"name": "body"}],
        ["create", 9, "Pressable", {"onPress": true, "style": 3}],
        ["insert", 3, 4, 0], ["insert", 7, 3, 0], ["insert", 8, 9, 0], ["insert", 2, 7, 0], ["insert", 2, 8, 0],
        ["insert", 1, 2, 0], ["mount", 1, "settings", null]]));
    let mut mount = |serial: u32, id: &str, b: Vec<Value>| {
        let changes = Shadow::default().commit(&Value::Array(b), ALL, &|_| Ok(())).unwrap();
        u.core.apply(Msg::Batch { mod_serial: serial, id: Arc::from(id), name: Arc::from(id), changes });
    };
    let column = json!(["style", 1, {"flexDirection": "column", "size": {"width": "100%"}}]);
    let slot = |of: &str, name: &str| json!({"hash": format!("{:x}", crate::ops::slot_hash(of, name))});
    mount(
        2,
        "mods-tab",
        vec![
            column.clone(),
            json!(["create", 5, "Box", {"style": 1}]),
            json!(["create", 4, "Slot", {"name": "inner"}]),
            json!(["insert", 5, 4, 0]),
            json!(["mount", 5, "slot", slot("test", "body")]),
        ],
    );
    let mut b = vec![
        column,
        json!(["style", 3, row]),
        json!(["create", 5, "Scroll", {"style": 1}]),
        json!(["create", 6, "Text", null]),
        json!(["text", 6, "A long text. ".repeat(150)]),
        json!(["insert", 5, 6, 0]),
    ];
    for i in 0..30 {
        b.push(json!(["create", 10 + i, "Pressable", {"onPress": true, "style": 3}]));
        b.push(json!(["insert", 5, 10 + i, 0]));
    }
    b.push(json!(["mount", 5, "slot", slot("mods-tab", "inner")]));
    mount(3, "far", b);
    let host = Some(Host {
        rect: [100.0, 100.0, 900.0, 700.0],
        mod_id: "test".into(),
        surface: 1,
        bar: None,
        fallback: None,
        unhosted: None,
        hint_bar: 0.0,
        lift: false,
        action: None,
        density: 1.0,
    });
    let menu = move |nav| Input {
        flags: flag::MENU_OPEN | flag::HOSTED,
        nav,
        dt: 0.05,
        host: host.clone(),
        ..Input::default()
    };
    for _ in 0..5 {
        u.tick(&menu(0));
    }
    (u, menu)
}

/// A mod's page left open in the Mods tab is not shown once the player goes to another tab, though its slot is in the
/// Mods tab's page and not the menu's own: it takes no input there and is not laid out. It was laid out 0 px wide in the
/// frame that hid it (a long text wrapped at every letter), and stayed after it.
#[test]
fn a_mods_page_in_the_mods_tab_is_hidden_with_the_tab() {
    let (mut u, menu) = mods_page();
    let row = (3, 12);
    let height = u.core.layout_of(3, 6).expect("the text is laid out")[3];
    assert!(u.core.hit(row).is_some() && height > 10.0, "shown: {height}");
    u.core.set_focus(Some(row));
    u.tick(&menu(0));
    u.core.take_events();

    u.commit(json!([["set", 2, {"selected": 1}]]));
    u.tick(&menu(0));
    assert!(u.core.hit((1, 9)).is_some(), "the other tab shows");
    assert!(u.core.hit(row).is_none(), "the mod's page does not");
    assert!(!u.core.hits_of((1, 1)).iter().any(|h| h.serial == 3), "and has nothing to press");
    u.tick(&menu(navb::CONFIRM));
    u.tick(&menu(0));
    let evs = u.core.take_events();
    assert!(!evs.iter().any(|e| e.mod_serial == 3 && e.kind == Ev::Press), "Confirm does not reach it: {evs:?}");
    if let Some(now) = u.core.layout_of(3, 6) {
        assert_eq!(now[3], height, "never laid out with no width");
    }

    u.commit(json!([["set", 2, {"selected": 0}]]));
    u.tick(&menu(0));
    assert!(u.core.hit(row).is_some(), "shown again, in the first frame");
    assert_eq!(u.core.layout_of(3, 6).unwrap()[3], height);
}

/// The wheel over a mod's page in the Mods tab scrolls the menu: the page's own Scroll is as tall as its rows,
/// has nothing to scroll and took the wheel for itself. (Longshot's #4520)
#[test]
fn the_wheel_over_a_mods_page_with_nothing_to_scroll_scrolls_the_menu() {
    let (mut u, menu) = mods_page();
    assert_eq!(u.core.scroll_most((3, 5)), 0.0, "the mod's page has nothing to scroll");
    assert!(u.core.scroll_most((1, 3)) > 500.0, "the menu's has");
    // (the middle of the window: the mod's long text)
    let pointer = [550.0, 500.0];
    let over = u.core.top_hit((1, 1), pointer, &|h| h.kind == Kind::Scroll).expect("a view under the pointer");
    assert_eq!((over.serial, over.id), (3, 5), "the mod's own");
    let turn = |by: f32| Input { pointer, wheel: [0.0, by], flags: menu(0).flags | flag::POINTER_IN, ..menu(0) };
    u.tick(&turn(-1.0));
    for _ in 0..40 {
        u.tick(&menu(0));
    }
    let down = u.core.scroll_now((1, 3));
    assert!(down > 10.0, "down: {down}");
    u.tick(&turn(1.0));
    for _ in 0..40 {
        u.tick(&menu(0));
    }
    assert!(u.core.scroll_now((1, 3)) < down, "and up again");
}

/// The Insert menu's Mods tab: a hosted page's Scroll around a Slot, another mod's list filling it, drawn as kit Pages
/// draws one. The focus walked down it is scrolled into view.
#[test]
fn a_slots_filler_inside_a_scroll_scrolls_to_the_focus() {
    let mut u = Ui::new();
    let fill = json!({"flexGrow": 1, "flexDirection": "column", "size": {"width": "100%"}, "minSize": {"height": 0}});
    let page = json!({"flexDirection": "column", "size": {"width": "100%", "height": "100%"}});
    u.commit(json!([["style", 1, fill], ["style", 2, page], ["create", 1, "Box", {"style": 2}],
        ["create", 2, "Scroll", {"style": 1}],
        ["create", 3, "Slot", {"name": "body"}], ["insert", 2, 3, 0], ["insert", 1, 2, 0],
        ["mount", 1, "settings", null]]));
    let hash = format!("{:x}", crate::ops::slot_hash("test", "body"));
    let mut b = vec![
        json!(["style", 1, {"flexDirection": "column", "size": {"width": "100%"}}]),
        json!(["style", 2, {"flexGrow": 1, "flexDirection": "column", "size": {"width": "100%"}, "minSize": {"height": 0}}]),
        json!(["style", 3, {"size": {"height": 50}, "flexShrink": 0}]),
        json!(["create", 1, "Box", {"style": 1}]),
        json!(["create", 2, "Box", {"style": 2}]),
        json!(["create", 3, "Box", {"style": 1}]),
        json!(["insert", 1, 2, 0]),
        json!(["insert", 2, 3, 0]),
    ];
    for i in 0..40 {
        b.push(json!(["create", 10 + i, "Pressable", {"onPress": true, "style": 3}]));
        b.push(json!(["insert", 3, 10 + i, 0]));
    }
    b.push(json!(["mount", 1, "slot", {"hash": hash}]));
    let mut other = Shadow::default();
    let changes = other.commit(&Value::Array(b), ALL, &|_| Ok(())).unwrap();
    u.core.apply(Msg::Batch { mod_serial: 2, id: Arc::from("other"), name: Arc::from("Other"), changes });
    let host = Some(Host {
        rect: [100.0, 100.0, 900.0, 700.0],
        mod_id: "test".into(),
        surface: 1,
        bar: None,
        fallback: None,
        unhosted: None,
        hint_bar: 0.0,
        lift: false,
        action: None,
        density: 1.0,
    });
    let menu =
        |nav| Input { flags: flag::MENU_OPEN | flag::HOSTED, nav, dt: 0.5, host: host.clone(), ..Input::default() };
    for _ in 0..4 {
        u.tick(&menu(0));
    }
    for _ in 0..30 {
        u.tick(&menu(navb::DOWN));
        u.tick(&menu(0));
    }
    for _ in 0..4 {
        u.tick(&menu(0));
    }
    let focus = u.core.focused().1.expect("a focused row");
    assert_eq!(focus.0, 2, "in the filler");
    let r = u.core.layout_of(focus.0, focus.1).expect("laid out");
    assert!(
        r[1] >= 100.0 && r[1] + r[3] <= 700.5,
        "the focused row {r:?} is in view; scrolled {:?}",
        u.core.scroll_of((1, 2))
    );
}

/// A reorderable list in a window: a Box (10) with onReorder and onGrab, four items (11 to 14) 400 x 40 with 4
/// between, each a drag handle (21 to 24) and a Pressable (31 to 34).
fn reorderable() -> Ui {
    let mut u = Ui::new();
    let mut batch = vec![
        json!(["style", 1, {"flexDirection": "column", "gap": 4, "size": {"width": 400}}]),
        json!(["style", 2, {"flexDirection": "row", "size": {"height": 40}}]),
        json!(["style", 3, {"size": {"width": 40}}]),
        json!(["style", 4, {"flexGrow": 1}]),
        json!(["create", 1, "Window", {"title": "W", "onClose": true}]),
        json!(["create", 10, "Box", {"style": 1, "onReorder": true, "onGrab": true,
            "hints": [{"action": "grab", "label": "Move"}]}]),
        json!(["insert", 1, 10, 0]),
    ];
    for i in 0..4 {
        batch.extend([
            json!(["create", 11 + i, "Box", {"style": 2}]),
            json!(["create", 21 + i, "Box", {"style": 3, "part": "handle"}]),
            json!(["create", 31 + i, "Pressable", {"style": 4, "onPress": true}]),
            json!(["insert", 11 + i, 21 + i, 0]),
            json!(["insert", 11 + i, 31 + i, 0]),
            json!(["insert", 10, 11 + i, 0]),
        ]);
    }
    batch.push(json!(["mount", 1, "window", {"focus": true}]));
    u.commit(Value::Array(batch));
    u.tick(&Input::default());
    u.core.take_events();
    u
}

/// The reorder events since the last call: each grab's item, each drop's places.
fn moves(u: &mut Ui) -> Vec<(Ev, Payload)> {
    let evs = u.core.take_events();
    evs.into_iter().filter(|e| matches!(e.kind, Ev::Grab | Ev::Reorder)).map(|e| (e.kind, e.payload)).collect()
}

fn held(i: i32) -> (Ev, Payload) {
    (Ev::Grab, Payload::Number(f64::from(i)))
}

fn placed(from: u32, to: u32) -> (Ev, Payload) {
    (Ev::Reorder, Payload::Places(from, to))
}

/// Frames until the items are where they are going.
fn settle(u: &mut Ui) {
    for _ in 0..12 {
        u.tick(&Input { dt: 0.1, ..Input::default() });
    }
}

/// How far below the first item each item shows (its Pressable's top), by id.
fn tops(u: &Ui) -> Vec<f32> {
    let first = u.core.layout_of(1, 10).unwrap()[1];
    (31..35).map(|k| (u.core.hit((1, k)).unwrap().rect[1] - first).round()).collect()
}

#[test]
fn an_item_is_grabbed_moved_and_dropped_by_the_keys() {
    let mut u = reorderable();
    let ctrl_space = Input { keys: vec![0x20], flags: flag::CTRL, ..Input::default() };
    let nav = |n: u32| Input { nav: n, ..Input::default() };
    assert_eq!(u.core.focused().1, Some((1, 31)));
    u.tick(&ctrl_space);
    assert_eq!(moves(&mut u), [held(0)]);
    u.tick(&nav(navb::DOWN));
    u.tick(&nav(navb::DOWN));
    u.tick(&nav(navb::LEFT));
    settle(&mut u);
    assert_eq!(tops(&u), [88.0, 0.0, 44.0, 132.0], "the others made way");
    assert_eq!(u.core.focused().1, Some((1, 31)), "the focus stays on the held item");
    assert!(moves(&mut u).is_empty(), "nothing told until it is dropped");
    u.tick(&nav(navb::CONFIRM));
    let evs = u.core.take_events();
    assert!(!evs.iter().any(|e| e.kind == Ev::Press), "the Enter that dropped pressed nothing");
    let told: Vec<_> = evs.into_iter().filter(|e| matches!(e.kind, Ev::Grab | Ev::Reorder)).collect();
    assert_eq!(told.into_iter().map(|e| (e.kind, e.payload)).collect::<Vec<_>>(), [placed(0, 2), held(-1)]);
    // (shown dropped until the mod gives its children in that order, then as they are laid out)
    u.tick(&Input::default());
    assert_eq!(tops(&u), [88.0, 0.0, 44.0, 132.0]);
    u.commit(json!([["insert", 10, 11, 14]]));
    u.tick(&Input::default());
    assert_eq!(tops(&u), [88.0, 0.0, 44.0, 132.0], "laid out there now, no offsets");
    assert!(u.core.widgets.reorder.is_none());
    assert_eq!(u.core.focused().1, Some((1, 31)));
    // (Space drops too, and Up moves)
    u.tick(&ctrl_space);
    u.tick(&nav(navb::UP));
    u.tick(&Input { keys: vec![0x20], ..Input::default() });
    assert_eq!(moves(&mut u), [held(2), placed(2, 1), held(-1)]);
    // (a mod that never takes the order: the items go back)
    for _ in 0..20 {
        u.tick(&Input { dt: 0.1, ..Input::default() });
    }
    assert!(u.core.widgets.reorder.is_none());
    assert_eq!(tops(&u), [88.0, 0.0, 44.0, 132.0]);
}

#[test]
fn the_controllers_y_grabs_and_back_puts_it_back() {
    let mut u = reorderable();
    let pad = |n: u32| Input { nav: n, flags: flag::PAD, ..Input::default() };
    u.tick(&pad(navb::DOWN));
    assert_eq!(u.core.hints().unwrap()[0].action.name(), "compact", "the pad's Y");
    u.tick(&Input { nav: navb::UP, ..Input::default() });
    assert_eq!(u.core.hints().unwrap()[0].key_name.as_deref(), Some("Ctrl+Space"));
    // (the keyboard's compact key is no grab)
    u.tick(&Input { nav: navb::COMPACT, ..Input::default() });
    assert!(moves(&mut u).is_empty());
    u.tick(&pad(navb::COMPACT));
    u.tick(&pad(navb::DOWN));
    u.tick(&pad(navb::BACK));
    assert_eq!(moves(&mut u), [held(0), held(-1)]);
    assert_eq!(u.core.focused().0, Some((1, 1)), "Back put it back, and closed nothing");
    settle(&mut u);
    assert_eq!(tops(&u), [0.0, 44.0, 88.0, 132.0]);
    // (Y drops too)
    u.tick(&pad(navb::COMPACT));
    u.tick(&pad(navb::DOWN));
    u.tick(&pad(navb::COMPACT));
    assert_eq!(moves(&mut u), [held(0), placed(0, 1), held(-1)]);
}

#[test]
fn an_item_is_dragged_by_its_handle() {
    let mut u = reorderable();
    let middle = |u: &Ui, id: u32| u.core.middle_of((1, id)).unwrap();
    let at = |p: [f32; 2], pressed, released, buttons| Input {
        flags: flag::POINTER_IN,
        pointer: p,
        pressed,
        released,
        buttons,
        dt: 0.1,
        ..Input::default()
    };
    let from = middle(&u, 22);
    u.tick(&at(from, 0, 0, 0));
    assert_eq!(u.core.output().cursor, crate::input::cursor::MOVE, "over a handle");
    u.tick(&at(from, button::LEFT, 0, button::LEFT));
    assert_eq!(u.core.focused().1, Some((1, 32)), "the focus on its item");
    assert_eq!(moves(&mut u), [held(1)]);
    let to = [from[0], from[1] + 60.0];
    u.tick(&at(to, 0, 0, button::LEFT));
    settle_held(&mut u, to);
    assert_eq!(tops(&u), [0.0, 104.0, 44.0, 132.0], "under the pointer, the one passed moved up");
    u.tick(&at(to, 0, button::LEFT, 0));
    assert_eq!(moves(&mut u), [placed(1, 2), held(-1)]);
    settle(&mut u);
    // (dragged far past the end: it stays in its list; Esc puts it back)
    u.commit(json!([["insert", 10, 12, 14]]));
    u.tick(&Input::default());
    let from = middle(&u, 21);
    u.tick(&at(from, button::LEFT, 0, button::LEFT));
    let far = [from[0], from[1] + 900.0];
    u.tick(&at(far, 0, 0, button::LEFT));
    assert_eq!(tops(&u)[0], 132.0, "no further than the last place");
    u.tick(&Input { nav: navb::BACK, keys: vec![0x1B], ..at(far, 0, 0, button::LEFT) });
    u.tick(&at(far, 0, button::LEFT, 0));
    assert_eq!(moves(&mut u), [held(0), held(-1)]);
    // (a click on a handle moves nothing)
    settle(&mut u);
    let p = middle(&u, 23);
    u.tick(&at(p, button::LEFT, 0, button::LEFT));
    u.tick(&at(p, 0, button::LEFT, 0));
    assert_eq!(moves(&mut u), [held(1), held(-1)], "item 13, second since the mod's new order");
}

/// Frames with the pointer holding at `p` until the others have made way.
fn settle_held(u: &mut Ui, p: [f32; 2]) {
    for _ in 0..12 {
        u.tick(&Input { flags: flag::POINTER_IN, pointer: p, buttons: button::LEFT, dt: 0.1, ..Input::default() });
    }
}

#[test]
fn no_item_crosses_a_lists_split() {
    let mut u = reorderable();
    u.commit(json!([["set", 10, {"reorderSplit": 3}]]));
    u.tick(&Input::default());
    let ctrl_space = Input { keys: vec![0x20], flags: flag::CTRL, ..Input::default() };
    let nav = |n: u32| Input { nav: n, ..Input::default() };
    // (the keys: the first item goes no further than the last of its side)
    u.tick(&ctrl_space);
    for _ in 0..4 {
        u.tick(&nav(navb::DOWN));
    }
    u.tick(&nav(navb::CONFIRM));
    assert_eq!(moves(&mut u), [held(0), placed(0, 2), held(-1)]);
    assert!(!u.core.reorder_now((1, 31), 3), "nor at once");
    assert!(!u.core.reorder_now((1, 34), 0));
    assert!(moves(&mut u).is_empty());
    // (the pointer: the item held stops at the line, those past it stay)
    for _ in 0..20 {
        u.tick(&Input { dt: 0.1, ..Input::default() });
    }
    let at = |p: [f32; 2], pressed, released, buttons| Input {
        flags: flag::POINTER_IN,
        pointer: p,
        pressed,
        released,
        buttons,
        dt: 0.1,
        ..Input::default()
    };
    let from = u.core.middle_of((1, 22)).unwrap();
    u.tick(&at(from, button::LEFT, 0, button::LEFT));
    let far = [from[0], from[1] + 900.0];
    u.tick(&at(far, 0, 0, button::LEFT));
    settle_held(&mut u, far);
    assert_eq!(tops(&u), [0.0, 88.0, 44.0, 132.0]);
    u.tick(&at(far, 0, button::LEFT, 0));
    assert_eq!(moves(&mut u), [held(1), placed(1, 2), held(-1)]);
    // (a split moved while an item is held ends the hold)
    for _ in 0..20 {
        u.tick(&Input { dt: 0.1, ..Input::default() });
    }
    u.tick(&ctrl_space);
    u.commit(json!([["set", 10, {"reorderSplit": 1}]]));
    u.tick(&Input::default());
    assert_eq!(moves(&mut u).last(), Some(&held(-1)));
}

#[test]
fn a_hold_ends_when_the_list_changes_and_a_list_without_on_reorder_has_none() {
    let mut u = reorderable();
    let ctrl_space = Input { keys: vec![0x20], flags: flag::CTRL, ..Input::default() };
    u.tick(&ctrl_space);
    u.commit(json!([["remove", 14]]));
    u.tick(&Input::default());
    assert_eq!(moves(&mut u), [held(0), held(-1)]);
    u.commit(json!([["set", 10, {"onReorder": null}]]));
    u.tick(&Input::default());
    u.tick(&ctrl_space);
    assert!(moves(&mut u).is_empty());
    let p = u.core.middle_of((1, 31)).unwrap();
    u.tick(&Input { flags: flag::POINTER_IN, pointer: [p[0] - 200.0, p[1]], ..Input::default() });
    assert!(u.core.widgets.reorder.is_none());
}

/// What a renderer holds of the atlas: each page's texels, as the frames it took made, changed and let go of them.
#[derive(Default)]
struct PageCopies {
    pages: HashMap<u32, Vec<u8>>,
}

impl PageCopies {
    /// Frame `f` taken: its pages made, changed and let go. Then each page it lists is as the atlas has it, and each
    /// batch samples a page this renderer made.
    fn take(&mut self, f: &Frame, atlas: &Atlas, at: &str) {
        for id in &f.dropped_pages {
            self.pages.remove(id);
        }
        for p in &f.pages {
            if p.fresh {
                self.pages.insert(p.id, vec![0; (p.width * p.height) as usize]);
            }
            let [x, y, w, h] = p.dirty;
            if w == 0 {
                continue;
            }
            let Some(t) = self.pages.get_mut(&p.id) else { panic!("{at}: page {} changed but never made", p.id) };
            for r in 0..h as usize {
                let to = (y as usize + r) * p.width as usize + x as usize;
                t[to..to + w as usize].copy_from_slice(&p.pixels[r * w as usize..(r + 1) * w as usize]);
            }
        }
        for p in &f.pages {
            let live = atlas.page_pixels(p.id).expect("a page the frame lists is live");
            let Some(t) = self.pages.get(&p.id) else { panic!("{at}: page {} listed but never made", p.id) };
            let unsent = t.iter().zip(live).filter(|(a, b)| a != b).count();
            assert_eq!(unsent, 0, "{at}: texels of page {} the renderer was never sent", p.id);
        }
        for b in &f.list.batches {
            if b.texture & crate::draw::PAGE_BIT != 0 {
                let id = b.texture & !crate::draw::PAGE_BIT;
                assert!(self.pages.contains_key(&id), "{at}: a batch samples page {id}, never made");
            }
        }
    }
}

/// Glyph quads in frame `f` (quads that sample an atlas page).
fn glyph_quads(f: &Frame) -> u32 {
    f.list.batches.iter().filter(|b| b.texture & crate::draw::PAGE_BIT != 0).map(|b| b.count).sum()
}

/// Menu-like text as a HUD root, in three sizes as a menu's title, rows and help (glyphs of many heights, so shelves
/// of many heights): at each window size its glyphs are new keys (their size in quarter pixels).
fn menu_text(u: &mut Ui) {
    let lines = [
        "Longshot",
        "Skip title screen",
        "Output resolution: Original",
        "Game language: English (US)",
        "Graphics Display Audio Controls Game Mods",
        "Frame generation, sharpness and motion",
        "Vertical sync, maximum frame rate",
        "Window size and screen mode",
    ];
    let mut b = vec![
        json!(["style", 1, {"flexDirection": "column"}]),
        json!(["style", 2, {"fontSize": 40}]),
        json!(["style", 3, {"fontSize": 26}]),
        json!(["style", 4, {"fontSize": 18}]),
        json!(["create", 1, "Box", {"style": 1}]),
    ];
    for (i, s) in lines.iter().enumerate() {
        let id = 10 + i;
        b.push(json!(["create", id, "Text", {"style": 2 + i % 3}]));
        b.push(json!(["insert", 1, id, 0]));
        b.push(json!(["text", id, s]));
    }
    b.push(json!(["mount", 1, "hud", null]));
    u.commit(Value::Array(b));
}

/// The window's sizes as its edges are dragged back and forth: 200 sizes from 3765x1446 to 4324x1745 (as a drag
/// logged in game, 2026-12-08), each scale a new text size unless one before had it.
fn dragged_sizes() -> impl Iterator<Item = (u32, u32)> {
    let mut x: u64 = 12345;
    (0..200).map(move |_| {
        x = x.wrapping_mul(6_364_136_223_846_793_005).wrapping_add(1_442_695_040_888_963_407);
        #[allow(clippy::cast_possible_truncation, reason = "below 560")]
        (3765 + ((x >> 13) % 560) as u32, 1446 + ((x >> 33) % 300) as u32)
    })
}

#[test]
fn every_page_a_frame_draws_from_reaches_the_renderer_while_the_window_is_resized() {
    // (the sizes' glyphs fill the atlas's 4 pages, then the page drawn from longest ago is evicted: the frame that
    //  evicts one hands over its new page and what its paint drew on the others)
    let mut u = Ui::new();
    menu_text(&mut u);
    let mut gpu = PageCopies::default();
    let idle = Input::default();
    for (w, h) in dragged_sizes() {
        if let Some(f) = u.core.tick(&idle, w, h) {
            gpu.take(&f, &u.core.atlas, &format!("{w}x{h}"));
        }
    }
    assert!(u.core.atlas.stats().evictions > 0, "the sizes filled the atlas");
}

#[test]
fn a_window_dragged_to_many_sizes_keeps_every_letter() {
    // (the old sizes' glyphs fill every page; the newest size's land in what room each page has left, so each page
    //  holds a glyph of this frame and none can be evicted: a glyph needing a new shelf finds no room, every frame)
    let mut u = Ui::new();
    menu_text(&mut u);
    let idle = Input::default();
    let want = glyph_quads(&u.core.tick(&idle, 3765, 1446).expect("the first frame"));
    assert!(want > 150, "the text has its glyphs: {want}");
    let mut drawn = want;
    for (w, h) in dragged_sizes() {
        // (the resize's frame, then the next present at that size)
        for _ in 0..2 {
            if let Some(f) = u.core.tick(&idle, w, h) {
                drawn = glyph_quads(&f);
            }
        }
        assert_eq!(drawn, want, "at {w}x{h}, glyphs drawn ({:?})", u.core.atlas.stats());
    }
}

#[test]
fn the_menus_tab_titles_keep_their_page_while_other_text_fills_the_atlas() {
    // (the hosted page's top Tabs' titles are drawn in its host's banner, a list of their own: while the page is kept,
    //  another mod's HUD text drawn at a new size each frame fills the atlas, and the page drawn from longest ago is
    //  evicted)
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Box", null],
        ["create", 2, "Tabs", {"titles": ["Graphics", "Display", "Audio", "Controls", "Game", "Mods"]}],
        ["create", 3, "Pressable", null], ["insert", 1, 2, 0], ["insert", 2, 3, 0], ["mount", 1, "settings", null]]));
    let mut other = Shadow::default();
    let mut hud = |u: &mut Ui, b: Value| {
        let changes = other.commit(&b, ALL, &|_| Ok(())).expect("a batch the main thread keeps");
        u.core.apply(Msg::Batch { mod_serial: 2, id: Arc::from("other"), name: Arc::from("Other"), changes });
    };
    hud(
        &mut u,
        json!([["style", 1, {"fontSize": 30}], ["create", 1, "Text", {"style": 1}],
            ["text", 1, "Skip title screen, Original resolution"], ["mount", 1, "hud", null]]),
    );
    let host = Some(Host {
        rect: [100.0, 100.0, 900.0, 700.0],
        mod_id: "test".into(),
        surface: 1,
        bar: Some([0.0, 0.0, 1920.0, 80.0]),
        fallback: None,
        unhosted: None,
        hint_bar: 0.0,
        lift: false,
        action: None,
        density: 1.0,
    });
    let menu = Input { flags: flag::MENU_OPEN | flag::HOSTED, host, ..Input::default() };
    let mut gpu = PageCopies::default();
    let f = u.tick(&menu).expect("the first frame");
    assert!(f.roots.iter().any(|g| g.kind == root::HOSTED_BAR && g.count > 0), "the titles in the banner");
    gpu.take(&f, &u.core.atlas, "the first frame");
    let paints = u.core.work.paints;
    for i in 0..300u32 {
        let size = 30.0 + f64::from(i) * 0.25;
        hud(&mut u, json!([["style", 2 + i, {"fontSize": size}], ["set", 1, {"style": 2 + i}]]));
        if let Some(f) = u.tick(&menu) {
            gpu.take(&f, &u.core.atlas, &format!("the HUD text at {size} px"));
        }
    }
    assert!(u.core.atlas.stats().evictions > 0, "the HUD's sizes filled the atlas");
    assert!(u.core.work.paints - paints < 400, "the menu's page kept, not painted each frame");
}

#[test]
fn a_root_whose_only_glyph_found_no_room_is_drawn_again_after_the_repack() {
    // (another mod's root of one letter, painted after the menu in the frame that has no room: its glyph skipped, its
    //  list samples no page, so a repack that paints again only the lists of the pages it let go leaves it blank)
    let mut u = Ui::new();
    menu_text(&mut u);
    let mut other = Shadow::default();
    let changes = other
        .commit(
            &json!([["style", 1, {"fontSize": 48}], ["create", 1, "Text", {"style": 1}], ["text", 1, "o"],
                ["mount", 1, "hud", null]]),
            ALL,
            &|_| Ok(()),
        )
        .expect("a batch the main thread keeps");
    u.core.apply(Msg::Batch { mod_serial: 2, id: Arc::from("other"), name: Arc::from("Other"), changes });
    let idle = Input::default();
    let want = glyph_quads(&u.core.tick(&idle, 3765, 1446).expect("the first frame"));
    let mut drawn = want;
    for (w, h) in dragged_sizes() {
        for _ in 0..2 {
            if let Some(f) = u.core.tick(&idle, w, h) {
                drawn = glyph_quads(&f);
            }
        }
        assert_eq!(drawn, want, "at {w}x{h}, glyphs drawn ({:?})", u.core.atlas.stats());
    }
}

/// Six of these differently sized A's fit on a page at 6x (three to a shelf, two shelves), drawn in their order: the
/// larger `i`, the smaller the A (about 326 x 359 texels), so a shelf one makes takes those after it (a shelf takes no
/// glyph taller than itself: with the sizes growing, each new height made a shelf of its own, and four filled a page).
fn atlas_letters(id: u32, sizes: impl IntoIterator<Item = u32>) -> Value {
    let commands: Vec<_> = sizes
        .into_iter()
        .map(|i| json!(["text", 0, 0, "A", "ink", 89.0 + (18.0 - f64::from(i)) / 16.0, "start", false, null]))
        .collect();
    json!(["draw", id, commands])
}

fn atlas_ui(pages: usize) -> Ui {
    let mut u = Ui::new();
    u.core.fonts.set_system_auto(false);
    u.core.atlas = Atlas::with_pages(pages, 1);
    u.commit(json!([["style", 1, {"size": {"width": 100, "height": 120},
        "exit": {"opacity": 0, "duration": 1, "easing": "linear"}}]]));
    u
}

fn atlas_tick(u: &mut Ui, dt: f32) -> Option<Frame> {
    u.core.tick(&at(dt), 11520, 6480)
}

#[test]
fn idle_ticks_bring_a_repack_due_and_restore_the_missing_glyph() {
    let mut u = atlas_ui(1);
    u.commit(json!([["create", 1, "Canvas", {"style": 1}], ["mount", 1, "hud", null], atlas_letters(1, 0..6)]));
    assert_eq!(glyph_quads(&atlas_tick(&mut u, 0.0).unwrap()), 6);

    u.commit(json!([atlas_letters(1, std::iter::once(0).chain(6..12))]));
    assert_eq!(glyph_quads(&atlas_tick(&mut u, 0.0).unwrap()), 1, "the old sizes hold the page");
    assert_eq!(glyph_quads(&atlas_tick(&mut u, 0.0).unwrap()), 6, "the repack still has one glyph too many");
    assert_eq!(u.core.atlas.stats().repacks, 1);

    u.commit(json!([atlas_letters(1, [0, 11])]));
    assert_eq!(glyph_quads(&atlas_tick(&mut u, 0.0).unwrap()), 1, "the retry is queued during cooldown");
    for _ in 0..crate::atlas::REPACK_GAP - 2 {
        assert!(atlas_tick(&mut u, 0.0).is_none(), "the cooldown emits no frames");
    }
    let recovered = atlas_tick(&mut u, 0.0).expect("the retry becomes due on an idle tick");
    assert_eq!(glyph_quads(&recovered), 2);
    assert_eq!(u.core.atlas.stats().repacks, 2);
}

fn full_atlas_with_two_roots() -> (Ui, PageCopies, u32) {
    let mut u = atlas_ui(2);
    u.commit(json!([["create", 1, "Canvas", {"style": 1}], ["mount", 1, "hud", null], atlas_letters(1, 0..6),
        ["create", 2, "Canvas", {"style": 1}], ["mount", 2, "hud", null], atlas_letters(2, 6..12)]));
    let first = atlas_tick(&mut u, 0.0).unwrap();
    assert_eq!(glyph_quads(&first), 12);
    assert_eq!(first.pages.len(), 2);
    let held = pages_of(&u.core.roots[&(1, 1)].painted).next().unwrap();
    let mut gpu = PageCopies::default();
    gpu.take(&first, &u.core.atlas, "the full atlas");
    (u, gpu, held)
}

#[test]
fn a_partial_repack_waits_for_a_fading_roots_page_and_retries_as_it_ends() {
    let (mut u, mut gpu, held) = full_atlas_with_two_roots();
    u.commit(json!([["unmount", 1], ["remove", 1], atlas_letters(2, std::iter::once(6).chain(12..18))]));
    let missed = atlas_tick(&mut u, 0.0).unwrap();
    assert_eq!(glyph_quads(&missed), 7, "six fading glyphs and one glyph from the live root");
    gpu.take(&missed, &u.core.atlas, "the exit starts");
    let partial = atlas_tick(&mut u, 0.25).unwrap();
    gpu.take(&partial, &u.core.atlas, "the partial repack");
    assert_eq!(partial.dropped_pages.len(), 1);
    assert!(!partial.dropped_pages.contains(&held), "the exit still samples its page");
    assert_eq!(glyph_quads(&partial), 12, "one live glyph still has no room");
    assert_eq!(u.core.atlas.stats().repacks, 1);

    let fading = atlas_tick(&mut u, 0.25).unwrap();
    gpu.take(&fading, &u.core.atlas, "the exit continues");
    assert!(fading.dropped_pages.is_empty());
    assert_eq!(glyph_quads(&fading), 12);
    let recovered = atlas_tick(&mut u, 0.5).unwrap();
    gpu.take(&recovered, &u.core.atlas, "the first frame after the exit");
    assert!(recovered.dropped_pages.contains(&held));
    assert_eq!(glyph_quads(&recovered), 7, "all the live glyphs as soon as the exit ends");
    assert_eq!(u.core.atlas.stats().repacks, 2);
}

#[test]
fn a_partial_repack_retries_as_the_exit_ends_though_its_held_page_has_a_glyph_no_list_draws() {
    let (mut u, mut gpu, held) = full_atlas_with_two_roots();
    // (root 1 lets one of its A's go: still on the page the exit will hold, drawn by no list)
    u.commit(json!([atlas_letters(1, 0..5)]));
    let fewer = atlas_tick(&mut u, 0.0).unwrap();
    gpu.take(&fewer, &u.core.atlas, "root 1 draws five");
    assert_eq!(glyph_quads(&fewer), 11);
    u.commit(json!([["unmount", 1], ["remove", 1], atlas_letters(2, std::iter::once(6).chain(12..18))]));
    let missed = atlas_tick(&mut u, 0.0).unwrap();
    gpu.take(&missed, &u.core.atlas, "the exit starts");
    assert_eq!(glyph_quads(&missed), 6, "five fading glyphs and one glyph from the live root");
    let partial = atlas_tick(&mut u, 0.25).unwrap();
    gpu.take(&partial, &u.core.atlas, "the partial repack");
    assert!(!partial.dropped_pages.contains(&held), "the exit still samples its page");
    assert_eq!(glyph_quads(&partial), 11, "one live glyph still has no room");

    let fading = atlas_tick(&mut u, 0.25).unwrap();
    gpu.take(&fading, &u.core.atlas, "the exit continues");
    assert!(fading.dropped_pages.is_empty());
    // (a glyph no list draws on the held page: the miss is the exit's, not text overflowing the atlas, so the retry
    //  comes as the exit ends and not REPACK_GAP ticks later)
    let recovered = atlas_tick(&mut u, 0.5).unwrap();
    gpu.take(&recovered, &u.core.atlas, "the first frame after the exit");
    assert!(recovered.dropped_pages.contains(&held));
    assert_eq!(glyph_quads(&recovered), 7, "all the live glyphs as soon as the exit ends");
    assert_eq!(u.core.atlas.stats().repacks, 2);
}

#[test]
fn a_first_miss_with_every_resident_glyph_drawn_retries_when_the_exit_ends() {
    let (mut u, mut gpu, held) = full_atlas_with_two_roots();
    u.commit(json!([["unmount", 1], ["remove", 1], atlas_letters(2, 6..13)]));
    let missed = atlas_tick(&mut u, 0.0).unwrap();
    gpu.take(&missed, &u.core.atlas, "the exit starts");
    assert_eq!(glyph_quads(&missed), 12, "every resident glyph is still drawn");
    assert_eq!(u.core.atlas.stats().skipped, 1);

    let fading = atlas_tick(&mut u, 0.5).unwrap();
    gpu.take(&fading, &u.core.atlas, "the exit continues");
    assert!(fading.dropped_pages.is_empty());
    assert_eq!(glyph_quads(&fading), 12);
    assert_eq!(u.core.atlas.stats().repacks, 0);

    let recovered = atlas_tick(&mut u, 0.5).unwrap();
    gpu.take(&recovered, &u.core.atlas, "the first frame after the exit");
    assert!(recovered.dropped_pages.contains(&held));
    assert_eq!(glyph_quads(&recovered), 7, "the missing live glyph returns without another edit");
    assert_eq!(u.core.atlas.stats().repacks, 1);
}

#[test]
fn a_capacity_miss_does_not_repack_glyphs_drawn_by_a_later_or_cached_root() {
    let mut u = atlas_ui(1);
    u.commit(json!([["create", 1, "Canvas", {"style": 1}], ["mount", 1, "hud", null], atlas_letters(1, [0]),
        ["create", 2, "Canvas", {"style": 1}], ["mount", 2, "hud", null], atlas_letters(2, 1..6)]));
    assert_eq!(glyph_quads(&atlas_tick(&mut u, 0.0).unwrap()), 6);
    let paints = u.core.work.paints;

    u.commit(json!([atlas_letters(1, [0, 6])]));
    u.core.roots.get_mut(&(1, 2)).unwrap().repaint = true;
    assert_eq!(glyph_quads(&atlas_tick(&mut u, 0.0).unwrap()), 6);
    assert_eq!(u.core.work.paints, paints + 2, "the later root paints in the same frame as the miss");
    assert_eq!(u.core.atlas.stats().skipped, 1);
    assert!(atlas_tick(&mut u, 0.0).is_none(), "the later root used every other resident glyph");

    u.commit(json!([atlas_letters(1, [0, 7])]));
    assert_eq!(glyph_quads(&atlas_tick(&mut u, 0.0).unwrap()), 6);
    assert_eq!(u.core.work.paints, paints + 3, "the later root kept its cached list");
    assert_eq!(u.core.atlas.stats().skipped, 2);
    assert!(atlas_tick(&mut u, 0.0).is_none(), "the cached list also uses every other resident glyph");
}

/// A batch of another mod's (`mod_serial`, its own `shadow`: ids are a mod's own).
fn commit_mod(u: &mut Ui, shadow: &mut Shadow, mod_serial: u32, b: Value) {
    let changes = shadow.commit(&b, ALL, &|_| Ok(())).expect("a batch the main thread keeps");
    u.core.apply(Msg::Batch { mod_serial, id: Arc::from("other"), name: Arc::from("Other"), changes });
}

#[test]
fn a_miss_with_every_resident_glyph_drawn_recovers_when_another_mods_root_goes_at_once() {
    // (a mod that stops takes its roots at once, with no exit: the root that missed a glyph keeps its list, so no glyph
    //  is looked up again; the miss itself has to bring the repack once the room is there)
    let mut u = atlas_ui(1);
    let mut other = Shadow::default();
    u.commit(json!([["create", 1, "Canvas", {"style": 1}], ["mount", 1, "hud", null], atlas_letters(1, [0])]));
    let five = json!([["style", 1, {"size": {"width": 100, "height": 120}}],
        ["create", 1, "Canvas", {"style": 1}], ["mount", 1, "hud", null], atlas_letters(1, 1..6)]);
    commit_mod(&mut u, &mut other, 2, five);
    assert_eq!(glyph_quads(&atlas_tick(&mut u, 0.0).unwrap()), 6);

    u.commit(json!([atlas_letters(1, [0, 6])]));
    assert_eq!(glyph_quads(&atlas_tick(&mut u, 0.0).unwrap()), 6, "the other mod's list draws the rest of the page");
    assert_eq!(u.core.atlas.stats().skipped, 1);
    assert!(atlas_tick(&mut u, 0.0).is_none(), "every resident glyph drawn: nothing to repack while it stays");

    u.core.apply(Msg::Gone(2));
    let gone = atlas_tick(&mut u, 0.0).expect("a frame for the mod gone");
    assert_eq!(glyph_quads(&gone), 1, "root 1's list as it was painted, one A short");
    let recovered = atlas_tick(&mut u, 0.0).expect("the repack its room brings");
    assert_eq!(glyph_quads(&recovered), 2, "both of root 1's A's, at the same window size");
    assert_eq!(u.core.atlas.stats().repacks, 1);
    assert!(atlas_tick(&mut u, 0.0).is_none(), "then idle");
}

#[test]
fn a_list_short_of_a_glyph_repacks_nothing_while_its_own_glyphs_fill_the_page_nor_once_painted_with_room() {
    // (the root that missed waits for room; frames that change nothing of the atlas's room repack nothing; painted
    //  again with every glyph in, its miss is over, though old glyphs now hold room)
    let mut u = atlas_ui(1);
    u.commit(json!([["create", 1, "Canvas", {"style": 1}], ["mount", 1, "hud", null], atlas_letters(1, 0..7),
        ["create", 2, "Box", null], ["mount", 2, "hud", null]]));
    assert_eq!(glyph_quads(&atlas_tick(&mut u, 0.0).unwrap()), 6);
    assert_eq!(u.core.atlas.stats().skipped, 1);
    for i in 0..3 {
        u.core.roots.get_mut(&(1, 2)).unwrap().repaint = true;
        assert_eq!(glyph_quads(&atlas_tick(&mut u, 0.0).expect("another root's frame")), 6, "frame {i}");
    }
    assert!(atlas_tick(&mut u, 0.0).is_none());
    assert_eq!(u.core.atlas.stats().repacks, 0, "its own glyphs fill the page");

    u.commit(json!([atlas_letters(1, [0])]));
    assert_eq!(glyph_quads(&atlas_tick(&mut u, 0.0).unwrap()), 1);
    assert!(atlas_tick(&mut u, 0.0).is_none(), "nothing short: the five old A's wait for a miss");
    assert_eq!(u.core.atlas.stats().repacks, 0);
}

#[test]
fn text_changing_beside_a_list_the_atlas_cannot_hold_brings_no_repack_that_gives_no_list_its_glyphs() {
    // (root 1 lacks twelve A's of room; root 2's one A takes a new size each frame, leaving its old one not drawn: room
    //  for one A, less than the lists lack and less than an eighth of the two pages, so a repack would give neither
    //  list its A's, every REPACK_GAP ticks while the text changes)
    let mut u = atlas_ui(2);
    u.commit(json!([["create", 2, "Canvas", {"style": 1}], ["mount", 2, "hud", null], atlas_letters(2, [0])]));
    assert_eq!(glyph_quads(&atlas_tick(&mut u, 0.0).unwrap()), 1);
    u.commit(json!([["create", 1, "Canvas", {"style": 1}], ["mount", 1, "hud", null], atlas_letters(1, 1..24)]));
    assert_eq!(glyph_quads(&atlas_tick(&mut u, 0.0).unwrap()), 12, "eleven of root 1's 23 A's beside root 2's");
    assert_eq!(u.core.atlas.stats().skipped, 12);
    let gap = u32::try_from(crate::atlas::REPACK_GAP).unwrap();
    for i in 24..24 + 3 * gap {
        u.commit(json!([atlas_letters(2, [i])]));
        let f = atlas_tick(&mut u, 0.0).expect("root 2's frame");
        assert_eq!(glyph_quads(&f), 11, "root 1's eleven; root 2's A of size {i} finds no room");
    }
    assert_eq!(u.core.atlas.stats().repacks, 0);
    assert!(atlas_tick(&mut u, 0.0).is_none(), "then idle");
}

#[test]
fn a_glyph_a_list_draws_twice_and_has_no_room_for_is_lacked_once() {
    // (root 1 keeps five of its six A's and draws a smaller one twice: the sixth, not drawn, holds room for one of it,
    //  less than an eighth of the page; counted twice, the A lacked more room than that, and no repack came)
    let mut u = atlas_ui(1);
    u.commit(json!([["create", 1, "Canvas", {"style": 1}], ["mount", 1, "hud", null], atlas_letters(1, 0..6)]));
    assert_eq!(glyph_quads(&atlas_tick(&mut u, 0.0).unwrap()), 6);
    u.commit(json!([atlas_letters(1, (0..5).chain([6, 6]))]));
    assert_eq!(glyph_quads(&atlas_tick(&mut u, 0.0).unwrap()), 5, "the new A has no room");
    assert_eq!(u.core.atlas.stats().skipped, 2);
    let recovered = atlas_tick(&mut u, 0.0).expect("the repack");
    assert_eq!(glyph_quads(&recovered), 7, "the five A's, and the new one twice");
    assert_eq!(u.core.atlas.stats().repacks, 1);
    assert!(atlas_tick(&mut u, 0.0).is_none(), "then idle");
}

#[test]
fn a_retry_queued_in_the_cooldown_is_dropped_once_no_list_lacks_room() {
    // (the retry the cooldown holds back: root 1 then draws only an A on the page, so nothing lacks room, and the
    //  cooldown's end brings no repack and no frame)
    let mut u = atlas_ui(1);
    u.commit(json!([["create", 1, "Canvas", {"style": 1}], ["mount", 1, "hud", null], atlas_letters(1, 0..6)]));
    assert_eq!(glyph_quads(&atlas_tick(&mut u, 0.0).unwrap()), 6);
    u.commit(json!([atlas_letters(1, std::iter::once(0).chain(6..12))]));
    assert_eq!(glyph_quads(&atlas_tick(&mut u, 0.0).unwrap()), 1, "the old sizes hold the page");
    assert_eq!(glyph_quads(&atlas_tick(&mut u, 0.0).unwrap()), 6, "the repack still has one glyph too many");
    u.commit(json!([atlas_letters(1, [0, 11])]));
    assert_eq!(glyph_quads(&atlas_tick(&mut u, 0.0).unwrap()), 1, "the retry is queued during cooldown");
    u.commit(json!([atlas_letters(1, [0])]));
    assert_eq!(glyph_quads(&atlas_tick(&mut u, 0.0).unwrap()), 1, "an A on the page: nothing lacks room");
    for _ in 0..2 * crate::atlas::REPACK_GAP {
        assert!(atlas_tick(&mut u, 0.0).is_none(), "no repack, no frame");
    }
    assert_eq!(u.core.atlas.stats().repacks, 1);
}

#[test]
fn a_pad_keybind_keeps_the_let_gos_between_two_ticks() {
    // (presents the UI did not take yet are merged into one tick: Left, nothing, Right was dpadLeft+dpadRight)
    const A: u32 = 1;
    const B: u32 = 1 << 1;
    const L: u32 = 1 << 4;
    const R: u32 = 1 << 5;
    const LEFT: u32 = 1 << 12;
    const UP: u32 = 1 << 13;
    const RIGHT: u32 = 1 << 14;
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W"}], ["style", 91, {"size": {"width": 540, "height": 60}}],
        ["create", 2, "Keybind", {"style": 91, "onChange": true, "pad": true}],
        ["insert", 1, 2, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    let changes = |u: &mut Ui| -> Vec<Payload> {
        u.core.take_events().into_iter().filter(|e| e.node == 2 && e.kind == Ev::Change).map(|e| e.payload).collect()
    };
    let pad = |pad: u32| Input { pad, flags: flag::PAD, ..Input::default() };
    let merged = |presents: &[u32]| {
        presents.iter().skip(1).fold(pad(presents[0]), |earlier, &p| {
            let mut now = pad(p);
            now.absorb(earlier);
            now
        })
    };
    let listen = |u: &mut Ui| {
        u.tick(&Input { nav: navb::CONFIRM, ..pad(A) });
        u.tick(&pad(0));
        assert!(u.core.output().flags & out::LISTENS_PAD != 0, "listening");
    };
    listen(&mut u);
    let m = merged(&[LEFT, 0, RIGHT]);
    assert_eq!((m.pad, m.pad_trail.iter().collect::<Vec<_>>()), (RIGHT, vec![LEFT, 0]));
    u.tick(&m);
    assert_eq!(changes(&mut u), [Payload::Text("dpadLeft".into())], "Left let go ended it: Right came after");
    u.tick(&pad(0));
    // (several let-gos in one tick: R let go first does not end L+R; then all let go, then Up)
    listen(&mut u);
    u.tick(&merged(&[L | R, R, 0, UP]));
    assert_eq!(changes(&mut u), [Payload::Text("l+r".into())], "ended at the let-go of both, before Up");
    u.tick(&pad(0));
    // (the A that started it let go in the same tick as two taps: the first tap is the button)
    u.tick(&Input { nav: navb::CONFIRM, ..pad(A) });
    u.tick(&merged(&[A, 0, LEFT, 0, RIGHT, 0, UP]));
    assert_eq!(changes(&mut u), [Payload::Text("dpadLeft".into())]);
    u.tick(&pad(0));
    // (a tap between two ticks is still taken)
    listen(&mut u);
    u.tick(&merged(&[B, 0]));
    assert_eq!(changes(&mut u), [Payload::Text("b".into())]);
    // (L, L+R, R, nothing: one chord, let go one button at a time)
    listen(&mut u);
    u.tick(&merged(&[L, L | R, R, 0]));
    assert_eq!(changes(&mut u), [Payload::Text("l+r".into())]);
    // (nothing let go: one chord held, as before)
    listen(&mut u);
    u.tick(&merged(&[L, L | R]));
    u.tick(&pad(0));
    assert_eq!(changes(&mut u), [Payload::Text("l+r".into())]);
    // (the game's window no longer in front: what was held is not let go, nothing is kept)
    listen(&mut u);
    u.tick(&pad(L));
    u.tick(&Input { pad_lost: true, ..pad(0) });
    assert_eq!(changes(&mut u), [], "no chord from a lost front");
    assert!(u.core.output().flags & out::LISTENS == 0, "it stopped");
    // (the trail keeps its first changes; past them, the newest last)
    let mut t = crate::input::PadTrail::default();
    for p in 1..=20 {
        t.push(p);
        t.push(p);
    }
    let kept: Vec<u32> = t.iter().collect();
    assert_eq!(kept.len(), crate::input::PadTrail::N);
    assert_eq!((kept[0], kept[14], kept[15]), (1, 15, 20));
}

/// A pad Keybind of one input (`pad: "one"`, a game control's): it takes the controller's own input, whatever is bound
/// to it, by its place's name; the first pressed, not a chord, and one tapped between two ticks too.
#[test]
fn a_pad_keybind_of_one_input_takes_the_controllers_own_input_by_its_place() {
    const EAST: u32 = 1 << 1;
    const L: u32 = 1 << 9;
    const GL: u32 = 1 << 18;
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W"}], ["style", 91, {"size": {"width": 540, "height": 60}}],
        ["create", 2, "Keybind", {"style": 91, "onChange": true, "pad": "one"}], ["insert", 1, 2, 0],
        ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    let changes = |u: &mut Ui| -> Vec<Payload> {
        u.core.take_events().into_iter().filter(|e| e.node == 2 && e.kind == Ev::Change).map(|e| e.payload).collect()
    };
    let listens = |u: &mut Ui| u.core.output().flags & out::LISTENS_PAD != 0;
    // (`pad`: the Switch's control the input presses, none for GL)
    let held = |inputs: u32, nav: u32| Input {
        inputs,
        pad: u32::from(inputs & EAST != 0),
        nav,
        flags: flag::PAD,
        ..Input::default()
    };
    u.tick(&held(EAST, navb::CONFIRM));
    assert!(listens(&mut u), "listening, A still held");
    u.tick(&held(0, 0));
    assert_eq!(changes(&mut u), [], "the A that started it is not taken");
    u.tick(&held(L, 0));
    u.tick(&held(L | GL, 0));
    u.tick(&held(GL, 0));
    assert!(listens(&mut u), "one of them still held");
    u.tick(&held(0, 0));
    assert_eq!(changes(&mut u), [Payload::Text("l".into())], "the first pressed alone");
    assert!(!listens(&mut u));
    // (GL, which presses nothing on the Switch, tapped in a present the UI's thread did not take)
    u.tick(&held(EAST, navb::CONFIRM));
    u.tick(&held(0, 0));
    let mut now = held(0, 0);
    now.absorb(held(GL, 0));
    u.tick(&now);
    assert_eq!(changes(&mut u), [Payload::Text("gl".into())]);
    u.tick(&held(EAST, navb::CONFIRM));
    u.tick(&held(0, 0));
    u.tick(&held(EAST, navb::BACK));
    u.tick(&held(0, 0));
    assert_eq!(changes(&mut u), [Payload::Text("east".into())], "by its place, not by the A it is");
}

/// A pad Keybind with nothing pressed for five seconds stops by itself, with no change: a controller's way out, every
/// button of its own being one to take. A button held is no quiet, the A that started it neither.
#[test]
fn a_pad_keybind_left_alone_for_five_seconds_stops_with_no_change() {
    const EAST: u32 = 1 << 1;
    const GL: u32 = 1 << 18;
    const S: i64 = 1_000_000_000;
    for pad in [json!("one"), json!(true)] {
        let mut u = Ui::new();
        u.commit(
            json!([["create", 1, "Window", {"title": "W"}], ["style", 91, {"size": {"width": 540, "height": 60}}],
            ["create", 2, "Keybind", {"style": 91, "onChange": true, "pad": pad}], ["insert", 1, 2, 0],
            ["mount", 1, "window", {"focus": true}]]),
        );
        u.tick(&Input::default());
        let changes =
            |u: &mut Ui| u.core.take_events().into_iter().filter(|e| e.node == 2 && e.kind == Ev::Change).count();
        let listens = |u: &mut Ui| u.core.output().flags & out::LISTENS_PAD != 0;
        let at = |inputs: u32, now_ns: i64| Input {
            inputs,
            pad: u32::from(inputs != 0),
            now_ns,
            flags: flag::PAD,
            ..Input::default()
        };
        u.tick(&Input { nav: navb::CONFIRM, ..at(EAST, S) });
        u.tick(&at(EAST, 8 * S));
        assert!(listens(&mut u), "{pad}: the A that started it held seven seconds");
        u.tick(&at(0, 9 * S));
        u.tick(&at(0, 13 * S));
        assert!(listens(&mut u), "{pad}: four seconds of nothing");
        u.tick(&at(0, 14 * S));
        assert!(!listens(&mut u), "{pad}: five: it stopped");
        assert_eq!(changes(&mut u), 0, "{pad}: with no change");
        // (begun again, the time counts anew, and a button held is no quiet)
        u.tick(&Input { nav: navb::CONFIRM, ..at(EAST, 20 * S) });
        u.tick(&at(0, 21 * S));
        u.tick(&at(0, 25 * S));
        u.tick(&at(GL, 25 * S + 1));
        u.tick(&at(GL, 40 * S));
        assert!(listens(&mut u), "{pad}: held");
        u.tick(&at(0, 41 * S));
        assert_eq!(changes(&mut u), 1, "{pad}: and taken once let go");
    }
}

/// A pad Keybind (`pad`: a keybind setting's second field in the Mods tab) takes the controller's buttons, never a key
/// (the setting's check refuses a key's name as a `pad`: "\"pad\" is a button's name"). The controls pressed while it
/// listens are its chord, named in `PadButton`'s order once all are let go; the button held as it began (the A that
/// started it) is no part of it; the controller's moves do nothing meanwhile (B is a button to take). The keyboard's
/// Esc stops it, Delete clears it. A key Keybind still takes a key.
#[test]
fn a_pad_keybind_takes_a_chord_of_the_controllers_buttons_not_a_key() {
    const A: u32 = 1;
    const B: u32 = 1 << 1;
    const L: u32 = 1 << 4;
    const R: u32 = 1 << 5;
    const F2: u16 = 0x71;
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W"}], ["style", 91, {"size": {"width": 540, "height": 60}}],
        ["create", 2, "Keybind", {"style": 91, "onChange": true, "pad": true}],
        ["create", 3, "Keybind", {"style": 91, "onChange": true}],
        ["insert", 1, 2, 0], ["insert", 1, 3, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    let changes = |u: &mut Ui, node: u32| -> Vec<Payload> {
        u.core.take_events().into_iter().filter(|e| e.node == node && e.kind == Ev::Change).map(|e| e.payload).collect()
    };
    let listens = |u: &mut Ui| u.core.output().flags & out::LISTENS != 0;
    let pad = |pad: u32, nav: u32| Input { pad, nav, flags: flag::PAD, ..Input::default() };
    // (A pressed on it: it listens, the A still held)
    u.tick(&pad(A, navb::CONFIRM));
    assert!(listens(&mut u), "listening");
    u.tick(&Input { keys: vec![F2], nav: 0, pad: A, ..Input::default() });
    assert_eq!(changes(&mut u, 2), [], "a key is no button");
    assert!(listens(&mut u), "still listening after a key");
    // (L with the A still held, then R as the A is let go; L let go first: nothing until R is too)
    u.tick(&pad(A | L, navb::TAB_PREV));
    u.tick(&pad(L | R, navb::TAB_NEXT));
    u.tick(&pad(R, 0));
    assert_eq!(changes(&mut u, 2), [], "a button still held");
    assert!(listens(&mut u), "still listening while a button is held");
    u.tick(&pad(0, 0));
    assert_eq!(changes(&mut u, 2), [Payload::Text("l+r".into())], "the chord, without the A that started it");
    assert!(!listens(&mut u), "it has its chord");
    // (B, the Back button, is a button to take)
    u.tick(&pad(A, navb::CONFIRM));
    u.tick(&pad(0, 0));
    u.tick(&pad(B, navb::BACK));
    assert!(listens(&mut u), "B does not stop it");
    u.tick(&pad(0, 0));
    assert_eq!(changes(&mut u, 2), [Payload::Text("b".into())]);
    // (the keyboard's Esc stops it, Delete clears it)
    u.tick(&pad(A, navb::CONFIRM));
    u.tick(&Input { keys: vec![vk::ESCAPE], nav: navb::BACK, pad: A, ..Input::default() });
    assert!(!listens(&mut u), "Esc stops it");
    assert_eq!(changes(&mut u, 2), []);
    u.tick(&pad(0, 0));
    u.tick(&pad(A, navb::CONFIRM));
    u.tick(&Input { keys: vec![vk::DELETE], nav: navb::RESET, ..Input::default() });
    assert_eq!(changes(&mut u, 2), [Payload::Text(String::new())], "Delete clears it");
    // (a key Keybind, clicked: it takes a key as before)
    let r = u.core.hit((1, 3)).unwrap().rect;
    let p = [(r[0] + r[2]) * 0.5, (r[1] + r[3]) * 0.5];
    u.tick(&Input {
        pointer: p,
        pressed: button::LEFT,
        buttons: button::LEFT,
        flags: flag::POINTER_IN,
        ..Input::default()
    });
    u.tick(&Input { pointer: p, released: button::LEFT, flags: flag::POINTER_IN, ..Input::default() });
    assert!(listens(&mut u), "the key Keybind listens");
    u.tick(&Input { pointer: p, keys: vec![F2], flags: flag::POINTER_IN, ..Input::default() });
    assert_eq!(changes(&mut u, 3), [Payload::Text("F2".into())], "a key Keybind takes a key");
}

/// A mod's own page in the Mods tab (Longshot #4481): the hosted page (mod 1) has the tab bar (7) over a Scroll (8) with
/// a Slot; the Mods tab (mod 2) fills it with its Back (20), a Slot and a row under it (21); the mod (3) fills that one
/// with its Back (30) and `rows` rows from 100 on, each 60 high in a focusRow Box (1000 on), `gap` of nothing before the
/// last.
fn mods_own_page(u: &mut Ui, rows: u32, gap: u32) -> impl Fn(u32, &[u16]) -> Input + use<> {
    let column = json!({"flexDirection": "column", "size": {"width": "100%", "height": "100%"}});
    u.commit(json!([["style", 1, column], ["create", 1, "Box", {"style": 1}],
        ["create", 7, "Tabs", {"titles": ["One", "Two"], "selected": 0}],
        ["style", 2, {"flexDirection": "column", "size": {"width": "100%"}, "flexGrow": 1, "flexBasis": 0}],
        ["create", 8, "Scroll", {"style": 2}], ["create", 3, "Slot", {"name": "body"}],
        ["insert", 8, 3, 0], ["insert", 1, 7, 0], ["insert", 1, 8, 0], ["mount", 1, "settings", null]]));
    let mount = |u: &mut Ui, serial: u32, id: &str, b: Vec<Value>| {
        let changes = Shadow::default().commit(&Value::Array(b), ALL, &|_| Ok(())).unwrap();
        u.core.apply(Msg::Batch { mod_serial: serial, id: Arc::from(id), name: Arc::from(id), changes });
    };
    let styles = || {
        vec![
            json!(["style", 1, {"flexDirection": "column", "size": {"width": "100%"}, "flexShrink": 0}]),
            json!(["style", 2, {"size": {"width": 540, "height": 60}, "flexShrink": 0}]),
            json!(["style", 3, {"size": {"width": 540, "height": gap}, "flexShrink": 0}]),
            json!(["create", 5, "Box", {"style": 1}]),
        ]
    };
    let row = json!({"onPress": true, "style": 2});
    let back = json!({"onPress": true, "style": 2, "focusKey": "@back"});
    let mut b = styles();
    b.extend([
        json!(["create", 20, "Pressable", back]),
        json!(["create", 4, "Slot", {"name": "inner"}]),
        json!(["create", 21, "Pressable", row]),
        json!(["insert", 5, 20, 0]),
        json!(["insert", 5, 4, 0]),
        json!(["insert", 5, 21, 0]),
        json!(["mount", 5, "slot", {"hash": format!("{:x}", crate::ops::slot_hash("test", "body"))}]),
    ]);
    mount(u, 2, "mods-tab", b);
    let mut b = styles();
    b.extend([json!(["create", 30, "Pressable", back]), json!(["insert", 5, 30, 0])]);
    for i in 0..rows {
        if gap > 0 && i + 1 == rows {
            b.extend([json!(["create", 9, "Box", {"style": 3}]), json!(["insert", 5, 9, 0])]);
        }
        b.extend([
            json!(["create", 1000 + i, "Box", {"style": 2, "focusRow": true}]),
            json!(["create", 100 + i, "Pressable", row]),
            json!(["insert", 1000 + i, 100 + i, 0]),
            json!(["insert", 5, 1000 + i, 0]),
        ]);
    }
    b.push(json!(["mount", 5, "slot", {"hash": format!("{:x}", crate::ops::slot_hash("mods-tab", "inner"))}]));
    mount(u, 3, "filler", b);
    let host = Some(Host {
        rect: [100.0, 100.0, 900.0, 700.0],
        mod_id: "test".into(),
        surface: 1,
        bar: None,
        fallback: None,
        unhosted: None,
        hint_bar: 0.0,
        lift: false,
        action: None,
        density: 1.0,
    });
    let input = move |nav, keys: &[u16]| Input {
        nav,
        keys: keys.to_vec(),
        flags: flag::MENU_OPEN | flag::HOSTED,
        host: host.clone(),
        dt: 1.0,
        ..Input::default()
    };
    for _ in 0..4 {
        u.tick(&input(0, &[]));
    }
    input
}

/// `nav` pressed until the focus stays where it is (or 60 times): the controls it stopped at.
fn walk_page(u: &mut Ui, input: &impl Fn(u32, &[u16]) -> Input, nav: u32) -> Vec<(u32, u32)> {
    let mut seen: Vec<(u32, u32)> = Vec::new();
    for _ in 0..60 {
        u.tick(&input(nav, &[]));
        u.tick(&input(0, &[]));
        let Some(f) = u.core.focused().1.filter(|f| seen.last() != Some(f)) else { break };
        seen.push(f);
    }
    seen
}

#[test]
fn down_and_up_stop_at_every_row_of_a_mods_own_page_and_light_it() {
    let mut u = Ui::new();
    let input = mods_own_page(&mut u, 30, 0);
    u.core.set_focus(Some((3, 100)));
    u.tick(&input(0, &[]));
    let mut want: Vec<(u32, u32)> = (101..130).map(|i| (3, i)).collect();
    want.push((2, 21));
    assert_eq!(walk_page(&mut u, &input, navb::DOWN), want, "Down: every row, then the one under the page");
    let mut want: Vec<(u32, u32)> = (100..130).rev().map(|i| (3, i)).collect();
    want.extend([(3, 30), (2, 20), (1, 7)]);
    assert_eq!(walk_page(&mut u, &input, navb::UP), want, "Up: every row, both Backs, then the tab bar");
    // (the row with the focus is lit, on the mod's page as on the menu's)
    u.core.set_focus(Some((3, 110)));
    u.tick(&input(navb::DOWN, &[]));
    u.tick(&input(0, &[]));
    assert_eq!(u.core.lit_row(), Some((3, 1011)));
}

#[test]
fn a_row_past_a_long_gap_comes_before_the_tab_bar() {
    let mut u = Ui::new();
    let input = mods_own_page(&mut u, 4, 1500);
    u.core.set_focus(Some((3, 103)));
    for _ in 0..3 {
        u.tick(&input(0, &[]));
    }
    u.tick(&input(navb::UP, &[]));
    assert_eq!(u.core.focused().1, Some((3, 102)), "the row over the gap, not the tab bar over the view");
}

#[test]
fn page_down_goes_through_a_mods_own_page() {
    let mut u = Ui::new();
    let input = mods_own_page(&mut u, 30, 0);
    u.core.set_focus(Some((3, 100)));
    u.tick(&input(0, &[]));
    let mut last = 100;
    for _ in 0..2 {
        u.tick(&input(0, &[vk::NEXT]));
        u.tick(&input(0, &[]));
        let (serial, id) = u.core.focused().1.expect("a focus");
        assert!(serial == 3 && id > last && id < 130, "a view on in the mod's page: {serial} {id}, from {last}");
        last = id;
    }
}

/// A window with a Scroll (2) 130 high of `parts`, down the page: a control's id, height and focus key; a part with no
/// key is a long text's Box (no control).
fn paged_window(parts: &[(u32, f32, Option<&str>)]) -> Ui {
    let mut u = Ui::new();
    let mut b = vec![
        json!(["create", 1, "Window", {"title": "W", "onClose": true}]),
        json!(["style", 2, {"size": {"height": 130}, "flexShrink": 0}]),
        json!(["create", 2, "Scroll", {"style": 2}]),
        json!(["insert", 1, 2, 0]),
    ];
    for (id, height, key) in parts {
        b.push(json!(["style", id, {"size": {"height": height}, "flexShrink": 0}]));
        b.push(match key {
            Some(key) => json!(["create", id, "Pressable",
                {"onPress": true, "onReset": true, "style": id, "focusKey": key, "label": key}]),
            None => json!(["create", id, "Box", {"style": id}]),
        });
        b.push(json!(["insert", 2, id, 0]));
    }
    b.push(json!(["mount", 1, "window", {"focus": true}]));
    u.commit(Value::Array(b));
    press_still(&mut u, 0);
    u
}

/// `nav` pressed, and what scrolls at rest after it.
fn press_still(u: &mut Ui, nav: u32) {
    u.tick(&Input { nav, ..Input::default() });
    for _ in 0..4 {
        u.tick(&Input { dt: 0.5, ..Input::default() });
    }
}

/// Page Up or Page Down (`key`) pressed in a [`paged_window`]: the offset it goes to.
fn page_to(u: &mut Ui, key: u16) -> f32 {
    u.tick(&Input { keys: vec![key], ..Input::default() });
    press_still(u, 0);
    u.core.scroll_of((1, 2)).0
}

/// Whether control `id` of a [`paged_window`] shows.
fn on_view(u: &Ui, id: u32) -> bool {
    let v = u.core.hit((1, id)).expect("a control").visible;
    v[3] - v[1] > 25.0
}

/// The keys that act on the control with the focus do nothing, and nothing says what it is.
fn nothing_to_press(u: &mut Ui, case: &str) {
    let (focus, at) = (u.core.focused().1, u.core.scroll_of((1, 2)).0);
    let o = u.core.output();
    assert_eq!((o.label, o.focus, u.core.lit_row()), (None, None, None), "{case}: no control's name or light");
    u.core.take_events();
    for nav in [navb::CONFIRM, navb::RESET, navb::LEFT, navb::RIGHT] {
        press_still(u, nav);
        let acts = |e: &Event| matches!(e.kind, Ev::Press | Ev::Change | Ev::Reset | Ev::Focus);
        assert!(!u.core.take_events().iter().any(acts), "{case}: {nav} acts on a control out of view");
    }
    assert_eq!((u.core.focused().1, u.core.scroll_of((1, 2)).0), (focus, at), "{case}: nothing moves");
}

const NEAR: f32 = 2.0;

/// #4495: where only a long text shows, Page Down lights no control and no key acts on one out of view; Up and Down go on
/// from what shows, also while the page still eases there.
#[test]
fn page_down_into_a_long_text_leaves_no_unseen_control_to_press() {
    let parts = [(10, 60.0, Some("a")), (11, 400.0, None), (12, 60.0, Some("b"))];
    let mut u = paged_window(&parts);
    assert_eq!(u.core.focused().1, Some((1, 10)));
    let at = page_to(&mut u, vk::NEXT);
    assert!((at - 130.0).abs() < NEAR, "a view down: {at}");
    nothing_to_press(&mut u, "in the text");
    press_still(&mut u, navb::UP);
    assert_eq!(u.core.focused().1, Some((1, 10)), "Up: the control over the text");
    assert!(on_view(&u, 10), "scrolled back to");
    u.core.take_events();
    press_still(&mut u, navb::CONFIRM);
    assert!(u.core.take_events().iter().any(|e| e.node == 10 && e.kind == Ev::Press), "pressed, now it shows");
    for still in [true, false] {
        for (nav, to) in [(navb::DOWN, 12), (navb::UP, 10)] {
            let mut u = paged_window(&parts);
            page_to(&mut u, vk::NEXT);
            u.tick(&Input { keys: vec![vk::NEXT], ..Input::default() });
            if still {
                press_still(&mut u, 0);
            }
            press_still(&mut u, nav);
            assert_eq!(u.core.focused().1, Some((1, to)), "{nav}, at rest {still}");
            assert!(on_view(&u, to), "{nav}: scrolled to, at rest {still}");
        }
    }
}

/// #4495: at the end of a page that ends with a long text, and at the start of one that begins with it, no control out of
/// view takes the keys.
#[test]
fn a_long_text_at_a_pages_end_or_start_leaves_no_unseen_control_to_press() {
    let mut u = paged_window(&[(10, 60.0, Some("a")), (11, 60.0, Some("b")), (12, 400.0, None)]);
    for _ in 0..6 {
        page_to(&mut u, vk::NEXT);
    }
    let end = u.core.scroll_of((1, 2)).0;
    assert!((end - 390.0).abs() < NEAR, "the page's end: {end}");
    nothing_to_press(&mut u, "the end");
    press_still(&mut u, navb::DOWN);
    assert!((u.core.scroll_of((1, 2)).0 - end).abs() < NEAR, "Down finds none under it: the text stays");
    press_still(&mut u, navb::UP);
    assert_eq!(u.core.focused().1, Some((1, 11)), "Up: the nearest over it");
    assert!(on_view(&u, 11));

    let mut u = paged_window(&[(10, 400.0, None), (11, 60.0, Some("a")), (12, 60.0, Some("b"))]);
    for _ in 0..6 {
        page_to(&mut u, vk::PRIOR);
    }
    let top = u.core.scroll_of((1, 2)).0;
    assert!(top.abs() < NEAR, "the page's start: {top}");
    nothing_to_press(&mut u, "the start");
    press_still(&mut u, navb::DOWN);
    assert_eq!(u.core.focused().1, Some((1, 11)), "Down: the nearest under it");
    assert!(on_view(&u, 11));
}

/// #4495: a section's long text is gone through by a view, both ways, and the next section's title still comes to the top.
#[test]
fn page_keys_go_through_a_sections_long_text_by_a_view() {
    let mut u = paged_window(&[
        (10, 60.0, Some("@section:A")),
        (11, 60.0, Some("a")),
        (12, 400.0, None),
        (13, 60.0, Some("@section:B")),
        (14, 60.0, Some("b")),
        (15, 60.0, Some("c")),
        (16, 60.0, Some("d")),
    ]);
    for _ in 0..3 {
        page_to(&mut u, vk::PRIOR);
    }
    assert_eq!(u.core.focused().1, Some((1, 10)), "the page's first control");
    for want in [130.0, 260.0, 390.0, 520.0] {
        let at = page_to(&mut u, vk::NEXT);
        assert!((at - want).abs() < NEAR, "down: {at}, not {want}");
    }
    assert_eq!(u.core.focused().1, Some((1, 13)), "the next section's title, at the top");
    for want in [390.0, 260.0, 130.0, 0.0] {
        let at = page_to(&mut u, vk::PRIOR);
        assert!((at - want).abs() < NEAR, "up: {at}, not {want}");
    }
    assert_eq!(u.core.focused().1, Some((1, 10)), "the section's own title");
}

/// #4495: a page of sections that begins with a long text: Page Down goes through it from the top, to the first title.
#[test]
fn page_down_goes_through_a_long_text_over_the_first_section() {
    let mut u = paged_window(&[
        (10, 400.0, None),
        (11, 60.0, Some("@section:A")),
        (12, 60.0, Some("a")),
        (13, 60.0, Some("b")),
        (14, 60.0, Some("c")),
    ]);
    for _ in 0..6 {
        page_to(&mut u, vk::PRIOR);
    }
    let top = u.core.scroll_of((1, 2)).0;
    assert!(top.abs() < NEAR, "the page's top: {top}");
    for want in [130.0, 260.0, 390.0] {
        let at = page_to(&mut u, vk::NEXT);
        assert!((at - want).abs() < NEAR, "down: {at}, not {want}");
    }
    assert_eq!(u.core.focused().1, Some((1, 11)), "the first section's title, once it shows");
}

/// Sections with rows alone, or a text that fits the view, keep their stops: from title to title.
#[test]
fn page_keys_go_from_title_to_title_where_no_long_text_is() {
    let mut u = paged_window(&[
        (10, 60.0, Some("@section:A")),
        (11, 60.0, Some("a")),
        (12, 60.0, Some("b")),
        (13, 60.0, Some("c")),
        (14, 100.0, None),
        (15, 60.0, Some("@section:B")),
        (16, 120.0, None),
        (17, 60.0, Some("@section:C")),
        (18, 60.0, Some("d")),
        (19, 60.0, Some("e")),
    ]);
    press_still(&mut u, navb::UP);
    let stops: Vec<Option<Key>> = [vk::NEXT, vk::NEXT, vk::NEXT, vk::PRIOR, vk::PRIOR]
        .map(|key| {
            page_to(&mut u, key);
            u.core.focused().1
        })
        .to_vec();
    assert_eq!(stops, [15, 17, 19, 15, 10].map(|id| Some((1, id))));
}

/// #4495: a `focusEnter` row left behind by Page Down is left: Back is the window's, not the unseen row's.
#[test]
fn page_down_past_an_entered_row_leaves_it() {
    let mut u = paged_window(&[(10, 60.0, None), (11, 400.0, None)]);
    u.commit(json!([["set", 10, {"style": 10, "focusRow": true, "focusEnter": true}],
        ["style", 20, {"size": {"width": 50, "height": 50}}],
        ["create", 20, "Pressable", {"onPress": true, "style": 20}], ["insert", 10, 20, 0]]));
    press_still(&mut u, 0);
    u.core.set_focus(Some((1, 20)));
    press_still(&mut u, navb::CONFIRM);
    assert!(u.core.entered.is_some(), "entered");
    page_to(&mut u, vk::NEXT);
    u.core.take_events();
    press_still(&mut u, navb::BACK);
    assert!(u.core.take_events().iter().any(|e| e.kind == Ev::Close), "Back closes the window");
}

/// #4495: the controller's Y takes no item of a reorderable list paged out of view.
#[test]
fn the_controller_takes_no_item_paged_out_of_view() {
    let mut u = paged_window(&[(10, 60.0, None), (11, 400.0, None)]);
    u.commit(json!([["set", 10, {"style": 10, "onReorder": true, "onGrab": true}],
        ["style", 20, {"size": {"width": 200, "height": 28}}],
        ["create", 21, "Box", {"style": 20}], ["create", 22, "Box", {"style": 20}],
        ["create", 31, "Pressable", {"onPress": true, "style": 20}],
        ["create", 32, "Pressable", {"onPress": true, "style": 20}],
        ["insert", 21, 31, 0], ["insert", 22, 32, 0], ["insert", 10, 21, 0], ["insert", 10, 22, 0]]));
    press_still(&mut u, 0);
    u.core.set_focus(Some((1, 31)));
    let y = Input { nav: navb::COMPACT, flags: flag::PAD, ..Input::default() };
    page_to(&mut u, vk::NEXT);
    u.tick(&y);
    assert!(u.core.reorder_held().is_none(), "out of view");
    page_to(&mut u, vk::PRIOR);
    u.tick(&y);
    assert!(u.core.reorder_held().is_some(), "shown again");
}

/// #4495: a control that Page Down gives the focus to takes no key before it shows, the page still easing to it; after
/// that a wheel's scroll changes nothing about the keys, as with any other focus.
#[test]
fn no_key_acts_on_a_control_that_page_down_still_scrolls_to() {
    let mut u = paged_window(&[(10, 60.0, Some("a")), (11, 100.0, None), (12, 60.0, Some("b")), (13, 200.0, None)]);
    let acts = |u: &mut Ui| {
        let heard = u.core.take_events();
        heard.iter().any(|e| matches!(e.kind, Ev::Press | Ev::Reset))
    };
    u.tick(&Input { keys: vec![vk::NEXT], ..Input::default() });
    assert_eq!(u.core.focused().1, Some((1, 12)));
    u.core.take_events();
    for nav in [navb::CONFIRM, navb::RESET, navb::LEFT, navb::RIGHT] {
        u.tick(&Input { nav, dt: 0.001, ..Input::default() });
        assert!(!acts(&mut u), "{nav} before it shows");
        assert_eq!(u.core.focused().1, Some((1, 12)));
    }
    press_still(&mut u, 0);
    assert!(on_view(&u, 12));
    press_still(&mut u, navb::CONFIRM);
    assert!(acts(&mut u), "once it shows");
    u.core.ease_scroll((1, 2), 0.0);
    press_still(&mut u, 0);
    assert!(!on_view(&u, 12), "scrolled away as by the wheel");
    press_still(&mut u, navb::CONFIRM);
    assert!(acts(&mut u), "as with any other focus");
}

/// #4495: a List half in view takes the focus only where its selected row shows: Confirm presses that row.
#[test]
fn page_down_focuses_a_list_only_where_its_selected_row_shows() {
    for (selected, shown) in [(0, false), (3, true)] {
        let mut u = paged_window(&[(10, 60.0, Some("a")), (13, 150.0, None), (11, 400.0, None)]);
        u.commit(json!([["create", 20, "List", {"count": 5, "itemSize": 30, "selected": selected, "style": 21,
                "onPress": true, "onChange": true}],
            ["style", 21, {"size": {"width": "100%", "height": 150}}], ["insert", 13, 20, 0]]));
        press_still(&mut u, 0);
        page_to(&mut u, vk::NEXT);
        assert_eq!(u.core.focused().1, Some((1, if shown { 20 } else { 10 })), "row {selected}");
        u.core.take_events();
        press_still(&mut u, navb::CONFIRM);
        let pressed = u.core.take_events().iter().any(|e| e.node == 20 && e.kind == Ev::Press);
        assert_eq!(pressed, shown, "row {selected}");
    }
}

/// #4495: the rows of a List with a border start inside it: the selected one is looked for there.
#[test]
fn page_down_finds_the_selected_row_of_a_list_with_a_border() {
    let mut u = paged_window(&[(10, 60.0, Some("a")), (13, 210.0, None), (11, 400.0, None)]);
    u.commit(json!([["create", 20, "List", {"count": 5, "itemSize": 30, "selected": 0, "style": 21, "onPress": true,
            "onChange": true}],
        ["style", 21, {"size": {"width": "100%", "height": 210}, "border": {"top": 60}}], ["insert", 13, 20, 0]]));
    press_still(&mut u, 0);
    let at = page_to(&mut u, vk::NEXT);
    assert!((at - 130.0).abs() < NEAR, "{at}: its first row, from 120 to 150, is at the view's top");
    assert_eq!(u.core.focused().1, Some((1, 20)));
}

/// #4495: a page whose only control is a `List` is paged through its long text too.
#[test]
fn page_keys_page_a_text_whose_page_has_only_a_list() {
    let mut u = paged_window(&[(13, 60.0, None), (11, 400.0, None)]);
    u.commit(json!([["create", 20, "List", {"count": 2, "itemSize": 30, "style": 21, "onChange": true}],
        ["style", 21, {"size": {"width": "100%", "height": 60}}], ["insert", 13, 20, 0]]));
    press_still(&mut u, 0);
    u.core.set_focus(Some((1, 20)));
    for (key, want) in [(vk::NEXT, 130.0), (vk::NEXT, 260.0), (vk::PRIOR, 130.0), (vk::PRIOR, 0.0)] {
        let at = page_to(&mut u, key);
        assert!((at - want).abs() < NEAR, "{at}, not {want}");
    }
}

/// Whether the frame draws the focus's edge (`focus`, the theme's colour of it) round `r`.
fn edged(f: &Frame, focus: [f32; 4], r: [f32; 4]) -> bool {
    f.list.quads.iter().any(|q| {
        q.border[0] > 0.0
            && (0..3).all(|i| (q.border_color[i] - focus[i] * q.border_color[3] / focus[3].max(1e-3)).abs() < 0.02)
            && (0..4).all(|i| (q.rect[i] - r[i]).abs() < 0.5)
    })
}

/// #4495: a strip left of a control paged out of view isn't lit: no key acts on that control.
#[test]
fn a_strip_of_a_control_paged_out_of_view_is_not_lit() {
    let mut u = paged_window(&[(10, 100.0, None), (12, 40.0, Some("a")), (11, 400.0, None)]);
    u.core.set_focus_still((1, 12));
    u.core.ease_scroll((1, 2), 0.0);
    press_still(&mut u, 0);
    let focus = u.core.color("$focus").expect("the theme's focus colour");
    let lit = |u: &mut Ui| {
        let r = u.core.hit((1, 12)).expect("a control").rect;
        u.core.set_ring(false);
        u.core.set_ring(true);
        let f = u.tick(&Input::default()).expect("a frame");
        edged(&f, focus, r)
    };
    assert!(lit(&mut u), "in view: lit");
    page_to(&mut u, vk::NEXT);
    let v = u.core.hit((1, 12)).expect("a control").visible;
    assert!(v[3] - v[1] > 5.0, "a strip shows: {v:?}");
    assert!(!lit(&mut u), "the strip isn't");
    assert_eq!(u.core.lit_row(), None);
}

/// #4495: in the Insert menu, Y while the page still eases to a reorderable item neither takes it nor makes the menu
/// compact; where nothing is lit it is the bar's Compact, and takes no item out of view.
#[test]
fn y_in_the_menu_takes_no_reorderable_item_out_of_view() {
    let mut u = Ui::new();
    let mut ops = vec![
        json!(["style", 1, {"size": {"width": 400, "height": 130}, "flexShrink": 0}]),
        json!(["style", 2, {"size": {"width": 200, "height": 60}, "flexShrink": 0}]),
        // (painted: a page with nothing drawn is not kept in view as its size changes)
        json!(["style", 3, {"size": {"width": 200, "height": 400}, "flexShrink": 0, "background": "#445566"}]),
        json!(["style", 4, {"flexDirection": "column", "flexShrink": 0}]),
        json!(["create", 1, "Box", null]),
        json!(["create", 2, "Scroll", {"style": 1}]),
        json!(["insert", 1, 2, 0]),
        json!(["create", 3, "Box", {"style": 4, "onReorder": true, "onGrab": true}]),
    ];
    for i in [10, 11, 12, 13] {
        ops.push(json!(["create", i, "Box", {"style": 2}]));
        ops.push(json!(["create", i + 10, "Pressable", {"onPress": true, "style": 2}]));
        ops.push(json!(["insert", i, i + 10, 0]));
        ops.push(json!(["insert", 3, i, 0]));
    }
    ops.extend([
        json!(["insert", 2, 3, 0]),
        json!(["create", 5, "Box", {"style": 3}]),
        json!(["insert", 2, 5, 0]),
        json!(["mount", 1, "settings", null]),
    ]);
    u.commit(json!(ops));
    let tick = |u: &mut Ui, nav: u32, keys: Vec<u16>, dt: f32| {
        let i = menu_input(is_compact(u), nav);
        u.tick(&Input { keys, dt, flags: i.flags | flag::PAD, ..i });
    };
    let still = |u: &mut Ui| (0..60).for_each(|_| tick(u, 0, vec![], 1.0 / 60.0));
    still(&mut u);
    u.core.set_focus(Some((1, 20)));
    tick(&mut u, 0, vec![vk::NEXT], 0.001);
    assert_eq!(u.core.focused().1, Some((1, 23)), "the first whole one there");
    tick(&mut u, navb::COMPACT, vec![], 0.001);
    assert!(u.core.reorder_held().is_none() && !is_compact(&mut u), "on its way: neither");
    still(&mut u);
    for _ in 0..2 {
        tick(&mut u, 0, vec![vk::NEXT], 1.0 / 60.0);
        still(&mut u);
    }
    let at = u.core.scroll_of((1, 2)).0;
    for compact in [true, false] {
        tick(&mut u, navb::COMPACT, vec![], 1.0 / 60.0);
        assert!(u.core.reorder_held().is_none() && is_compact(&mut u) == compact, "nothing lit: the bar's Compact");
        still(&mut u);
        assert!((u.core.scroll_of((1, 2)).0 - at).abs() < NEAR, "compact {compact}: the text stays where it was");
        assert!(u.core.unseen() && u.core.lit_row().is_none(), "compact {compact}: still nothing lit");
    }
}

/// #4495: a page left in the middle of a long text and come back to is where it was, and still no control out of view
/// takes the keys.
#[test]
fn a_page_come_back_to_in_a_long_text_has_no_unseen_control_to_press() {
    let mut u = paged_window(&[(10, 60.0, Some("a")), (11, 400.0, None), (12, 60.0, Some("b"))]);
    u.commit(json!([["set", 2, {"style": 2, "page": "text"}], ["style", 40, {"display": "none"}],
        ["style", 41, {"size": {"height": 60}}],
        ["create", 41, "Pressable", {"onPress": true, "style": [41, 40], "focusKey": "other"}], ["insert", 1, 41, 0]]));
    press_still(&mut u, navb::DOWN);
    press_still(&mut u, navb::UP);
    let at = page_to(&mut u, vk::NEXT);
    u.commit(json!([["set", 2, {"style": [2, 40], "page": "text"}], ["set", 41, {"style": 41}]]));
    press_still(&mut u, 0);
    assert_eq!(u.core.focused().1, Some((1, 41)), "the other page's");
    u.commit(json!([["set", 2, {"style": 2, "page": "text"}], ["set", 41, {"style": [41, 40]}]]));
    press_still(&mut u, 0);
    assert_eq!(u.core.focused().1, Some((1, 10)));
    assert!((u.core.scroll_of((1, 2)).0 - at).abs() < NEAR, "where it was");
    nothing_to_press(&mut u, "come back to");
}

/// #4495: where only a `List` shows, it takes the focus: it has rows to press.
#[test]
fn page_down_to_where_only_a_list_shows_focuses_it() {
    let mut u = paged_window(&[(10, 60.0, Some("a")), (11, 70.0, None), (13, 300.0, None), (12, 60.0, Some("b"))]);
    u.commit(json!([["create", 20, "List", {"count": 30, "itemSize": 30, "style": 21, "onChange": true}],
        ["style", 21, {"size": {"width": "100%", "height": 130}}], ["insert", 13, 20, 0]]));
    press_still(&mut u, 0);
    page_to(&mut u, vk::NEXT);
    assert_eq!(u.core.focused().1, Some((1, 20)));
}

#[test]
fn back_on_a_mods_own_page_is_that_pages_back_first() {
    let mut u = Ui::new();
    let input = mods_own_page(&mut u, 5, 0);
    let pressed = |u: &mut Ui| -> Vec<(u32, u32)> {
        let all = u.core.take_events();
        all.into_iter().filter(|e| e.kind == Ev::Press).map(|e| (e.mod_serial, e.node)).collect()
    };
    for (focus, back) in [((3, 102), (3, 30)), ((2, 21), (2, 20))] {
        u.core.set_focus(Some(focus));
        u.tick(&input(0, &[]));
        pressed(&mut u);
        u.tick(&input(navb::BACK, &[]));
        assert_eq!(pressed(&mut u), [back], "Back with the focus on {focus:?}");
    }
}

/// #4551: a named Scroll turning to a never-opened named page whose `autoFocus` row is below the view scrolls that row
/// wholly into view in the frame it opens (whether the previous page was at its top or scrolled down).
#[test]
fn a_named_page_opened_for_the_first_time_scrolls_its_autofocus_control_into_view() {
    let mut u = Ui::new();
    u.commit(json!([
        ["style", 1, {"size": {"width": 400, "height": 300}}],
        ["style", 2, {"size": {"width": 300, "height": 200}, "flexDirection": "column"}],
        ["style", 3, {"size": {"width": 280, "height": 40}, "flexShrink": 0}],
        ["create", 1, "Window", {"title": "W", "style": 1}],
        ["create", 2, "Scroll", {"style": 2, "page": "first"}],
        ["insert", 1, 2, 0],
        ["create", 10, "Pressable", {"onPress": true, "style": 3}],
        ["insert", 2, 10, 0],
        ["mount", 1, "window", {"focus": true}]
    ]));
    let tick = |u: &mut Ui| {
        u.tick(&Input { dt: 1.0 / 60.0, ..Input::default() });
    };
    tick(&mut u);
    assert_eq!(u.core.focused().1, Some((1, 10)));

    let open_page = |u: &mut Ui, page: &str, remove: Vec<u32>, base: u32, focus_idx: u32| {
        let mut ops: Vec<Value> = remove.into_iter().map(|id| json!(["remove", id])).collect();
        ops.push(json!(["set", 2, {"page": page}]));
        for i in 0..20 {
            let id = base + i;
            let props = if i == focus_idx {
                json!({"onPress": true, "style": 3, "autoFocus": true})
            } else {
                json!({"onPress": true, "style": 3})
            };
            ops.push(json!(["create", id, "Pressable", props]));
            ops.push(json!(["insert", 2, id, 0]));
        }
        u.commit(Value::Array(ops));
        tick(u);
    };
    let assert_wholly_shown = |u: &Ui, id: u32, label: &str| {
        assert_eq!(u.core.focused().1, Some((1, id)), "{label}: focused");
        let h = u.core.hit((1, id)).expect("painted");
        let tall = h.rect[3] - h.rect[1];
        assert!(
            h.visible[3] - h.visible[1] >= tall - 0.5,
            "{label}: autoFocus row not wholly in view (rect={:?}, visible={:?}, scroll={:?})",
            h.rect,
            h.visible,
            u.core.scroll_of((1, 2)),
        );
    };

    // Case 1: previous page at scroll 0.0 -> never-opened "second" with autoFocus on its last row.
    open_page(&mut u, "second", vec![10], 100, 19);
    assert_wholly_shown(&u, 119, "from top to second");

    // Case 2: previous page scrolled down -> never-opened "third" with autoFocus on its last row.
    let old: Vec<u32> = (100..120).collect();
    assert!(u.core.scroll_of((1, 2)).0 > 100.0, "second scrolled down: {:?}", u.core.scroll_of((1, 2)));
    open_page(&mut u, "third", old, 200, 19);
    assert_wholly_shown(&u, 219, "from scrolled to third");
}

/// The menu opened by a controller before the cursor's first place is known: that place is no move of the mouse, so the
/// focused row stays lit; the next one is.
#[test]
fn a_controller_open_keeps_the_row_lit_when_the_cursor_first_appears() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Box", {"focusRow": true}],
        ["create", 2, "Pressable", {"onPress": true}], ["insert", 1, 2, 0], ["mount", 1, "settings", null]]));
    u.tick(&Input { pointer: [30.0, 20.0], flags: flag::POINTER_IN, ..Input::default() });
    let mut menu = menu_input(false, 0);
    menu.flags |= flag::PAD;
    u.tick(&menu);
    menu.flags |= flag::POINTER_IN;
    menu.pointer = [600.0, 300.0];
    u.tick(&menu);
    assert_eq!(u.core.lit_row(), Some((1, 1)));
    menu.pointer[0] += 20.0;
    u.tick(&menu);
    assert!(u.core.pointer_mode());
}

/// The Fullscreen row pressed with Enter: the window grows under a still mouse, whose place in it changes. The focused row
/// keeps its ring; the mouse moved by the player after hides it.
#[test]
fn a_window_resized_under_a_still_mouse_keeps_the_keys_focus_ring() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Box", null], ["style", 1, {"size": {"height": 60}}],
        ["create", 2, "Pressable", {"onPress": true, "style": 1, "autoFocus": true}],
        ["insert", 1, 2, 0], ["mount", 1, "settings", null]]));
    let host = Some(Host { rect: [100.0, 100.0, 900.0, 700.0], mod_id: "test".into(), surface: 1, ..Host::default() });
    let menu = |pointer, flags, nav| Input {
        flags: flag::MENU_OPEN | flag::HOSTED | flag::POINTER_IN | flags,
        pointer,
        nav,
        host: host.clone(),
        ..Input::default()
    };
    u.tick(&menu([700.0, 500.0], 0, 0));
    u.tick(&menu([700.0, 500.0], flag::POINTER_STILL, navb::CONFIRM));
    assert!(!u.core.pointer_mode(), "Enter: the keys' look");
    u.tick(&menu([960.0, 640.0], flag::POINTER_STILL, 0));
    assert!(!u.core.pointer_mode(), "the window moved, the mouse did not: the ring stays");
    // (a window that leaves fullscreen and no longer covers the mouse: no place in it, the mouse still)
    let out = Input { flags: flag::MENU_OPEN | flag::HOSTED | flag::POINTER_STILL, ..menu([0.0, 0.0], 0, 0) };
    u.tick(&out);
    assert!(!u.core.pointer_mode(), "the mouse out of the window: the ring stays");
    u.tick(&menu([960.0, 640.0], flag::POINTER_STILL, 0));
    assert!(!u.core.pointer_mode(), "and back under it");
    u.tick(&menu([960.0, 700.0], 0, 0));
    assert!(u.core.pointer_mode(), "the mouse moved: the pointer's look");
}

/// A window of a Scroll of `rows` rows, 60 high each, each a Pressable whose hover changes its colour alone (style 1)
/// or its height too (`grow`), with a Text in it.
fn rows_window(rows: u32, grow: bool) -> Ui {
    let hover =
        if grow { json!({"background": "#ff0000", "size": {"height": 80}}) } else { json!({"background": "#ff0000"}) };
    rows_window_hovered(rows, hover)
}

/// [`rows_window`] with its rows' hover style `hover`; focused, a row's text is green.
fn rows_window_hovered(rows: u32, hover: Value) -> Ui {
    let mut u = Ui::new();
    let mut b = vec![
        json!(["create", 1, "Window", {"title": "W"}]),
        json!(["style", 1, {"size": {"height": 60}, "flexShrink": 0, "background": "#202020", "hover": hover,
            "focus": {"color": "#00ff00"}}]),
        json!(["style", 2, {"size": {"height": 300}}]),
        json!(["create", 2, "Scroll", {"style": 2}]),
        json!(["insert", 1, 2, 0]),
    ];
    for i in 0..rows {
        b.push(json!(["create", 10 + 2 * i, "Pressable", {"onPress": true, "style": 1}]));
        b.push(json!(["create", 11 + 2 * i, "Text", null]));
        b.push(json!(["text", 11 + 2 * i, format!("Row {i}")]));
        b.push(json!(["insert", 10 + 2 * i, 11 + 2 * i, 0]));
        b.push(json!(["insert", 2, 10 + 2 * i, 0]));
    }
    b.push(json!(["mount", 1, "window", {"focus": true}]));
    u.commit(Value::Array(b));
    u.tick(&Input::default());
    u.tick(&Input::default());
    u
}

/// The wheel's scroll, its glide and a dragged thumb move what is painted, never the layout: no root is laid out again.
#[test]
fn a_scroll_paints_again_and_lays_nothing_out() {
    let mut u = rows_window(30, false);
    let over = middle(u.core.hit((1, 2)).unwrap().rect);
    let layouts = u.core.work.layouts;
    let paints = u.core.work.paints;
    let at = |wheel: f32| Input {
        pointer: over,
        wheel: [0.0, wheel],
        flags: flag::POINTER_IN,
        dt: 1.0 / 60.0,
        ..Input::default()
    };
    for i in 0..40 {
        u.tick(&at(if i % 4 == 0 { -1.0 } else { 0.0 }));
    }
    assert!(u.core.scroll_of((1, 2)).1 > 100.0, "it scrolled: {:?}", u.core.scroll_of((1, 2)));
    assert!(u.core.work.paints > paints + 10, "painted as it moved");
    assert_eq!(u.core.work.layouts, layouts, "nothing laid out again");
    // (the rows it scrolled to are hit where they are drawn now)
    let row = (10..70).step_by(2).find(|r| u.core.hit((1, *r)).is_some_and(|h| h.visible[3] > h.visible[1] + 30.0));
    let row = row.expect("a row in view");
    assert!(row > 14, "a row from further down is in view: {row}");
}

/// The pointer moved over rows whose hover changes their colour alone restyles them in place, laid out no more; a
/// hover that changes a row's height lays it out again.
#[test]
fn a_hover_that_changes_no_size_lays_nothing_out_and_one_that_does_lays_out() {
    for grow in [false, true] {
        let mut u = rows_window(6, grow);
        let layouts = u.core.work.layouts;
        let restyles = u.core.work.restyles;
        let first = middle(u.core.hit((1, 10)).unwrap().rect);
        let f = u.tick(&Input { pointer: first, flags: flag::POINTER_IN, dt: 1.0 / 60.0, ..Input::default() });
        assert_eq!(u.core.hovered(), Some((1, 10)));
        let red = crate::style::parse_color("#ff0000").ok().map(|c| match c {
            crate::style::Color::Rgba(c) => c,
            crate::style::Color::Token(_) => unreachable!(),
        });
        let drawn = f.expect("a frame").list.quads.iter().any(|q| Some(q.color) == red);
        assert!(drawn, "the hovered row drawn in its hover colour (grow {grow})");
        if grow {
            assert!(u.core.work.layouts > layouts, "its size changed: laid out again");
            assert_eq!(u.core.layout_of(1, 10).unwrap()[3], 80.0);
        } else {
            assert_eq!(u.core.work.layouts, layouts, "colour alone: nothing laid out");
            assert_eq!(u.core.work.restyles, restyles + 1, "restyled in place");
            assert_eq!(u.core.layout_of(1, 10).unwrap()[3], 60.0);
        }
        // (and back: the row its plain colour again)
        let away = Input { pointer: [5.0, 5.0], flags: flag::POINTER_IN, dt: 1.0 / 60.0, ..Input::default() };
        let f = u.tick(&away).expect("a frame");
        assert!(!f.list.quads.iter().any(|q| Some(q.color) == red), "the hover's colour gone (grow {grow})");
    }
}

/// The keys' Down moves the focus through the rows, the focus look in place and the scroll eased to it: whatever the
/// focus's style, no root is laid out again when it changes no size; rows out of the view draw nothing, and are still
/// reached.
#[test]
fn the_focus_moving_down_a_long_list_lays_nothing_out_and_reaches_rows_drawn_out_of_view() {
    let mut u = rows_window(30, false);
    let layouts = u.core.work.layouts;
    assert_eq!(u.core.focused().1, Some((1, 10)));
    let drawn = u.core.roots.get(&(1, 1)).unwrap().painted.list.quads.len();
    assert!(drawn > 4 && drawn < 30 * 2, "the rows out of the view draw nothing: {drawn} quads");
    for i in 1..20 {
        u.tick(&Input { nav: navb::DOWN, dt: 1.0 / 60.0, ..Input::default() });
        u.tick(&Input { dt: 1.0, ..Input::default() });
        assert_eq!(u.core.focused().1, Some((1, 10 + 2 * i)), "Down reaches row {i}");
        let v = u.core.hit((1, 10 + 2 * i)).unwrap().visible;
        assert!(v[3] > v[1], "row {i} scrolled into the view");
    }
    assert_eq!(u.core.work.layouts, layouts, "nothing laid out again");
    let green = crate::style::parse_color("#00ff00").ok().map(|c| match c {
        crate::style::Color::Rgba(c) => c,
        crate::style::Color::Token(_) => unreachable!(),
    });
    let painted = &u.core.roots.get(&(1, 1)).unwrap().painted.list.quads;
    let glyphs = painted.iter().filter(|q| Some(q.color) == green).count();
    assert!((1..="Row 19".len()).contains(&glyphs), "the focused row's text alone in its focus look: {glyphs} glyphs");
}

/// A hover whose style changes a size its texts inherit (the font's), not its own box's: laid out again, its text taller.
#[test]
fn a_hover_that_changes_an_inherited_text_size_lays_out() {
    let mut u = rows_window_hovered(4, json!({"fontSize": 40}));
    let layouts = u.core.work.layouts;
    let tall = u.core.layout_of(1, 11).unwrap(); // ([x, y, width, height])
    let first = middle(u.core.hit((1, 10)).unwrap().rect);
    u.tick(&Input { pointer: first, flags: flag::POINTER_IN, dt: 1.0 / 60.0, ..Input::default() });
    assert_eq!(u.core.hovered(), Some((1, 10)));
    assert!(u.core.work.layouts > layouts, "laid out again");
    let now = u.core.layout_of(1, 11).unwrap();
    assert!(now[2] > tall[2] + 20.0, "its text laid out at the hover's size, wider: {tall:?} {now:?}");
}

/// The hosted page moved, its size the same (the menu sliding in): painted where it is now, not laid out again.
#[test]
fn the_hosted_page_moved_alone_is_painted_where_it_is_not_laid_out() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Box", null], ["create", 2, "Pressable", {"onPress": true}],
        ["insert", 1, 2, 0], ["mount", 1, "settings", null]]));
    let menu = |x: f32| Input {
        flags: flag::MENU_OPEN | flag::HOSTED,
        host: Some(Host {
            rect: [x, 100.0, x + 800.0, 700.0],
            mod_id: "test".into(),
            surface: 1,
            density: 1.0,
            ..Host::default()
        }),
        ..Input::default()
    };
    u.tick(&menu(100.0));
    u.tick(&menu(100.0));
    let layouts = u.core.work.layouts;
    for x in [110.0, 120.0, 130.0] {
        u.tick(&menu(x));
        assert_eq!(u.core.layout_of(1, 1).map(|r| r[0]), Some(x), "where it is now");
    }
    assert_eq!(u.core.work.layouts, layouts, "moved alone: not laid out");
}

/// A window closed and opened again is laid out from what it kept: its taffy tree, whose nodes' styles are not set
/// again, so a big window reopens in far less work than it first opened in; it looks the same, and a text changed while
/// it was closed is laid out as it opens.
#[test]
fn a_window_reopened_is_laid_out_from_what_it_kept_and_looks_the_same() {
    let mut u = rows_window(40, false);
    let rect = u.core.layout_of(1, 30).unwrap();
    let text = u.core.layout_of(1, 11).unwrap();
    let set = u.core.roots.get(&(1, 1)).unwrap().tree.styles_set;
    u.commit(json!([["unmount", 1]]));
    for _ in 0..30 {
        u.tick(&Input { dt: 1.0 / 60.0, ..Input::default() });
    }
    assert!(u.core.layout_of(1, 30).is_none(), "closed: not shown");
    assert!(u.core.parked.contains_key(&(1, 1)), "its layout kept");
    u.commit(json!([["text", 11, "Row 0, renamed while closed"], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    assert!(!u.core.parked.contains_key(&(1, 1)), "shown again");
    let again = u.core.roots.get(&(1, 1)).unwrap().tree.styles_set;
    assert!(again - set < 4, "its taffy tree kept: {} styles set again for 80 nodes", again - set);
    assert_eq!(u.core.layout_of(1, 30).unwrap(), rect, "where it was");
    let renamed = u.core.layout_of(1, 11).unwrap();
    assert!(renamed[2] > text[2] + 20.0, "the text changed while closed laid out: {text:?} {renamed:?}");
    // (a node removed lets go of its parked root, as does its mod gone or a reset)
    u.commit(json!([["unmount", 1]]));
    u.tick(&Input::default());
    assert!(u.core.parked.contains_key(&(1, 1)));
    u.commit(json!([["remove", 1]]));
    u.tick(&Input::default());
    assert!(u.core.parked.is_empty(), "removed: not kept");
}

/// A wrapping Text moved out of a closed window into a narrower one, wrapped there, and back: the window reopened lays
/// it out again (the texts' cache is every root's), its lines and its box the same height.
#[test]
fn a_text_moved_out_of_a_closed_window_and_back_is_laid_out_again_when_it_reopens() {
    let mut u = Ui::new();
    let long = "a few words that wrap onto more lines the narrower the window they are in is, many more of them";
    u.commit(json!([["create", 1, "Window", {"title": "Wide", "width": 600}], ["create", 3, "Text", null],
        ["text", 3, long], ["insert", 1, 3, 0], ["mount", 1, "window", {"focus": true}],
        ["create", 10, "Window", {"title": "Narrow", "width": 160}], ["create", 11, "Box", null],
        ["insert", 10, 11, 0], ["mount", 10, "window", {}]]));
    u.tick(&Input::default());
    let lines = |u: &Ui| u.core.texts.get(&(1, 3)).expect("shaped").layout.size().1;
    let wide = u.core.layout_of(1, 3).unwrap();
    assert!((lines(&u) - wide[3]).abs() < 1.0, "{} {wide:?}", lines(&u));
    u.commit(json!([["unmount", 1]]));
    u.tick(&Input::default());
    assert!(u.core.parked.contains_key(&(1, 1)));
    u.commit(json!([["insert", 11, 3, 0]]));
    u.tick(&Input::default());
    let narrow = u.core.layout_of(1, 3).unwrap();
    assert!(narrow[3] > wide[3] + 10.0, "wrapped onto more lines there: {wide:?} {narrow:?}");
    u.commit(json!([["insert", 1, 3, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    let back = u.core.layout_of(1, 3).unwrap();
    assert!((back[3] - wide[3]).abs() < 1.0, "as tall as before: {wide:?} {back:?}");
    assert!((lines(&u) - back[3]).abs() < 1.0, "its lines those of its box: {} {back:?}", lines(&u));
    // (the window closed and the text moved out in one batch, before the window was parked: not parked then)
    u.commit(json!([["unmount", 1], ["insert", 11, 3, 0]]));
    u.tick(&Input::default());
    assert!(!u.core.parked.contains_key(&(1, 1)), "a node left it: not kept");
    u.commit(json!([["insert", 1, 3, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    let again = u.core.layout_of(1, 3).unwrap();
    assert!((again[3] - wide[3]).abs() < 1.0, "as tall as before: {wide:?} {again:?}");
    assert!((lines(&u) - again[3]).abs() < 1.0, "its lines those of its box: {} {again:?}", lines(&u));
}

/// A window closed while its list reorders (a node inserted again under the root it was under) keeps its layout.
#[test]
fn a_window_closed_while_its_list_reorders_keeps_its_layout() {
    let mut u = Ui::new();
    u.commit(json!([["create", 1, "Window", {"title": "W"}], ["create", 2, "Box", null],
        ["create", 3, "Text", null], ["text", 3, "one"], ["create", 4, "Text", null], ["text", 4, "two"],
        ["insert", 2, 3, 0], ["insert", 2, 4, 0], ["insert", 1, 2, 0], ["mount", 1, "window", {"focus": true}]]));
    u.tick(&Input::default());
    u.commit(json!([["unmount", 1], ["insert", 2, 4, 3]]));
    u.tick(&Input::default());
    assert!(u.core.parked.contains_key(&(1, 1)), "only reordered: kept");
}
