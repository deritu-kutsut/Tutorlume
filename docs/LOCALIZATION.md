# Localization and learner profiles (M9)

## String tables

A tutorial stays in one language-neutral file; every language is a **string table** named `<tutorial id>.<locale>.strings.json`,
placed next to the tutorial (schema `schemas/strings.schema.json`). No translated table ships with the examples or the hosts:
the repository is English only, and the host tests use the test-only pseudo-locale `en-XA` (English text marked with a
`[XA] ` prefix) under `tests/fixtures`:

```json
{ "schemaVersion": "1.0", "kind": "strings", "tutorialId": "first-object", "locale": "en-XA",
  "title": "[XA] ...", "description": "[XA] ...",
  "messages": { "manualFallback": "[XA] ...", "manualOnly": "[XA] ...", "actionCancelled": "[XA] ...", "actionFailed": "[XA] ...", "endlessLoop": "[XA] ...", "alreadyDone": "[XA] ..." },
  "steps": { "create-object": { "title": "[XA] ...", "description": "[XA] ...", "hint": "[XA] ..." } } }
```

- Only text is localized. Ids, goals, actions and branches are shared, so every language behaves identically.
- Missing texts keep the tutorial's own (default-language) text. The core reports `l10n.untranslated_step` (info) per step without a translation and `l10n.unknown_step` (warning) for ids that do not exist.
- A table for another tutorial is refused (`l10n.wrong_tutorial`) and changes nothing.
- `messages` replaces the texts the runtime itself produces (manual-confirmation notice, cancelled/failed action, endless-loop stop, and `alreadyDone`: the notice of a step that was already done when it was shown).

C ABI: `rte_localize(runtime, json)`. Locale negotiation, `rte_choose_locale(runtime, requested, availableJson, fallback)`:
exact match, then the same language (`pt-BR` -> `pt`), then any variant of the language (`pt` -> `pt-BR`), then the fallback; case and `_`/`-` are ignored.
A host lists the tables it ships, asks the editor for its language, negotiates, and applies the winner before `rte_start`.

## Learner profiles

`rte_set_profile(runtime, {"level":"beginner|intermediate|advanced","showHints":true})`.

- A step may list `"levels": ["beginner"]`. Steps not meant for the learner's level are skipped on entry (state `skipped`, no branches followed) and the tutorial continues with the next step. No `levels` means every level.
- `showHints: false` suppresses `hint` commands.
- The profile is a host preference, not saved progress: the host stores it and sets it before `rte_start` / restoring. Default: `beginner`, hints on, so tutorials without `levels` behave exactly as before.

Example: `examples/levels.tutorial.json`. Tests: `rte_tests` (C++), `lune run ports/luau/run_m9` (Luau port).

## Language, level and hints in each host

| Host | Where | Stored in | String tables from |
| --- | --- | --- | --- |
| Unity | Language / Level / Hints row at the top of Tools > Tutorlume Tutorials | `EditorPrefs` | any `*.strings.json` in the project or packages |
| Unreal | Language / Level combos and a Hints check box in the panel | per-project editor settings (`[Tutorlume.Tutorial]`) | `Content/Tutorials` of the plugin and `Content/Tutorlume/Tutorials` of the project |
| Roblox Studio | Language / Level / Hints buttons at the top of the dock widget | `plugin:SetSetting` | `Strings` folder of the plugin (`<tutorial id>.<locale>` StringValues) and `ServerStorage.TutorlumeStrings` |
| Jasper, Mine-imator (terminal) | `--language auto\|default\|<locale>`, `--level`, `--no-hints`, `--strings <dir>` | command line | `*.strings.json` next to the tutorial and each `--strings` folder |

"Auto" follows the editor's language and negotiates with the tables found (`pt-BR` uses `pt`). "Tutorial's own text" is the language of the tutorial file.
Changing a preference in a panel re-applies it to the open tutorial and keeps its progress (not when it has already finished). The core does not save the profile: each host keeps its own preference.

## Panel labels

Buttons, progress ("Step 2 of 5"), dialogs and terminal messages are translated by **UI tables** (kind `ui`, schema `schemas/ui.schema.json`):
`examples/ui/tutorlume.<locale>.ui.json` holds `{ "strings": { "<key>": "text with {0} placeholders" } }`. English is built into every host (and is
`examples/ui/tutorlume.en.ui.json`, the catalog of all keys); a table must translate every key and keep each key's `{n}` placeholders.
The language is the same preference as for tutorial texts: "Auto" follows the editor, a code picks that table, "Tutorial's own text" keeps English labels.
Only the English catalog ships: Roblox reads the tables straight from `examples/ui` when building, and Unity and Unreal ship copies
(`tests/check_ui_tables.py` checks they stay identical). The terminal hosts read `examples/ui` and any `--strings` folder.
The host tests use a test-only `en-XA` label table under `tests/fixtures/ui` (`tutorlume.en-XA.ui.json`, every label marked `[XA] `),
never copied into a package folder; `tests/check_ui_tables.py` also checks it.

## Not done yet

- The "tutorial file could not be read" message of the Unreal panel is still English; the Unity, Unreal and Roblox panels show the new labels only as far as the controllers and builds were tested.
- Panel labels are edited in the authoring tool ("Panel labels"); copy the saved table next to the host's tutorials.
- The panels have been compiled and exercised through their controllers/tests, but nobody has looked at the new selectors on screen (Unity window, Slate panel, Roblox dock widget).
- Conformance vectors cover levels and string tables (C++ and Luau run them); locale negotiation is tested by unit tests only.
