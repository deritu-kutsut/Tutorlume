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
`expect` keys: `session, step, stepState, steps, outcome, manualFallback, awaitingConfirmation, diagnostics, commands (in order), focused`.

A vector may set the host preferences `profile` (`level`, `showHints`) and `strings` (a string table), and expect the `stepText` and `hint` shown by an operation.

Run: `rte_conformance conformance/vectors` (also part of `ctest`).
