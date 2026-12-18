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
`hello`, `capabilities`, `selection`, `resolve` (by timeline name), `has_component` (always false),
`get_property` (`position|rotation|scale` `.x|.y|.z`), `execute`:
- `editor.create_object` (`character`, `cube`, `sphere`, `cone`, `cylinder`, `camera`, `point_light`, `spot_light`, `folder`, `text`):
  creates through the Workbench action (undoable), selects the new root timeline and names it.
- `editor.select_object`, `editor.set_property` (one keyframe at the current marker, undoable), `editor.open_panel` (no-op).

One session against the real app ran: create "Hero" -> resolve found -> selection equals the handle -> select ->
set `position.x`=5 -> `get_property` returns 5. A second run replayed the first-timeline tutorial's requests
(create Steve -> resolve found -> selection -> get_property) with the core evaluating the goals.

## Not verified
- The complete terminal run of `first-timeline.tutorial.json` against the real app was NOT completed. Diagnosis of why:
  the app (this source build, this machine) crashes by itself 15-30 s after launch (access violation in
  `VarType::SetInt`, called from `app_update_animate`) **when the patch contains the request dispatch code, even with
  the bridge disabled and even if that code is unreachable**. Without the patch, or with a stub, or with only the helper
  functions (reply/find/type/property/execute defined but not called, or only the file-reading part), the app ran
  60-90 s x3 without crashing. Calling `ruvyxo_bridge_find`/`execute`/`reply` from the per-frame hook brings the crash back.
  It looks like a latent upstream fault (an uninitialised/dangling VarType whose outcome depends on code layout), not a
  bug in the bridge logic; finding it needs a real debugger on a build with symbols. Linker map + a crash filter
  (stack scan symbolised against `/MAP`) were enough to locate the faulting function.
- Because of that, the verified create/select/set/get session above was done on an earlier build of the same code.
- `setting_place_new` is switched off during create (interactive placing depends on the mouse); that last change
  compiled but was not exercised before the crashes above.
- Creating a second object in the same session crashed the app once (before the placing fix); not re-tested.
- Only `position|rotation|scale` properties; macOS/Linux builds not tried.

## Notes for the implementation
- A character spawns body part children with higher instance ids: the root is the **lowest** id above the previous maximum.
- A new character is displayed as "Steve" until renamed, so a tutorial that names it "Steve" matches by default.
- Never use `ds_map_exists(...) ? real(args[?"x"]) : d`: the runtime evaluates the missing-key branch and crashed.

## Runtime gotchas found (Mine-imator's C++ runtime differs from GameMaker)
- `file_find_first` ignores wildcards: list the directory and filter names yourself.
- `file_text_eof` stays false until a read fails, so `while (!file_text_eof(f))` never ends and **freezes the app**
  (and keeps the file open). Read a request with a single `file_text_read_string`.
- `id` is a reserved word: it cannot be a parameter or variable name.
- `json_decode` needs compact JSON: a request written with spaces after `:` or `,` was silently ignored. The client
  writes `separators=(",", ":")`.
