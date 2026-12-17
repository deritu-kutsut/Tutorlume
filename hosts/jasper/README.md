# JasperEngine host (MCP-client adapter)

Runs a Ruvyxo tutorial against a running JasperEngine editor. The C++ core is loaded through its C ABI
(`ruvyxo_tutorial` shared library); every question the core asks is answered by calling the editor's MCP tools with
`jasperengine-editor call --structured`. No third-party Python packages.

```
python jasper_host.py --tutorial ../../examples/first-object.tutorial.json --port 47615
```

Set `RUVYXO_TUTORIAL_LIB` to the shared library if it is not under `build/`.

## Status: written from the upstream source, NOT tested against a real editor
- `test_jasper_host.py` runs the example tutorial to completion through the real core against a **fake** editor that
  follows the response shapes assumed here. It proves the wiring only.
- Assumed and unverified: result shapes of `find_entities`, `get_selection` and `get_entity`; `focus_window` window
  names; that `find_entities` `component` filter accepts the object type.
- Jasper has no event stream over MCP, so `events.subscribe` is reported unsupported and such steps fall back to
  manual confirmation.
- `editor.import_asset` is not supported; `editor.set_property` needs a component name.
- Terminal UI only. An in-editor panel needs a C++ module built in the editor's Docker toolchain.
