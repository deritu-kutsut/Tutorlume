# Mine-imator feasibility probe (December 2026)

Source studied: `stuffbydavid/Mine-imator` (official repository, master `eda12dd`, 2026-09-12). Read only; not built, not run.

## Findings
- Mine-imator 2.x is open source. It is written in GameMaker Language and converted to C++ by a custom parser (CppGen);
  Windows, macOS and Linux builds come from that C++ project. Building needs Visual Studio, Strawberry Perl and a Qt
  build (`BUILD.md`), i.e. several large downloads.
- There is **no plugin or scripting API**, and **no socket functions** (`network_*`) in either the GML scripts or the C++
  runtime. A socket bridge would first need a socket layer added to the runtime.
- File I/O exists in both layers (`file_text_open_read` in GML and `CppProject/Gml/FileFunc.cpp`), so a **file-polling
  bridge** (PROTOCOL.md, "File transport") is the realistic route: a GML script polled from the app's step event.
- The timeline actions the tutorials need exist as undoable scripts (`action_tl_select_single`, `action_tl_select`, ...),
  which a bridge could call.
- The "Mine-imator Extended" MCP bridge mentioned in the planning chat could **not be found** (GitHub search and a web
  search returned nothing). Treat it as non-existent until someone provides a link.

## Probe result (built and run)
Mine-imator was built from source on Windows x64 (VS 2026, Strawberry Perl portable, MSYS2 base, Qt 5.15.19) and a ~100-line
GML bridge was added (`bridge/`). **The running app answered `hello`, `capabilities`, `selection`, `resolve` and
`execute` through the file transport** from the Tutorlume client. Creating a character, selecting it and setting/reading `position.x` also worked in a later run (see `bridge/README.md`).
A full unattended tutorial run is still unproven: the app later crashed on its own, idle, with the bridge disabled.

## Verdict
Feasible, proven for the read path: it needs a patch of Mine-imator carrying a small bridge (poll a directory, dispatch the
host requests onto timeline actions). Tutorlume's side (client, protocol, both transports) is done and tested against a
simulated bridge. The Mine-imator side covers the read path only.

## Next steps (not done)
1. Open a project with timelines and verify `resolve` / `select_object` on real items.
2. Diagnose the idle crash 15-25 s after launch, then finish a full terminal run of the tutorial.
3. Try macOS/Linux builds; track upstream changes (2.1 is pre-release).
