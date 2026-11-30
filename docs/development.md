# Building and Contributing

Pludux is a CMake C++23 project built around C++ modules. The repository layers
the generic `pludux` library in `libs/`, the backtest domain in
`apps/backtest/lib/`, and the desktop/WebAssembly application and persistence
in `apps/backtest/gui/`.

## Configure and build

On Windows, use Visual Studio 2026 with the MSVC x64 toolchain and CMake 4.2
or later.

```powershell
cmake --preset msvc-debug
cmake --build --preset msvc-build-debug -j 1
```

After a Visual Studio update replaces the MSVC toolset, run
`cmake --fresh --preset msvc-debug` (or `cmake --fresh --preset msvc-release`)
once to clear the cached compiler path. CMake may download dependencies again.

Other configure presets in `CMakePresets.json` are `msvc-release`,
`clang-debug`, and the Emscripten debug/release presets. Matching build presets
carry the `-build-` segment. Dependencies are obtained through CMake's declared
packages/fetches; review the preset and CMake output rather than installing
unlisted libraries ad hoc.

The desktop executable target is `pludux-backtest-gui`. Native builds use
platform file dialogs. Emscripten builds replace native open/save with browser
upload/download and embed the Strategy schema and samples needed by the app.

The staged Emscripten release is an installable web app. Serve it over HTTPS,
or use a localhost server for testing. Deploy the entire staged directory
together, including the web app manifest, icons, and `service-worker.js`. Serve
the manifest as `application/manifest+json` and `index.wasm` as
`application/wasm`. The release works at the site root or under a subdirectory
with a trailing slash. Emscripten debug builds skip install metadata and offline
registration.

## Tests

During iteration, build the narrowest relevant test target. Before delivery,
run the affected suite, or the full configured suite:

```powershell
ctest --test-dir .out/build/Windows/msvc-debug -C Debug --output-on-failure
```

Tests live under `libs/tests`, `apps/backtest/tests`, and GUI test directories.
Do not weaken assertions to accommodate a behavior change. Add a regression
test for every bug fix or changed simulation rule.

## Architecture boundaries

- Generic time-series containers and reusable primitives belong in `libs`.
- The backtest library owns `Workspace`, the ordered resource lists, Portfolio
  runner setup, accounting, and execution. Its workspace reader and writer can
  be used without the GUI.
- The GUI's `ApplicationState` pairs the workspace with its view state. The GUI
  owns layout and selection handling, dialogs, undo/redo, and rendering.
- Strategy JSON parsing/serialization is a versioned interchange boundary. The
  schema is in `data/backtest/schemas` and examples are in
  `data/backtest/samples`.
- `.pludux` serialization is full application persistence, not the Strategy JSON
  API. See [Workspace Persistence](persistence.md).

## Domain-change checklist

Read `README.md`, `AGENTS.md`, and the relevant documentation before editing.
`docs/portfolio-backtesting.md` is authoritative for union timelines and
valuation. Preserve no-look-ahead evaluation, deterministic ordering, shared
Portfolio capital, real (not synthesized) candles, explicit fees/sizing, and
trade lifecycle rules. Update docs, schema, samples, and tests together when a
public contract changes. Format C++ with the repository `.clang-format`.
