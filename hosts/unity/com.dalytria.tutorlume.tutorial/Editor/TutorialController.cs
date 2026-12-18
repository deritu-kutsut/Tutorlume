// Connects a TutorialSession to the Unity editor: forwards editor events, polls the runtime, keeps the UI state
// and saves progress. One tutorial runs at a time.
using System;
using System.Collections.Generic;
using System.IO;
using UnityEditor;
using UnityEngine;

namespace Tutorlume.Tutorials.Editor
{
    public static class TutorialController
    {
        public sealed class StepInfo
        {
            public string Title = "", Description = "", Hint = "", Notice = "";
            public int Index, Total;
        }

        const double PollSeconds = 0.25;
        const string PrefsPrefix = "Tutorlume.Tutorial.State.";
        const string LanguageKey = "Tutorlume.Tutorial.Language"; // "auto", "default" (the tutorial's own text) or a locale code
        const string LevelKey = "Tutorlume.Tutorial.Level";
        const string HintsKey = "Tutorlume.Tutorial.Hints";
        public static readonly string[] Levels = { "beginner", "intermediate", "advanced" };

        static string _json;
        static Dictionary<string, string> _tables = new Dictionary<string, string>();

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

        // ---- learner preferences (stored per user, applied to the open tutorial keeping its progress) ----

        public static string Language
        {
            get => EditorPrefs.GetString(LanguageKey, "auto");
            set { EditorPrefs.SetString(LanguageKey, value); Reload(); }
        }

        public static string Level
        {
            get { string v = EditorPrefs.GetString(LevelKey, "beginner"); return Array.IndexOf(Levels, v) >= 0 ? v : "beginner"; }
            set { if (Array.IndexOf(Levels, value) < 0) return; EditorPrefs.SetString(LevelKey, value); Reload(); }
        }

        public static bool Hints
        {
            get => EditorPrefs.GetInt(HintsKey, 1) != 0;
            set { EditorPrefs.SetInt(HintsKey, value ? 1 : 0); Reload(); }
        }

        // Locale -> string table JSON for a tutorial id, found among the *.strings.json files of the project and packages.
        public static Dictionary<string, string> FindStringTables(string tutorialId)
        {
            var found = new Dictionary<string, string>();
            foreach (var guid in AssetDatabase.FindAssets("t:TextAsset"))
            {
                string path = AssetDatabase.GUIDToAssetPath(guid);
                if (!path.EndsWith(".strings.json", StringComparison.OrdinalIgnoreCase)) continue;
                try
                {
                    string text = File.ReadAllText(path);
                    if (!(MiniJson.Parse(text) is Dictionary<string, object> doc)) continue;
                    if ((doc.TryGetValue("tutorialId", out var id) ? id as string : null) != tutorialId) continue;
                    if (doc.TryGetValue("locale", out var locale) && locale is string code && code.Length > 0) found[code] = text;
                }
                catch (Exception) { /* an unreadable table is ignored; the others still work */ }
            }
            return found;
        }

        public static string TutorialIdOf(string tutorialJson)
        {
            try { return MiniJson.Parse(tutorialJson) is Dictionary<string, object> doc && doc.TryGetValue("id", out var v) ? v as string ?? "" : ""; }
            catch (FormatException) { return ""; }
        }

        // The locale whose table applies for the current Language preference, or null for the tutorial's own text.
        public static string EffectiveLocale(IDictionary<string, string> tables)
        {
            string language = Language;
            if (language == "default") return null;
            if (language != "auto") return tables.ContainsKey(language) ? language : null;
            string chosen = TutorialSession.ChooseLocale(System.Globalization.CultureInfo.CurrentUICulture.Name, new List<string>(tables.Keys), "");
            return chosen.Length > 0 ? chosen : null;
        }

        static void Reload()
        {
            if (_session == null || _json == null || Completed) { Changed?.Invoke(); return; }
            Pump();
            if (_session != null) EditorPrefs.SetString(PrefsPrefix + _session.TutorialId, _session.Save()); // keep progress
            Load(_json);
        }

        // Asks before an automatic action that changes the project; replaced in tests.
        public static Func<string, bool> ConfirmDialog = action => EditorUtility.DisplayDialog("Tutorlume Tutorial",
            UiText.Get("confirmAction"), UiText.Get("confirmYes"), UiText.Get("confirmNo"));

        public static bool Load(string tutorialJson)
        {
            Stop();
            _loadError = null;
            _session = TutorialSession.Create(tutorialJson, new UnityEditorAdapter(), out var error);
            if (_session == null) { _loadError = error; Changed?.Invoke(); return false; }
            _json = tutorialJson;
            _tables = FindStringTables(_session.TutorialId);
            _session.SetProfile(Level, Hints);
            string locale = EffectiveLocale(_tables);
            if (locale != null) _session.Localize(_tables[locale]);
            var doc = (Dictionary<string, object>)MiniJson.Parse(tutorialJson);
            TutorialTitle = doc.TryGetValue("title", out var t) ? t as string ?? "" : "";
            _steps.Clear();
            foreach (var s in (List<object>)doc["steps"])
            {
                var step = (Dictionary<string, object>)s;
                _steps[(string)step["id"]] = step;
            }
            if (locale != null && MiniJson.Parse(_tables[locale]) is Dictionary<string, object> table)
            {
                // The core localizes titles, hints and its own messages; step descriptions are shown by this host, so overlay them too.
                if (table.TryGetValue("title", out var tt) && tt is string localizedTitle) TutorialTitle = localizedTitle;
                if (table.TryGetValue("steps", out var st) && st is Dictionary<string, object> stepTexts)
                    foreach (var pair in stepTexts)
                        if (_steps.TryGetValue(pair.Key, out var target) && pair.Value is Dictionary<string, object> texts && texts.TryGetValue("description", out var desc))
                            target["description"] = desc;
            }
            Completed = Failed = false;
            Current = new StepInfo();
            string saved = EditorPrefs.GetString(PrefsPrefix + _session.TutorialId, "");
            // A finished tutorial emits no commands when resumed, so the completed state is set here.
            if (saved.Length > 0 && _session.Restore(saved)) Completed = saved.Contains("\"session\":\"completed\"");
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
                        }
                        break;
                    case "hint": Current.Hint = c.Text; break;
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
