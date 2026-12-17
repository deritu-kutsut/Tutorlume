# Architecture decisions

**ADR-001 - Core language: C++20, standalone.** Matches JasperEngine (C++) and Unreal. No third party dependencies (own JSON parser). Exposed through a C ABI so C#, Lua and other hosts can use it.

**ADR-002 - Ports where native code is not allowed.** Roblox Studio plugins only run Luau, so Roblox gets a Luau port of the core. Any port is accepted only if it passes all conformance vectors. The same applies to a pure C# core for Unity if the native plugin route is not wanted.

**ADR-003 - Declarative JSON + JSON Schema.** Easy to validate, diff, generate from the authoring tool and localize. The loader is the authority; the schema is for tooling and is kept in sync with it by a unit test.

**ADR-004 - The core draws nothing.** It emits `UiCommand`s; hosts render them with the editor's own UI toolkit.

**ADR-005 - Deterministic runtime.** FIFO event queue, no threads, no clocks inside the core. All timing belongs to the host.

**ADR-006 - Fixed action catalog with risk levels.** See `ACTION_SECURITY.md`.

**ADR-007 - Honest capability degradation.** Missing capability → manual confirmation, never a silent pass.

**ADR-008 - License: MIT, free to use.** Independent from Ruvyxo Effects (which keeps its own license).
