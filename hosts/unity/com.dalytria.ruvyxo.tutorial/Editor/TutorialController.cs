// Connects a TutorialSession to the Unity editor: forwards editor events, polls the runtime, keeps the UI state
// and saves progress. One tutorial runs at a time.
using System;
using System.Collections.Generic;
using UnityEditor;
using UnityEngine;

namespace Ruvyxo.Tutorials.Editor
{
    public static class TutorialController
    {
        public sealed class StepInfo
        {
            public string Title = "", Description = "", Hint = "", Notice = "";
            public int Index, Total;
        }

        const double PollSeconds = 0.25;
        const string PrefsPrefix = "Ruvyxo.Tutorial.State.";

        static TutorialSession _session;
        static Dictionary<string, Dictionary<string, object>> _steps = new Dictionary<string, Dictionary<string, object>>();
        static double _nextPoll;
        static string _loadError;

        public static StepInfo Current { get; private set; } = new StepInfo();
        public static string TutorialTitle { get; private set; } = "";
        public static bool Running => _session != null && !Completed && !Failed;
        public static bool Completed { get; private set; }
        public static bool Failed { get; private set; }
        public static string LoadError => _loadError;
        public static TutorialSession Session => _session;
        public static event Action Changed;

        // Asks before an automatic action that changes the project; replaced in tests.
        public static Func<string, bool> ConfirmDialog = action => EditorUtility.DisplayDialog("Ruvyxo Tutorial",
            "Run '" + action + "' for you? It changes your project (you can undo it with Ctrl+Z).", "Run it", "Cancel");

        public static bool Load(string tutorialJson)
        {
            Stop();
            _loadError = null;
            _session = TutorialSession.Create(tutorialJson, new UnityEditorAdapter(), out var error);
            if (_session == null) { _loadError = error; Changed?.Invoke(); return false; }
            var doc = (Dictionary<string, object>)MiniJson.Parse(tutorialJson);
            TutorialTitle = doc.TryGetValue("title", out var t) ? t as string ?? "" : "";
            _steps.Clear();
            foreach (var s in (List<object>)doc["steps"])
            {
                var step = (Dictionary<string, object>)s;
                _steps[(string)step["id"]] = step;
            }
            Completed = Failed = false;
            Current = new StepInfo();
            string saved = EditorPrefs.GetString(PrefsPrefix + _session.TutorialId, "");
            if (saved.Length > 0 && _session.Restore(saved)) { /* resumed */ }
            else _session.Start();
            Subscribe();
            Apply(_session.Tick());
            return true;
        }

        public static void Stop()
        {
            Unsubscribe();
            _session?.Dispose();
            _session = null;
            Changed?.Invoke();
        }

        public static void Restart()
        {
            if (_session == null) return;
            EditorPrefs.DeleteKey(PrefsPrefix + _session.TutorialId);
            Completed = Failed = false;
            _session.Restart();
            Apply(_session.Tick());
        }

        public static void ShowMe()
        {
            if (_session == null) return;
            _session.ShowMe();
            Pump();
        }

        public static void DoIt()
        {
            if (_session == null) return;
            var outcome = _session.DoIt();
            Pump(); // a confirmation request arrives as a command
            if (outcome == ActionOutcome.NeedsConfirmation) { /* handled while applying commands */ }
        }

        public static void Confirm() { _session?.Confirm(); Pump(); }
        public static void Skip() { _session?.Skip(); Pump(); }

        // Runs one poll now (also used by tests).
        public static void Pump()
        {
            if (_session == null) return;
            Apply(_session.Tick());
        }

        static void Apply(List<UiCommand> commands)
        {
            bool changed = false;
            foreach (var c in commands)
            {
                changed = true;
                switch (c.Kind)
                {
                    case "step_shown":
                        Current = new StepInfo { Title = c.Text, Index = c.Index, Total = c.Total };
                        if (_steps.TryGetValue(c.Step, out var step))
                        {
                            Current.Description = step.TryGetValue("description", out var d) ? d as string ?? "" : "";
                            Current.Hint = step.TryGetValue("hint", out var h) ? h as string ?? "" : "";
                        }
                        break;
                    case "highlight": HighlightService.Highlight(c.Element, false); break;
                    case "notice": Current.Notice = c.Text; break;
                    case "tutorial_completed": Completed = true; break;
                    case "tutorial_failed": Failed = true; Current.Notice = c.Text; break;
                    case "confirmation_needed":
                        bool accept = ConfirmDialog != null && ConfirmDialog(c.Text);
                        _session.ConfirmAction(accept);
                        Apply(_session.Tick());
                        return;
                }
            }
            if (changed && _session != null)
            {
                if (Completed) EditorPrefs.DeleteKey(PrefsPrefix + _session.TutorialId);
                else EditorPrefs.SetString(PrefsPrefix + _session.TutorialId, _session.Save());
                Changed?.Invoke();
            }
        }

        // ---- editor events -------------------------------------------------------------------------

        static void Subscribe()
        {
            Selection.selectionChanged += OnSelectionChanged;
            Undo.postprocessModifications += OnModifications;
            EditorApplication.update += OnUpdate;
            AssemblyReloadEvents.beforeAssemblyReload += Stop; // never leave native callbacks pointing at unloaded code
        }

        static void Unsubscribe()
        {
            Selection.selectionChanged -= OnSelectionChanged;
            Undo.postprocessModifications -= OnModifications;
            EditorApplication.update -= OnUpdate;
            AssemblyReloadEvents.beforeAssemblyReload -= Stop;
        }

        static void OnUpdate()
        {
            if (_session == null || EditorApplication.timeSinceStartup < _nextPoll) return;
            _nextPoll = EditorApplication.timeSinceStartup + PollSeconds;
            Pump();
        }

        static void OnSelectionChanged()
        {
            if (_session == null) return;
            var go = Selection.activeGameObject;
            if (go != null) _session.Post("editor.selection.changed", new Dictionary<string, object> { ["object"] = go.name });
        }

        static UndoPropertyModification[] OnModifications(UndoPropertyModification[] mods)
        {
            if (_session == null) return mods;
            foreach (var m in mods)
            {
                var target = m.currentValue.target as Component;
                if (target == null) continue;
                string path = m.currentValue.propertyPath ?? "";
                if (path.StartsWith("m_", StringComparison.Ordinal)) path = path.Substring(2);
                if (path.Length > 0) path = char.ToLowerInvariant(path[0]) + path.Substring(1);
                _session.Post("editor.property.changed", new Dictionary<string, object>
                {
                    ["object"] = target.gameObject.name, ["component"] = target.GetType().Name, ["property"] = path,
                });
            }
            return mods;
        }
    }
}
