# Tutorlume

Free, MIT licensed framework for **interactive in-editor tutorials** (GDTour style) that run in several engines from one declarative JSON file: step-by-step guidance, detection of what the learner does, **Show me**, **Do it for me**, branching and saved progress.

> Status: **0.2.0.** The engine core, JSON Schema, C ABI, simulated editor and conformance vectors are done and tested. Editor hosts (Unity, Godot, JasperEngine, Roblox Studio, Unreal, Mine-imator) and the authoring tool are built but verified to different degrees: see [docs/MILESTONES.md](docs/MILESTONES.md).

## A tutorial in 30 seconds
```json
{ "schemaVersion": "1.0", "id": "first-object", "title": "Create your first object",
  "steps": [
    { "id": "create", "title": "Create an object named Player", "highlight": "editor.hierarchy",
      "goal": { "type": "object-exists", "object": { "name": "Player" } },
      "doIt": [{ "action": "editor.create_object", "args": { "name": "Player" } }] },
    { "id": "select", "title": "Select it",
      "goal": { "type": "selection-matches", "object": { "name": "Player" } } } ] }
```
Full example: [examples/first-object.tutorial.json](examples/first-object.tutorial.json).

## Build and test (C++20, CMake)
```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```
On Windows with Visual Studio Build Tools, `powershell -NoProfile -File build.ps1` sets up the environment and does all three.

Three suites run: unit tests (JSON, loader, runtime, schema consistency), 24 conformance vectors, and a C ABI test with a host written in plain C.

## Changes in 0.2.0
A step whose goal already holds when it is shown (the project, or an earlier tutorial, already did it) no longer completes unseen: it is shown with the notice "Already done in your project. Read this step, then press Confirm step to continue." and waits for **Confirm step**. Set `"onAlreadyDone": "advance"` at the top of a tutorial to keep the 0.1 behaviour. Details: [Core contracts](docs/CORE_CONTRACTS.md#steps-that-are-already-done-core-02).

## Using the core from C++
```cpp
Diagnostics diagnostics;
auto tutorial = loadTutorial(jsonText, diagnostics);       // validates and converts
SimEditor editor;                                          // or your own EditorAdapter
Runtime runtime(*tutorial, editor);
runtime.start();
runtime.post({"editor.selection.changed", payload});       // forward editor events
for (const UiCommand& c : runtime.tick()) render(c);       // draw what the core asks for
```
From other languages use the C ABI in [tutorlume_tutorial.h](core/include/tutorlume/tutorial/tutorlume_tutorial.h).

## Documentation
[Technical specification](docs/TECHNICAL_SPECIFICATION.md) · [Core contracts](docs/CORE_CONTRACTS.md) · [Element identification](docs/ELEMENT_IDENTIFICATION.md) · [Event model](docs/EVENT_MODEL.md) · [Action security](docs/ACTION_SECURITY.md) · [Compatibility](docs/COMPATIBILITY_POLICY.md) · [Conformance](docs/CONFORMANCE.md) · [Platform capabilities](docs/PLATFORM_CAPABILITIES.md) · [Decisions](docs/ARCHITECTURE_DECISIONS.md) · [Milestones](docs/MILESTONES.md)

## License
MIT.

## Packages

`python tools/package.py` builds one download per editor into `dist/release/` (Unity tarball, Roblox, JasperEngine,
Mine-imator, authoring tool); add `--unreal <engine folder>` for the precompiled Unreal plugin. It publishes nothing.
