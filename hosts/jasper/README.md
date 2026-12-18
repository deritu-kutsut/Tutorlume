# JasperEngine host (MCP-client adapter)

Runs a Tutorlume tutorial against a running JasperEngine editor. The C++ core is loaded through its C ABI
(`tutorlume_tutorial` shared library); every question the core asks is answered by calling the editor's MCP tools with
`jasperengine-editor call --structured`. No third-party Python packages.

```
python jasper_host.py --tutorial ../../examples/first-object.tutorial.json --port 47615
```

Set `TUTORLUME_TUTORIAL_LIB` to the shared library if it is not under `build/`.

## Status: checked against a real editor (nightly-20261218, Windows, December 2026)
- The example tutorial runs to completion with "Do it for me", and steps done outside the tutorial are detected.
  The editor was served over MCP HTTP (`jasperengine-editor-cmd mcp --create <dir> --http-port 47615 --no-stdio`);
  changes "by hand" were made with MCP calls, not by clicking in the editor UI.
- `test_jasper_host.py` runs the same tutorial through the real core against a **fake** editor, no editor needed.
- A Rigidbody is added as a static body, and the inspector hides Mass until Body Type is Dynamic (the tutorial
  hints at it; "Do it for me" sets it).
- On Windows pass `--editor <path>/jasperengine-editor-cmd.exe`.
- Jasper has no event stream over MCP, so `events.subscribe` is reported unsupported and such steps fall back to
  manual confirmation.
- `editor.import_asset` is not supported; `editor.set_property` needs a component name.
- Terminal UI only. An in-editor panel needs a C++ module built in the editor's Docker toolchain.
