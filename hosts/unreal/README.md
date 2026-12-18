# Unreal Engine host

Editor plugin `TutorlumeTutorial` (module `TutorlumeTutorialEditor`, Win64). It loads the C++ core as `tutorlume_tutorial.dll`
(static CRT, C ABI only, so it never mixes with the engine's runtime) and answers the core's requests against the real
editor: actors of the editor world (by label and class), their components, reflected properties, selection, undoable
actions (`FScopedTransaction`).

Install: copy `TutorlumeTutorial/` into `<Project>/Plugins/`, open the project, then **Tools > Tutorlume Tutorials**.
Tutorials come from `TutorlumeTutorial/Content/Tutorials/*.tutorial.json` and `<Project>/Content/Tutorlume/Tutorials/`.
Progress is saved in `<Project>/Saved/Tutorlume/<tutorial id>.state.json`.

## Status (checked)
- Builds with UnrealBuildTool on UE 5.8 (MSVC 14.44).
- Automation test `Tutorlume.Tutorial.FirstActor` passes in the headless editor: the tutorial runs to completion and the
  actor and its PointLightComponent really exist in the level afterwards.
```
UnrealEditor-Cmd.exe <Project>.uproject -ExecCmds="Automation RunTests Tutorlume.Tutorial; Quit" -nullrhi -unattended
```

## Not verified / limits
- The Slate panel compiles but was **not looked at on screen**.
- Highlight is partial: the needed tab (Outliner, Details, Output Log) is brought forward; controls are not outlined.
- Windows x64 only (the core DLL is only built for it). `editor.import_asset` is not supported.
- Component names accept `PointLight`, `PointLightComponent`, `UPointLightComponent`; actor types accept `Actor`,
  `StaticMeshActor`, ... The Unity example (`Rigidbody`) does not exist in Unreal, so the plugin ships
  `first-actor.tutorial.json` instead.
