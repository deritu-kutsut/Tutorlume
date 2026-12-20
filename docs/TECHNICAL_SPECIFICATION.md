# Tutorlume - Technical specification (v0.2)

Tutorlume is a **free, MIT licensed** framework for building interactive, in-editor tutorials in the style of GDQuest's GDTour, for any editor or engine.

## Goals
- Write a tutorial **once** as declarative JSON; every supported editor runs it.
- Teach by doing: detect what the learner did, validate it, offer **Show me** and **Do it for me**.
- Be deterministic and testable without opening an editor (simulated editor + conformance vectors).
- Degrade honestly: if an editor cannot verify a step, the step falls back to manual confirmation.

## Non-goals (0.1)
- No visual recognition, AI inference or mouse simulation. Detection uses editor state and events only.
- No arbitrary code in tutorials. A tutorial is data; actions come from a fixed, typed catalog.

## Components
| Component | Status in 0.1 |
|---|---|
| Core runtime (C++20): model, loader, state machine, events, conditions, action dispatcher, persistence | implemented, tested |
| JSON Schema (`schemas/tutorial.schema.json`) | implemented, kept in sync with the loader by a test |
| C ABI (`tutorlume_tutorial.h`) for hosts written in C#, C++, Lua bridges | implemented, tested with a C host |
| Simulated editor + conformance vectors | implemented (24 vectors) |
| Editor adapters (Unity, JasperEngine, Roblox, Unreal, Mine-imator) | **planned**, see `MILESTONES.md` |
| Authoring tool (node editor + step editor) | **planned** |

## Terms
- **Tutorial**: an ordered list of steps with optional branching.
- **Step**: title, description, optional highlight, a *goal* (condition), optional *show* and *doIt* actions.
- **Goal**: a condition evaluated against the real editor state (never only against events). A goal that already holds when its step is shown does not skip the step: the learner reads it and confirms it (`onAlreadyDone`, see `CORE_CONTRACTS.md`).
- **Adapter**: the editor-specific object implementing `EditorAdapter` (`CORE_CONTRACTS.md`).
- **Host**: the editor extension that owns the UI, creates the adapter and renders `UiCommand`s.

## Data flow
```
editor events ─► host ─► Runtime.post() ─┐
                                         ├─► Runtime.tick(): process events one by one,
editor state  ◄─ adapter (snapshots) ◄───┘   evaluate goal, transition, emit UiCommands ─► host renders
```
