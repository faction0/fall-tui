## Content to ignore
- Files specified on .gitignore, except for build folders when having to build then run stuff
- Any form of TODO, unless explicitly told to look into it

## Coding mandatories
- Check [CONTRIBUTING.md](./CONTRIBUTING.md)
- Strictly use C++
- Every variable must be initialized with some value. If no meaningful default value can be inferred, use a 0-like value ("", null, nullptr, 0, etc.)
- Single instruction if statements should not have brackets
- Use ternary if statements if the whole statement weren't to make the line surpass 110 length

## Build & test
- Only build and run once all code changes are done, so building and running is only ran when necessary.
- Before running, run format script.
  - Linux: `./dev/format.sh`
  - Windows: `.\dev\format.ps1`
- Full build:
  - Linux: `cmake --build build --config Debug`
  - Windows: `cmake --build build-win --config Debug`
- Build & run tests:
  - Linux: `./tests/run.sh` (or `ctest --test-dir build --output-on-failure`)
  - Windows: `.\tests\run.ps1` (or `ctest --test-dir build-win -C Debug --output-on-failure`)
- Targets: `fall-tui` (static lib), `fall-tui-demo` (`demo.cpp`), `fall-tui-tests` (`tests/tests.cpp`), `utf8proc` (vendored in `src/libs/utf8proc`).

## Codebase map
- `src/fall-tui.hpp` — public `fat::` API (lifecycle, widgets, windows, cursor, `SameLine`, `Properties`).
- `src/fall-tui-context.hpp` — shared internal `Frame::` state, `WindowState`, `TableState`, `ROOT_WINDOW_ID`, `Charset`, `StringSizes`/`NextGrapheme`.
- `src/fall-tui-internal.hpp` — platform layer interface (`ifat::`), mouse/key input structs, VT escape sequences.
- `src/fall-tui-internal-windows.cpp` / `src/fall-tui-internal-linux.cpp` — terminal I/O, input thread, terminal size.
- `src/fall-tui-util.cpp` — Unicode grapheme segmentation and cell width helpers (via `utf8proc`).
- `src/fall-tui.cpp` — `fat::Begin`/`End`, root and floating windows, `Placement` + viewport clipping (`ClipWidgetToArea`), window/table layout and scrolling, `WidgetMeta`, draw z-order, input routing/hit-testing, and widget factory functions.
- `src/widgets/widgets.hpp` — `WidgetBase` and all widget subclass declarations.
- `src/widgets/widget-base.cpp` — `WidgetBase::Clicked()`, `WidgetBase::Different()`.
- `src/widgets/widget-*.cpp` — one translation unit per widget: `text`, `rect`, `window`, `button`, `slider`, `checkbox`, `table`, `textinput`, `dropdown`.
- `demo.cpp` — interactive demo client (`fall-tui-demo`).
- `tests/tests.cpp` — headless unit tests (`fall-tui-tests`).

## Key points
- `fat::Area` field order is `{w, h, x, y}` (inherits `Size` then `Position`).
- Draw & hit-test z-order: root widgets -> floating windows (border then children, in `windowOrder`) -> `overlay` widgets (`WidgetBase::overlay` / `WidgetMeta::isOverlay`, e.g. open dropdowns).
- `AddToFrame()` records `WidgetMeta` per widget (`inWindow`, `isWindow`, `isOverlay`, `windowId`, `clip`). Keep `BeginWindow()`'s manual `widgetMeta` initializer in sync if `WidgetMeta` changes.
- `IsWidgetInputAllowed()` checks the previous frame's `oldWidgets`/`oldWidgetMeta` via `TopMostWidgetAt()`, so overlays are checked first for both clicks and `RouteFrameInputs()` window raising.
- `Placement` runs in content space when a window is open (including `ROOT_WINDOW_ID` pushed by `Begin()`); off-screen widgets skip creation but still advance cursor/`SameLine` state.
- Headless tests set frame state manually and call `End()` without `Begin()`. When no window is open, `Placement` preserves legacy no-window layout and an empty clip falls back to the full frame.
- Adding a new widget requires updating `CMakeLists.txt`, `src/fall-tui.hpp`, `src/widgets/widgets.hpp`, `src/fall-tui.cpp`, and adding a `src/widgets/widget-*.cpp` file.