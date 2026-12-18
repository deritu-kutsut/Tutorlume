# Platform capabilities

Values mean *what the platform's extension API allows*, taken from public documentation. Only the **simulator** and the **C test host** are verified in this repository; nothing else is claimed as working.

| Capability | Unity | Unreal | Roblox Studio | JasperEngine | Mine-imator |
|---|---|---|---|---|---|
| Panel for the tutorial | EditorWindow / UI Toolkit | Slate tab | DockWidgetPluginGui | editor UI module | needs a bridge |
| Native highlight of editor UI | to build | to build | to build | to build | to build |
| Selection | `Selection` | editor selection | `Selection` | editor selection | bridge |
| Inspect objects | yes | yes | DataModel | ECS | bridge |
| Execute actions | editor API | editor API + transactions | plugin API + `ChangeHistoryService` | editor / MCP tools | bridge |
| Undo | `Undo` | transactions | `ChangeHistoryService` | to check | bridge |
| Core hosting | C ABI native plugin or C# port | native C++ | **Luau port** (ADR-002) | native C++ | bridge process |

Mine-imator has no documented plugin API; it stays experimental until a supported bridge exists.

## JasperEngine findings (checked against the upstream repository, December 2026)
- From source the editor is built with CMake or with `tools/build.sh` inside Docker images.
- The editor already ships an **MCP server** (stdio or HTTP, `jasperengine-editor mcp --project <dir>` and `jasperengine-editor call <tool>`), with scene, entity and component tools.
- Nightly releases ship a ready-to-run Windows editor (`jasperengine-editor-cmd.exe`), so no Docker build is needed to test the adapter.
- Consequence for M4: the first Jasper host should be an **MCP-client adapter** (an external process that implements `EditorAdapter` by calling those tools and drives the core through the C ABI). It needs no editor rebuild. An in-editor panel (C++ module) is a second step that requires building the editor in Docker.
- Not verified yet: the exact MCP tool names and argument shapes for selection, object lookup and property access; these must be read from `call <tool> --help` on a running editor before writing the adapter.
