# SDL

The notices of the SDL libraries the Windows build ships, as `VERSION.txt` lists them: sdl2-compat 2.32.74
(github.com/libsdl-org/sdl2-compat, release-2.32.74) and SDL 3.4.20 (github.com/libsdl-org/SDL, release-3.4.20), both
under the zlib licence (`LICENSE.txt`). The DLLs themselves are not in the repository: they come with the build's tools.

**`SDL3.dll` is an altered version**, not libsdl's own: `flydigi.patch` (a file of ours) changes its driver for Flydigi
controllers, `src/joystick/hidapi/SDL_hidapi_flydigi.c`, after three later changes of SDL's own (03d2d4224, 5bd067cf1 and
b733aef37, 2026-12), which no release of SDL has as of 3.4.22. `builder/tools/windows-x64/sdl.ps1` builds it from
`SDL3-3.4.20.tar.gz`. `SDL2.dll` is sdl2-compat's own. Once an SDL release has those changes, its own DLL goes back in and
the patch goes.

tree-sha256: 394b412b35ed04c7876ba8c7a52a16276931d4a2af483abebd442a6511c5c27a
