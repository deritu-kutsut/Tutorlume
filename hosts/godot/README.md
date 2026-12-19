# Godot host

Tutorlume as a Godot 4 editor addon: a dock that runs `*.tutorial.json` files against the edited scene. The core
is a GDScript port (`addons/tutorlume/core.gd`, `runtime.gd`), so there is nothing to compile.

## Install
Copy `addons/tutorlume` into your project and enable it in **Project Settings > Plugins**. Your own tutorials go
in `res://tutorlume_tutorials/`; the progress is saved in `user://`.

## Plug a tool's tutorials in
No dependency on this addon is needed. Set the Engine metadata `tutorlume_hosts` to
`{ "<prefix>": object }`, where the object has `check(name) -> bool`, `run(name) -> String` (an error, or ""),
`tutorial_dir() -> String` and optionally `step_entered()`. See `adapter.gd`.

## Limits
- Components are child nodes (`Rigidbody` means `RigidBody3D`, and so on; see `ALIASES` in `adapter.gd`).
- There is no editor event stream, so event-based goals fall back to manual confirmation.
- `editor.import_asset` is not supported.

## Tests
```
godot --headless --path hosts/godot --script res://tests/run_conformance.gd
godot --headless --path hosts/godot --script res://tests/run_host.gd
```
