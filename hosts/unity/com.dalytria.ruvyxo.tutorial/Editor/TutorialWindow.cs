// The tutorial panel: Tools > Ruvyxo Tutorials.
using System.Collections.Generic;
using System.IO;
using UnityEditor;
using UnityEngine;

namespace Ruvyxo.Tutorials.Editor
{
    public sealed class TutorialWindow : EditorWindow
    {
        readonly List<string> _paths = new List<string>();
        readonly List<string> _names = new List<string>();
        int _selected;
        Vector2 _scroll;
        GUIStyle _title, _body, _notice;

        [MenuItem("Tools/Ruvyxo Tutorials/Open")]
        public static void Open()
        {
            var window = GetWindow<TutorialWindow>("Ruvyxo Tutorial");
            window.minSize = new Vector2(320, 360);
            window.Show();
        }

        void OnEnable()
        {
            TutorialController.Changed += Repaint;
            Refresh();
        }

        void OnDisable() => TutorialController.Changed -= Repaint;

        void Refresh()
        {
            _paths.Clear();
            _names.Clear();
            foreach (var guid in AssetDatabase.FindAssets("t:TextAsset"))
            {
                string path = AssetDatabase.GUIDToAssetPath(guid);
                if (!path.EndsWith(".tutorial.json")) continue;
                _paths.Add(path);
                _names.Add(Path.GetFileName(path).Replace(".tutorial.json", ""));
            }
            _selected = Mathf.Clamp(_selected, 0, Mathf.Max(0, _paths.Count - 1));
        }

        static readonly Dictionary<string, string> LanguageNames = new Dictionary<string, string>
        {
            ["en"] = "English", ["es"] = "Español", ["pt"] = "Português", ["fr"] = "Français", ["de"] = "Deutsch",
            ["it"] = "Italiano", ["ja"] = "日本語", ["ko"] = "한국어", ["ru"] = "Русский", ["zh-CN"] = "简体中文",
        };

        static string LanguageLabel(string code) => code == "auto" ? "Auto" : code == "default" ? "Tutorial's own text" : LanguageNames.TryGetValue(code, out var n) ? n : code;

        // Locales that have a string table for the tutorial that is open (or selected in the list).
        List<string> Locales()
        {
            string id = TutorialController.Session != null ? TutorialController.Session.TutorialId
                : _paths.Count > 0 ? TutorialController.TutorialIdOf(File.ReadAllText(_paths[_selected])) : "";
            var locales = new List<string>(TutorialController.FindStringTables(id).Keys);
            locales.Sort();
            return locales;
        }

        void Preferences()
        {
            using (new EditorGUILayout.HorizontalScope())
            {
                var codes = new List<string> { "auto", "default" };
                codes.AddRange(Locales());
                if (!codes.Contains(TutorialController.Language)) codes.Add(TutorialController.Language);
                var names = codes.ConvertAll(LanguageLabel);
                EditorGUILayout.LabelField("Language", GUILayout.Width(60));
                int language = EditorGUILayout.Popup(codes.IndexOf(TutorialController.Language), names.ToArray());
                if (language >= 0 && codes[language] != TutorialController.Language) TutorialController.Language = codes[language];
                EditorGUILayout.LabelField("Level", GUILayout.Width(40));
                int level = EditorGUILayout.Popup(System.Array.IndexOf(TutorialController.Levels, TutorialController.Level), new[] { "Beginner", "Intermediate", "Advanced" });
                if (level >= 0 && TutorialController.Levels[level] != TutorialController.Level) TutorialController.Level = TutorialController.Levels[level];
                bool hints = GUILayout.Toggle(TutorialController.Hints, "Hints", GUILayout.Width(52));
                if (hints != TutorialController.Hints) TutorialController.Hints = hints;
            }
        }

        void Styles()
        {
            if (_title != null) return;
            _title = new GUIStyle(EditorStyles.boldLabel) { fontSize = 14, wordWrap = true };
            _body = new GUIStyle(EditorStyles.label) { wordWrap = true, richText = true };
            _notice = new GUIStyle(EditorStyles.helpBox) { wordWrap = true };
        }

        void OnGUI()
        {
            Styles();
            using (new EditorGUILayout.HorizontalScope(EditorStyles.toolbar))
            {
                if (_paths.Count > 0) _selected = EditorGUILayout.Popup(_selected, _names.ToArray(), EditorStyles.toolbarPopup);
                else GUILayout.Label("No *.tutorial.json found", EditorStyles.toolbarButton);
                using (new EditorGUI.DisabledScope(_paths.Count == 0))
                    if (GUILayout.Button("Start", EditorStyles.toolbarButton, GUILayout.Width(50))) LoadSelected();
                if (GUILayout.Button("Open file…", EditorStyles.toolbarButton, GUILayout.Width(70)))
                {
                    string file = EditorUtility.OpenFilePanel("Open a tutorial", "", "json");
                    if (!string.IsNullOrEmpty(file)) TutorialController.Load(File.ReadAllText(file));
                }
                if (GUILayout.Button("↻", EditorStyles.toolbarButton, GUILayout.Width(24))) Refresh();
            }

            Preferences();

            if (!string.IsNullOrEmpty(TutorialController.LoadError))
            {
                EditorGUILayout.HelpBox("The tutorial is not valid:\n" + TutorialController.LoadError, MessageType.Error);
                return;
            }
            if (TutorialController.Session == null)
            {
                EditorGUILayout.HelpBox("Pick a tutorial and press Start.", MessageType.Info);
                return;
            }

            _scroll = EditorGUILayout.BeginScrollView(_scroll);
            GUILayout.Space(6);
            GUILayout.Label(TutorialController.TutorialTitle, EditorStyles.centeredGreyMiniLabel);
            var step = TutorialController.Current;
            if (TutorialController.Completed)
            {
                GUILayout.Label("Tutorial completed!", _title);
                GUILayout.Label("Nice work. You can restart it or pick another tutorial.", _body);
            }
            else if (TutorialController.Failed)
            {
                EditorGUILayout.HelpBox(string.IsNullOrEmpty(step.Notice) ? "The tutorial stopped." : step.Notice, MessageType.Error);
            }
            else
            {
                Rect bar = GUILayoutUtility.GetRect(1, 6, GUILayout.ExpandWidth(true));
                EditorGUI.ProgressBar(bar, step.Total == 0 ? 0 : (step.Index - 1f) / step.Total, "");
                GUILayout.Label("Step " + step.Index + " of " + step.Total, EditorStyles.miniLabel);
                GUILayout.Label(step.Title, _title);
                if (step.Description.Length > 0) GUILayout.Label(step.Description, _body);
                if (step.Hint.Length > 0) EditorGUILayout.HelpBox(step.Hint, MessageType.None);
                if (step.Notice.Length > 0) GUILayout.Label(step.Notice, _notice);
            }
            EditorGUILayout.EndScrollView();

            using (new EditorGUILayout.HorizontalScope())
            {
                using (new EditorGUI.DisabledScope(!TutorialController.Running))
                {
                    if (GUILayout.Button("Show me")) TutorialController.ShowMe();
                    if (GUILayout.Button("Do it for me")) TutorialController.DoIt();
                    if (GUILayout.Button("Confirm")) TutorialController.Confirm();
                    if (GUILayout.Button("Skip")) TutorialController.Skip();
                }
                if (GUILayout.Button("Restart")) TutorialController.Restart();
            }
            GUILayout.Space(4);
        }

        void LoadSelected()
        {
            if (_paths.Count == 0) return;
            TutorialController.Load(File.ReadAllText(_paths[_selected]));
        }
    }
}
