# Conformance vectors

`conformance/vectors/*.json` describe a tutorial, an initial simulated editor, and a list of operations with expected observable results. **Every implementation of the engine (the C++ core, future C# / Luau ports, editor hosts) must pass the same vectors.** Timing and visuals are not compared; step states, session state, outcomes, diagnostics and the order of UI commands are.

Format:
```json
{ "name": "...", "tutorialFile": "../../examples/first-object.tutorial.json",   // or inline "tutorial"
  "policy": { "autoMaxRisk": 2 },
  "sim": { "capabilities": {}, "objects": [{ "name": "Player", "type": "GameObject", "components": [], "properties": {} }], "selection": "Player" },
  "steps": [ { "op": "start", "expect": { "step": "select-object" } } ] }
```
Operations: `start, restart, tick, flush, sim.select, sim.create, sim.add_component, sim.set_property, event, step_confirm, show_me, do_it, confirm_action, skip, save_restore`. After every operation the simulated editor's pending events are posted and the runtime ticks, unless `"hold": true` (use `flush` to release).
`expect` keys: `session, step, stepState, steps, outcome, manualFallback, alreadyDone, awaitingConfirmation, diagnostics, commands (in order), focused`.

A vector may set the host preferences `profile` (`level`, `showHints`) and `strings` (a string table), and expect the `stepText`, `hint` and `notice` shown by an operation (the text of the last such command; `""` when there was none).

Steps that are already done when shown (core 0.2): `already-done-waits-for-confirm`, `already-done-advance-option`, `done-after-shown-still-auto-completes` and `already-done-is-decided-on-entry`. Five older vectors relied on such a step completing unseen and were updated: `capability-fallback-manual`, `persistence-roundtrip`, `risk-needs-confirmation` and `selection-completes-step` now confirm those steps, and `endless-loop-is-stopped` sets `"onAlreadyDone": "advance"` (with the default, its looping step would wait for confirmation instead of looping).

The C++ runner, the Luau port (`lune run ports/luau/run_conformance`) and the GDScript port (`hosts/godot/tests/run_conformance.gd`) run every vector.

Run: `rte_conformance conformance/vectors` (also part of `ctest`).
