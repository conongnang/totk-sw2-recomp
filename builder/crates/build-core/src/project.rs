//! The project's names as players see them (docs/totk/branch-rename.md): this fork of Longshot is TotK NS2E. The
//! crates, the environment switches (`LONGSHOT_*`, `HOS_*`) and the format keys keep Longshot's names, so upstream's
//! fixes still merge; what a player reads says these.

/// The project's name: window titles, message boxes, the builder's texts.
pub const NAME: &str = "TotK NS2E";
/// The program a player starts (a version folder's builder, build_driver::play::NAMES), without `.exe`: no space, so it
/// needs no quotes in a shortcut, a launcher's command line or a script.
pub const PROGRAM: &str = "TotK-NS2E";
/// The project's issues page: where the crash window, the build's error window and the Insert menu's links send
/// players. No report is posted anywhere (Longshot's servers are not this fork's).
pub const ISSUES: &str = "https://github.com/conongnang/totk-sw2-recomp/issues";
/// A new issue's page. GitHub takes `?template=` (a form of .github/ISSUE_TEMPLATE, by its file name), `&title=` and a
/// form's fields by their ids (`&gpu=`); tests/test_issue_forms.py keeps the links and the forms together.
pub const NEW_ISSUE: &str = "https://github.com/conongnang/totk-sw2-recomp/issues/new";
/// Where a player chooses the form.
pub const CHOOSE_ISSUE: &str = "https://github.com/conongnang/totk-sw2-recomp/issues/new/choose";
/// The form the crash window opens.
pub const CRASH_FORM: &str = "1-crash.yml";
/// The form the Insert menu's Bug report links.
pub const GAME_FORM: &str = "2-game-problem.yml";
/// The project's releases, where updates come from.
pub const RELEASES: &str = "https://github.com/conongnang/totk-sw2-recomp/releases";
