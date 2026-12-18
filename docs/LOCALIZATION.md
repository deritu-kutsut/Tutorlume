# Localization and learner profiles (M9)

## String tables

A tutorial stays in one language-neutral file; every language is a **string table** next to it
(`examples/strings/first-object.es.strings.json`, schema `schemas/strings.schema.json`):

```json
{ "schemaVersion": "1.0", "kind": "strings", "tutorialId": "first-object", "locale": "es",
  "title": "...", "description": "...",
  "messages": { "manualFallback": "...", "manualOnly": "...", "actionCancelled": "...", "actionFailed": "...", "endlessLoop": "..." },
  "steps": { "create-object": { "title": "...", "description": "...", "hint": "..." } } }
```

- Only text is localized. Ids, goals, actions and branches are shared, so every language behaves identically.
- Missing texts keep the tutorial's own (default-language) text. The core reports `l10n.untranslated_step` (info) per step without a translation and `l10n.unknown_step` (warning) for ids that do not exist.
- A table for another tutorial is refused (`l10n.wrong_tutorial`) and changes nothing.
- `messages` replaces the texts the runtime itself produces (manual-confirmation notice, cancelled/failed action, endless-loop stop).

C ABI: `rte_localize(runtime, json)`. Locale negotiation, `rte_choose_locale(runtime, requested, availableJson, fallback)`:
exact match, then the same language (`es-MX` -> `es`), then any variant of the language (`pt` -> `pt-BR`), then the fallback; case and `_`/`-` are ignored.
A host lists the tables it ships, asks the editor for its language, negotiates, and applies the winner before `rte_start`.

## Learner profiles

`rte_set_profile(runtime, {"level":"beginner|intermediate|advanced","showHints":true})`.

- A step may list `"levels": ["beginner"]`. Steps not meant for the learner's level are skipped on entry (state `skipped`, no branches followed) and the tutorial continues with the next step. No `levels` means every level.
- `showHints: false` suppresses `hint` commands.
- The profile is saved with the progress and restored with it. Default: `beginner`, hints on, so tutorials without `levels` behave exactly as before.

Example: `examples/levels.tutorial.json`. Tests: `rte_tests` (C++), `lune run ports/luau/run_m9` (Luau port).

## Not done yet

- No language/level picker in the Unity, Unreal, Roblox or Jasper panels, and the authoring tool does not edit string tables or `levels`.
- Conformance vectors do not cover levels/strings (the C++ and Luau ports are tested separately); other ports must be checked by hand.
