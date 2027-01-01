# Browser version

`VERTEX.html` runs the shell (`shell/src`, `core/src`, `boot/src`) as WebAssembly with WebGL 2. It is a way to try and review the interface on a computer, not a port of VERTEX: there is no Horizon OS behind it. Open the file with a double-click in a current Chrome, Edge, Firefox or Safari.

| Real | Simulated or missing |
|---|---|
| Boot animation, boot sound, menu music, all screens, menus, search, favourites, settings | Games and emulators: a placeholder appears, HOME returns to VERTEX |
| ROM and disc import: recognition, checks, duplicates, game database | Library, profiles, system versions, battery, Wi-Fi, storage, temperature: sample data |
| Pause and resume, power menu and warm start as seen by the shell | The store's web server: a page cannot listen for connections, files are dropped onto the window |
| | Online covers and update check |

Frame rate and memory use say nothing about the console. Data is lost on reload.

Keys: arrows, Enter or A, Esc or B, X, Y, L, R, 1/2 (ZL/ZR), P or + (Plus), - (Minus), H (HOME). The mouse is the touch screen. Controllers with the browser's standard mapping work by button position.

## Build

Needs Emscripten 4.0.9, Python 3 with Pillow and the game database from `tools/build_gamedb.py`.

```sh
GAMEDB=out/data/games.vxdb tools/build_browser.sh        # out/browser/VERTEX.html
node tests/browser_test.cjs out/browser/VERTEX.html      # needs Playwright
```

`ZLIB_SRC=<folder>` uses local zlib sources instead of Emscripten's port. The code lives in `shell/platform/web`; `VERTEX_SINGLE_THREAD` replaces the worker threads, which a page opened from disk does not get. The sample artwork is drawn by `tools/sample_art.py`.
