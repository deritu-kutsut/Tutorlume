# Event model

Three mechanisms, used together:

| Mechanism | Use |
|---|---|
| Events (`Runtime.post`) | react immediately to changes |
| Snapshots (adapter queries) | check the real state |
| Conditions | decide whether a step is done |

**Events are hints, state is the truth.** `selection-matches`, `object-exists`, `component-exists` and `property-equals` read the adapter on every settle. `property-changed`, `event-received` and `action-succeeded` use the active step's event history (cleared when a step starts), and `property-changed` also requires the object to exist.

**Already done on entry.** When a step starts, its goal is checked once against the state with an empty history. If it already holds, the step waits for `step.confirm` instead of completing unseen (unless the tutorial sets `"onAlreadyDone": "advance"`); see `CORE_CONTRACTS.md`. Events never make a step already done: an event that arrives after the step started, even one queued in the same tick behind the event that completed the previous step, counts as usual. For state goals the event itself never mattered, only the state it reports.

## Standard events
| Type | Payload |
|---|---|
| `editor.selection.changed` | `{ "object": name }` |
| `editor.object.created` | `{ "object": name }` |
| `editor.component.added` | `{ "object": name, "component": name }` |
| `editor.property.changed` | `{ "object": name, "component": name?, "property": name }` |
| `step.confirm` | `{}` - sent by the host when the learner presses Confirm |
| anything else | free form, matched by `event-received` |

Events are bounded (`Policy.maxQueuedEvents`, default 1024). Extra events are dropped with `runtime.event_queue_full`.
