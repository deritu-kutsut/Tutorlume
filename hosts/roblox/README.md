# Roblox Studio host

A Studio plugin that runs Tutorlume tutorials in a dock widget. The core is the Luau port in `ports/luau` (it passes the
same 20 conformance vectors as the C++ core).

Build and install:
```
lune run hosts/roblox/build        # writes dist/TutorlumeTutorial.rbxmx
```
Copy `dist/TutorlumeTutorial.rbxmx` into Studio's plugins folder (Plugins tab > Plugins Folder), restart Studio, then use the
**Tutorlume** toolbar button. Your own tutorials: `StringValue`s holding the JSON under `ServerStorage.TutorlumeTutorials`.
Progress is kept per tutorial with `plugin:SetSetting`.

Mapping: an object is a descendant of Workspace found by Name (and class); a "component" is a child instance
(`PointLight`, `Script`...). "Do it for me" is one Ctrl+Z step per action (ChangeHistoryService waypoints).

## Tests (no Studio needed)
```
lune run hosts/roblox/test         # Luau core + adapter + controller on Lune's Instance implementation
lune run hosts/roblox/build && lune run hosts/roblox/check_build   # plugin builds and every script compiles
```

## Not verified / limits
- Run in Roblox Studio (Windows, English UI, December 2026): the whole `first-part` tutorial, with one step done by hand and
  the rest with "Do it for me", the confirmation question, and Ctrl+Z undoing a change. The Lune test still fakes Selection
  and ChangeHistory. Other themes and languages were not tried in Studio.
- Plugins cannot open Studio panels, so the highlight is shown as text ("Look at: the Explorer window").
- `import_asset` is not supported. Only Workspace is searched.
- Property values: numbers, booleans, strings; `[r,g,b]` / `[x,y,z]` arrays for Color3 / Vector3 properties.
