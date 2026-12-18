# Tutorlume Tutorial Author

Visual editor for `.tutorial.json` files. One static page, no build step, no dependencies, works offline.

Open `index.html` in a browser (or serve the folder: `python -m http.server`).

- **Graph**: every step is a node; drag to arrange. Dashed grey = default flow, blue = `goto`, amber = conditional branch.
  Node positions are kept in the browser (localStorage), never in the file.
- **Inspector**: edit tutorial info, step text, highlight, required capabilities, the goal (nested `all` / `any` / `not`
  conditions), "Show me" and "Do it for me" actions from the action catalog (risk shown), and next-step branches.
- **Learner levels**: per step, tick the levels it is shown to (none = every level).
- **Translations**: the Language selector in the header switches between the source text and a translation. "+ Language" adds one (`fr`, `pt-BR`...);
  the inspector then shows each text with its source underneath and an empty field to fill in (empty = the source text shows through), plus the
  runtime messages. The graph shows translated titles, the header shows how many texts are done, and problems from the string table are listed with their `l10n.*` codes.
  "Save strings" writes `<id>.<locale>.strings.json`; "Open…" accepts a tutorial and several string tables at once.
- **Panel labels**: the header button opens the translation table for the host panels' own buttons and messages (`kind: ui`).
  Each row shows the English text; empty rows stay in English; wrong `{0}` placeholders are flagged and block saving. "Save labels" writes `tutorlume.<locale>.ui.json`.
- **Problems**: live validation with the core's diagnostic codes; click one to jump to the step.
- **Open / Save**: reads and writes plain `*.tutorial.json`; empty optional fields are dropped.

## Tests
```
node authoring/test.mjs                                   # model + validator, shipped tutorials stay valid
TUTORLUME_TUTORIAL_LIB=<dll> python -I authoring/parity_test.py   # validator vs the C++ core: same verdict and codes (tutorials and string tables)
```

## Not done yet
- Playing a tutorial inside the editor (a dry run against the simulated editor).
- Importing node positions from other machines (layout is local).
- Undo/redo, copy/paste of steps.
- Translations are kept in the browser until saved.
