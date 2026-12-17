# Milestones

| ID | Milestone | Status |
|---|---|---|
| M0 | Specification and contracts (these docs) | done |
| M1 | Core: loader, state machine, events, conditions, actions, persistence, C ABI | done, 3 test suites green |
| M2 | Conformance vectors + simulated editor | done (14 vectors) |
| M3 | Unity host: EditorWindow, highlight overlay, adapter (C# over the C ABI) | planned |
| M4 | JasperEngine host (C++ module, same tutorial JSON as Unity) | planned |
| M5 | Roblox Studio: Luau port of the core + plugin host, passing the vectors with Lune | planned |
| M6 | Authoring tool: node editor + step editor, live test against the simulator | planned |
| M7 | Unreal Engine host (Slate) | planned |
| M8 | Mine-imator bridge (experimental, no official plugin API) | planned |
| M9 | Localization and learner profiles | planned |

Demo target for M3+M4: `examples/first-object.tutorial.json` runs unchanged in Unity and JasperEngine.
