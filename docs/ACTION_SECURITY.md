# Action security

A tutorial is **data**. A JSON file can only name actions from the catalog; it cannot call arbitrary functions, run scripts or touch the file system by itself.

| Action | Risk | Arguments |
|---|---|---|
| `editor.open_panel`, `editor.focus_element` | 0 | `panel` / `element` |
| `editor.select_object` | 1 | `object` |
| `editor.create_object`, `editor.add_component`, `editor.create_folder` | 2 | `name` / `object, component` / `path` |
| `editor.set_property` | 3 | `object, property, value` |
| `editor.import_asset` | 4 | `path` |

Rules enforced by the core:
1. The loader rejects unknown actions and missing arguments (`definition.unknown_action`, `definition.missing_argument`).
2. `show` (Show me) accepts risk 0-1 only (`definition.action_risk`).
3. `doIt` actions above `Policy.autoMaxRisk` (default 2) return `needs_confirmation` and emit `confirmation_needed`; nothing runs until `confirmAction(true)`.
4. **Risk 4 always needs confirmation**, whatever the policy says.
5. An adapter must execute actions with the editor's own API (undoable when possible), never by simulating the mouse.
6. Adapters must treat all strings in `args` as untrusted (paths must stay inside the project).
