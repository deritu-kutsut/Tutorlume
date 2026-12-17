# Mine-imator bridge patch (proof of concept)

A GML script that implements the Ruvyxo bridge protocol (file transport) inside Mine-imator's own source.
Applies to `stuffbydavid/Mine-imator` master `eda12dd` (September 2026).

## Apply
1. Copy `ruvyxo_bridge_step.gml` to `GmProject/scripts/ruvyxo_bridge_step/` and add the matching `.yy`:
   `{"resourceType":"GMScript","resourceVersion":"1.0","name":"ruvyxo_bridge_step","isDnD":false,"isCompatibility":false,"parent":{"name":"App","path":"folders/Scripts/App.yy",},}`
2. Register it in `GmProject/Mine-imator.yyp` `resources`:
   `{"id":{"name":"ruvyxo_bridge_step","path":"scripts/ruvyxo_bridge_step/ruvyxo_bridge_step.yy",},"order":9999,},`
3. Call `ruvyxo_bridge_step()` at the top of `app_event_step()` (before `app_update_window()`).
4. Build as usual (`Setup.ps1 Release`; the build regenerates the C++ from the GML).

The bridge is inactive unless `<app folder>/ruvyxo_bridge/enabled` exists. Then run
`python mine_imator_host.py --tutorial first-timeline.tutorial.json --dir <app folder>/ruvyxo_bridge`.

## What works (checked against a real build on Windows x64)
`hello`, `capabilities`, `selection`, `resolve` (by timeline name; not_found verified), `execute editor.select_object`
(refusal path verified), `execute editor.open_panel` (no-op ok).

## Not implemented / not verified
- `create_object`, `set_property`, `has_component`, `get_property` answer "not implemented" / not found.
- Selecting an *existing* timeline was not exercised: no project with timelines was opened during the probe.
- macOS and Linux builds were not tried.

## Runtime gotchas found (Mine-imator's C++ runtime differs from GameMaker)
- `file_find_first` ignores wildcards: list the directory and filter names yourself.
- `file_text_eof` stays false until a read fails, so `while (!file_text_eof(f))` never ends and **freezes the app**
  (and keeps the file open). Read a request with a single `file_text_read_string`.
- `id` is a reserved word: it cannot be a parameter or variable name.
- `json_decode` needs compact JSON: a request written with spaces after `:` or `,` was silently ignored. The client
  writes `separators=(",", ":")`.
