# Ruvyxo Tutorial Author

Visual editor for `.tutorial.json` files. One static page, no build step, no dependencies, works offline.

Open `index.html` in a browser (or serve the folder: `python -m http.server`).

- **Graph**: every step is a node; drag to arrange. Dashed grey = default flow, blue = `goto`, amber = conditional branch.
  Node positions are kept in the browser (localStorage), never in the file.
- **Inspector**: edit tutorial info, step text, highlight, required capabilities, the goal (nested `all` / `any` / `not`
  conditions), "Show me" and "Do it for me" actions from the action catalog (risk shown), and next-step branches.
- **Problems**: live validation with the core's diagnostic codes; click one to jump to the step.
- **Open / Save**: reads and writes plain `*.tutorial.json`; empty optional fields are dropped.

## Tests
```
node authoring/test.mjs                                   # model + validator, shipped tutorials stay valid
RUVYXO_TUTORIAL_LIB=<dll> python -I authoring/parity_test.py   # validator vs the C++ core: same verdict and codes
```

## Not done yet
- Playing a tutorial inside the editor (a dry run against the simulated editor).
- Importing node positions from other machines (layout is local).
- Undo/redo, copy/paste of steps, localization editor.
