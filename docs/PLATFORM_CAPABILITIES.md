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
