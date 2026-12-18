# Milestones

| ID | Milestone | Status |
|---|---|---|
| M0 | Specification and contracts (these docs) | done |
| M1 | Core: loader, state machine, events, conditions, actions, persistence, C ABI | done, 3 test suites green |
| M2 | Conformance vectors + simulated editor | done (20 vectors) |
| M3 | Unity host: EditorWindow, adapter (C# over the C ABI), native plugins for Windows x64, Linux x64 and universal macOS | done (EditMode tests green on 2021.3, 6000.0, 6000.5 on Windows); Linux/macOS libraries come from the CI job `unity-natives` and have not been loaded inside Unity on those systems |
| M4 | JasperEngine host: MCP-client adapter first (see PLATFORM_CAPABILITIES.md), in-editor panel later | MCP-client adapter written (`hosts/jasper`), passes with a fake editor and against a real editor (nightly-20261218, Windows, over MCP; the editor UI was not clicked by hand) |
| M5 | Roblox Studio: Luau port (`ports/luau`, 20 vectors) + plugin host (`hosts/roblox`) | plugin builds, its adapter passes under Lune, and the whole first-part tutorial was completed inside Roblox Studio |
| M6 | Authoring tool: node editor + step editor (`authoring/`) | built, validator matches the core on 33 cases; a tutorial built in the editor UI ran to completion on the core simulator; playing inside the editor is not built |
| M7 | Unreal Engine host (Slate) | plugin built and tested on UE 5.8 (automation test); panel checked on screen; tutorial played in the editor (create and select by hand, light added with Do it for me) |
| M8 | Mine-imator bridge (experimental, no official plugin API) | client + TCP/file transports; GML bridge patch built into a real Mine-imator and answers the read path; full tutorial run completed against the real app (Release and AddressSanitizer builds); see bridge/README.md |
| M9 | Localization (string tables, locale negotiation) and learner profiles (levels, hints) | core + C ABI + Luau port + schemas done and tested; language/level/hints selectors in the Unity, Unreal, Roblox panels and the terminal hosts (tested through controllers; Unity, Unreal and Roblox panels checked on screen in English and fitted to narrow widths); panel labels translatable; authoring tool edits levels and translations |

Demo target for M3+M4: `examples/first-object.tutorial.json` runs unchanged in Unity and JasperEngine.
