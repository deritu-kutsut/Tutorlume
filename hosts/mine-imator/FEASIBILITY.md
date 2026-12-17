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

## Verdict
Feasible but not free: it needs a fork or patch of Mine-imator carrying a small bridge (poll a directory, dispatch the
host requests onto timeline actions). Ruvyxo's side (client, protocol, both transports) is done and tested against a
simulated bridge. The Mine-imator side is not started. Nothing was verified against a running Mine-imator.

## Next steps (not done)
1. Build Mine-imator from source (needs the downloads above and your approval).
2. Write the bridge script in `GmProject/scripts/` and prove `hello` / `capabilities` / `selection` end to end.
3. Map `create_object`, `select_object`, `set_property` onto the timeline actions, one undo step each.
