# The build's tools from inside the project folder: dot-sourced by totk_build.ps1 and totk_worktree.ps1, or by hand
# before a cargo or dev.py command of your own:
#
#   . .\scripts\totk_env.ps1
#
# Everything is a portable copy in the main checkout, ignored by git, and shared by its worktrees: Rust, llvm-mingw,
# glslang, shaderc and the rest of tools.lock in tools\ and toolchain\, Python in work\portable\python, the crates in
# work\cargo-home, dev.py's store, packs and cargo target folders in work\dev-home. Nothing is installed or written in
# the user's profile. Without the portable Rust or Python there, the PATH's are used, as before.
# Sets $TotkPython, the Python to run scripts with.
$totkMain = Split-Path -Parent ((& git -C (Split-Path -Parent $PSScriptRoot) rev-parse --path-format=absolute --git-common-dir).Trim())
$totkMain = (Resolve-Path $totkMain).Path
$rustBin = Join-Path $totkMain 'toolchain\rust\bin'
if (Test-Path (Join-Path $rustBin 'cargo.exe')) {
    $mingwBin = Join-Path $totkMain 'tools\llvm-mingw\bin'
    $env:LONGSHOT_DEV_HOME = Join-Path $totkMain 'work\dev-home'
    $env:CARGO_HOME = Join-Path $totkMain 'work\cargo-home'
    # (no MSVC linker is needed: the repo's Rust builds for gnullvm, its build scripts too)
    $env:CARGO_TARGET_X86_64_PC_WINDOWS_GNULLVM_LINKER = Join-Path $mingwBin 'x86_64-w64-mingw32-clang.exe'
    Remove-Item Env:RUSTUP_TOOLCHAIN -ErrorAction SilentlyContinue
    if (-not "$env:PATH".StartsWith("$rustBin;")) { $env:PATH = "$rustBin;$mingwBin;$env:PATH" }
}
$TotkPython = @((Join-Path $totkMain 'work\portable\python\python.exe'), 'C:\Python314\python.exe') |
    Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $TotkPython) { $TotkPython = 'python' }
