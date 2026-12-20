# Core contracts

## EditorAdapter (C++: `runtime.hpp`)
| Method | Purpose |
|---|---|
| `name()` | adapter name for diagnostics |
| `capabilities()` | map capability id → `native / partial / emulated / unsupported` |
| `resolveObject(ObjectRef)` | semantic lookup → `Found / NotFound / Ambiguous / Unavailable / Unsupported`, opaque `handle`, `confidence` 0..1 |
| `selection()` | handle of the selected object, empty = none |
| `hasComponent(handle, component)` | component query |
| `getProperty(handle, component, property)` | JSON value or nothing |
| `execute(ActionSpec)` | run one catalog action through the editor's own API |

`Ambiguous` is never resolved silently: a goal that depends on it stays unsatisfied and the runtime reports `runtime.ambiguous_object`.

## Runtime
`Runtime(tutorial, adapter, policy)` then `start()`, `post(event)`, `tick() -> UiCommand[]`, `showMe()`, `doItForMe()`, `confirmAction(bool)`, `skip()`, `restart()`, `save()`, `restore()`, `snapshot()`.

Pipeline of `tick()`: for each queued event (FIFO) record it in the active step's history, then settle; finally settle once more because the editor state may have changed without an event. *Settle* = while the active step's goal holds: mark it completed, pick the next step (first matching branch, else the next in order), enter it.

Because events are processed one at a time, an event queued behind the one that completes a step is still seen by the next step.

### Steps that are already done (core 0.2)
When a step is entered and shown, its goal is evaluated once against the editor state, with the step's event history still empty. If it already holds (the project, or an earlier tutorial, did the work), the step is **already done**: it does not complete on its own. The runtime emits a `notice` with `messages.alreadyDone` ("Already done in your project. Read this step, then press Confirm step to continue.") and the step waits for `step.confirm`. Confirm step then completes it (state `completed`, not `skipped`) and its branches are followed as usual; Skip still skips it.

- Only state that is true on entry counts. Event-based goals (`property-changed`, `event-received`, `action-succeeded`) cannot hold on entry, so an event that arrives after the step was shown, including one queued behind the event that completed the previous step, completes the step as before. Goals that become true after the step was shown (the learner's work, Do it for me, an event) complete it at once.
- The decision is taken on entry, from state. When one learner action makes the shown step and the next one true at once (for example creating an object the editor also selects), the shown step completes and the next one is shown as already done, even if that action's later events are still queued.
- While a step waits as already done, its goal is not checked again: only `step.confirm` (or Skip) moves on. Show me works as usual. Do it for me completes the step without running its actions when the goal still holds; if the work was undone meanwhile, the step returns to normal detection and the actions run.
- Not affected: steps skipped by `levels`, steps whose goal is `manual` (or absent), and steps in manual fallback (a missing capability).
- `"onAlreadyDone": "advance"` at the top of a tutorial restores the behaviour of core 0.1: an already-done step completes at once, unseen. The default is `"confirm"`.
- Saved progress keeps the state (`"alreadyDone": true` next to `currentStep`), and restoring it shows the notice again. A restored step that was waiting normally is not re-checked as new: the learner already saw it, so a goal that holds now completes it. Progress saved by core 0.1 has no `alreadyDone` and resumes with normal detection. When the saved step no longer exists, the step the runtime resumes at is entered as new.
- `snapshot()` reports `alreadyDone`; hosts need nothing new beyond showing notices and the Confirm step button while a step runs.

### States
Session: `idle → running → completed | failed`. Step: `pending → waiting_for_detection → completed | skipped`. An already-done step stays in `waiting_for_detection` (with `alreadyDone` true) until it is confirmed or skipped.

### UiCommands
`step_shown, highlight, clear_highlight, hint, step_completed, tutorial_completed, tutorial_failed, confirmation_needed, notice`. The core never draws anything; the host renders these.

## Conditions (goal / branch `when`)
`manual, selection-matches, object-exists, component-exists, property-equals, property-changed, event-received, action-succeeded, all, any, not`.
`manual` completes on the `step.confirm` event. A step without a goal is manual. A goal that already holds when its step is shown waits for `step.confirm` too (see above).

## Capability negotiation
Each condition needs capabilities (for example `selection-matches` needs `selection.read` and `objects.inspect`). When the adapter reports one as `unsupported`, or a step lists it in `requires`, the step switches to manual confirmation, emits a notice and the diagnostic `runtime.capability_missing`.

Capabilities: `selection.read, objects.inspect, ui.highlight, actions.execute, actions.undo, events.subscribe, ui.blocking, timeline.inspect`.

## C ABI
`tutorlume_tutorial.h`. The host implements one callback, `request(user, json) -> json`, answering `capabilities`, `resolve`, `selection`, `has_component`, `get_property`, `execute`. All output strings are owned by the library until the next call on the same handle. See `tests/c_abi_test.c` for a complete host.

## Versioning
`schemaVersion` (document format), tutorial `version` (content), adapter version, `kCoreVersion`. They are independent; a tutorial keeps working when an adapter updates.
