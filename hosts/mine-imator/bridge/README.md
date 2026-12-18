# Mine-imator bridge patch (proof of concept)

A GML script that implements the Tutorlume bridge protocol (file transport) inside Mine-imator's own source.
Applies to `stuffbydavid/Mine-imator` master `eda12dd` (September 2026).

## Apply
1. Copy `tutorlume_bridge_step.gml` to `GmProject/scripts/tutorlume_bridge_step/` and add the matching `.yy`:
   `{"resourceType":"GMScript","resourceVersion":"1.0","name":"tutorlume_bridge_step","isDnD":false,"isCompatibility":false,"parent":{"name":"App","path":"folders/Scripts/App.yy",},}`
2. Register it in `GmProject/Mine-imator.yyp` `resources`:
   `{"id":{"name":"tutorlume_bridge_step","path":"scripts/tutorlume_bridge_step/tutorlume_bridge_step.yy",},"order":9999,},`
3. Call `tutorlume_bridge_step()` at the top of `app_event_step()` (before `app_update_window()`).
4. Build as usual (`Setup.ps1 Release`; the build regenerates the C++ from the GML).

The bridge is inactive unless `<app folder>/tutorlume_bridge/enabled` exists. Then run
`python mine_imator_host.py --tutorial first-timeline.tutorial.json --dir <app folder>/tutorlume_bridge`.

## What works (checked against a real build on Windows x64)
`hello`, `capabilities`, `selection`, `resolve` (by timeline name), `has_component` (always false),
`get_property` (`position|rotation|scale` `.x|.y|.z`), `execute`:
- `editor.create_object` (`character`, `cube`, `sphere`, `cone`, `cylinder`, `camera`, `point_light`, `spot_light`, `folder`, `text`):
  creates through the Workbench action (undoable), selects the new root timeline and names it.
- `editor.select_object`, `editor.set_property` (one keyframe at the current marker, undoable), `editor.open_panel` (no-op).

One session against the real app ran: create "Hero" -> resolve found -> selection equals the handle -> select ->
set `position.x`=5 -> `get_property` returns 5. A second run replayed the first-timeline tutorial's requests
(create Steve -> resolve found -> selection -> get_property) with the core evaluating the goals.

## Verified
The complete terminal run of `first-timeline.tutorial.json` (create Steve, select, set Position X, finish) against the real app,
on a Release build and on an AddressSanitizer build (Windows x64). Creating a second object (a cube) in the same session
works. Three idle launches of the Release build (bridge off, on, off) stayed up for 90 s each.

## The two crashes found (fixed in the script)
1. **Unqualified editor variables.** `bench_settings.type` compiled to C++ that searched the dynamic member table and read
   uninitialised memory (`Invalid id ...` in `Asset::Find`). Always write editor variables as `app.<name>`.
2. **Requests while loading.** The workbench does not exist until assets finish loading (`app_startup_interface`), so the
   bridge answers "still loading" in `load_assets` / `new_assets` and only the handshake normally.

To find this kind of fault, build with `/fsanitize=address` (MSVC: environment `CL`, plus `/D_DISABLE_STRING_ANNOTATION
/D_DISABLE_VECTOR_ANNOTATION` for the prebuilt libraries): uninitialised reads show up as ids made of `0xBE` bytes.

## Not verified
- An earlier crash (`VarType::SetInt` from `app_update_animate`, even with the bridge disabled) did not reproduce after the
  two fixes and a full rebuild; its link to them is not proven.
- A clean rebuild is needed after changing GML: an incremental build once kept stale objects.
- Loading takes 20 to 50 s; "Do it" during that time fails with "still loading" and has to be repeated.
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
