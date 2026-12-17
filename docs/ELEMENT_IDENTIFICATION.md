# Element identification

Tutorials never use screen coordinates.

- **UI elements** are semantic ids, e.g. `editor.hierarchy`, `editor.inspector`, `editor.inspector.add_component`, `editor.scene_view`, `editor.project_browser`, `editor.toolbar.play`. The host maps an id to a real control and draws the highlight. Unknown ids simply produce no highlight; the step still works.
- **Objects** are semantic queries: `{ "name": "Main Camera", "objectType": "Camera" }`. The adapter resolves them and returns a handle with a confidence. Several matches return `Ambiguous`; add `objectType` to disambiguate.
- Handles are opaque and only valid while the object exists. Tutorials never store handles.
- A host that can only find an element by weaker means (text label, position in a layout) must report a lower `confidence`.
