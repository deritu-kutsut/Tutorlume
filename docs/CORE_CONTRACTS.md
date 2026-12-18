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

### States
Session: `idle → running → completed | failed`. Step: `pending → waiting_for_detection → completed | skipped`.

### UiCommands
`step_shown, highlight, clear_highlight, hint, step_completed, tutorial_completed, tutorial_failed, confirmation_needed, notice`. The core never draws anything; the host renders these.

## Conditions (goal / branch `when`)
`manual, selection-matches, object-exists, component-exists, property-equals, property-changed, event-received, action-succeeded, all, any, not`.
`manual` completes on the `step.confirm` event. A step without a goal is manual.

## Capability negotiation
Each condition needs capabilities (for example `selection-matches` needs `selection.read` and `objects.inspect`). When the adapter reports one as `unsupported`, or a step lists it in `requires`, the step switches to manual confirmation, emits a notice and the diagnostic `runtime.capability_missing`.

Capabilities: `selection.read, objects.inspect, ui.highlight, actions.execute, actions.undo, events.subscribe, ui.blocking, timeline.inspect`.

## C ABI
`tutorlume_tutorial.h`. The host implements one callback, `request(user, json) -> json`, answering `capabilities`, `resolve`, `selection`, `has_component`, `get_property`, `execute`. All output strings are owned by the library until the next call on the same handle. See `tests/c_abi_test.c` for a complete host.

## Versioning
`schemaVersion` (document format), tutorial `version` (content), adapter version, `kCoreVersion`. They are independent; a tutorial keeps working when an adapter updates.
