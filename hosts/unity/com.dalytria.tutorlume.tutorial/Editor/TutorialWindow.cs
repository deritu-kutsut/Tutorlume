// The tutorial panel: Tools > Tutorlume Tutorials.
using System.Collections.Generic;
using System.IO;
using UnityEditor;
using UnityEngine;

namespace Tutorlume.Tutorials.Editor
{
    public sealed class TutorialWindow : EditorWindow
    {
        readonly List<string> _paths = new List<string>();
        readonly List<string> _names = new List<string>();
        int _selected;
        Vector2 _scroll;
        GUIStyle _title, _body, _notice;

        [MenuItem("Tools/Tutorlume Tutorials/Open")]
        public static void Open()
        {
            var window = GetWindow<TutorialWindow>("Tutorlume Tutorial");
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
            ["en"] = "English", ["es"] = "Spanish", ["pt"] = "Português", ["fr"] = "Français", ["de"] = "Deutsch",
            ["it"] = "Italiano", ["ja"] = "日本語", ["ko"] = "한국어", ["ru"] = "Русский", ["zh-CN"] = "简体中文",
        };

        static string LanguageLabel(string code) => code == "auto" ? UiText.Get("languageAuto") : code == "default" ? UiText.Get("languageDefault") : LanguageNames.TryGetValue(code, out var n) ? n : code;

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
            // Two rows: translated language and level names do not fit side by side in a narrow window.
            using (new EditorGUILayout.HorizontalScope())
            {
                var codes = new List<string> { "auto", "default" };
                codes.AddRange(Locales());
                if (!codes.Contains(TutorialController.Language)) codes.Add(TutorialController.Language);
                var names = codes.ConvertAll(LanguageLabel);
                EditorGUILayout.LabelField(UiText.Get("language"), GUILayout.Width(70));
                int language = EditorGUILayout.Popup(codes.IndexOf(TutorialController.Language), names.ToArray());
                if (language >= 0 && codes[language] != TutorialController.Language) TutorialController.Language = codes[language];
            }
            using (new EditorGUILayout.HorizontalScope())
            {
                EditorGUILayout.LabelField(UiText.Get("level"), GUILayout.Width(70));
                int level = EditorGUILayout.Popup(System.Array.IndexOf(TutorialController.Levels, TutorialController.Level), new[] { UiText.Get("beginner"), UiText.Get("intermediate"), UiText.Get("advanced") });
                if (level >= 0 && TutorialController.Levels[level] != TutorialController.Level) TutorialController.Level = TutorialController.Levels[level];
                bool hints = GUILayout.Toggle(TutorialController.Hints, UiText.Get("hints"), GUILayout.Width(70));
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
                else GUILayout.Label(UiText.Get("noTutorials"), EditorStyles.toolbarButton);
                using (new EditorGUI.DisabledScope(_paths.Count == 0))
                    if (GUILayout.Button(UiText.Get("start"), EditorStyles.toolbarButton, GUILayout.Width(70))) LoadSelected();
                if (GUILayout.Button(UiText.Get("openFile"), EditorStyles.toolbarButton, GUILayout.Width(100)))
                {
                    string file = EditorUtility.OpenFilePanel("Open a tutorial", "", "json");
                    if (!string.IsNullOrEmpty(file)) TutorialController.Load(File.ReadAllText(file));
                }
                if (GUILayout.Button("↻", EditorStyles.toolbarButton, GUILayout.Width(24))) Refresh();
            }

            Preferences();

            if (!string.IsNullOrEmpty(TutorialController.LoadError))
            {
                EditorGUILayout.HelpBox(UiText.Get("invalidTutorial") + "\n" + TutorialController.LoadError, MessageType.Error);
                return;
            }
            if (TutorialController.Session == null)
            {
                EditorGUILayout.HelpBox(UiText.Get("pickAndStart"), MessageType.Info);
                return;
            }

            _scroll = EditorGUILayout.BeginScrollView(_scroll);
            GUILayout.Space(6);
            GUILayout.Label(TutorialController.TutorialTitle, EditorStyles.centeredGreyMiniLabel);
            var step = TutorialController.Current;
            if (TutorialController.Completed)
            {
                GUILayout.Label(UiText.Get("completedTitle"), _title);
                GUILayout.Label(UiText.Get("completedBody"), _body);
            }
            else if (TutorialController.Failed)
            {
                EditorGUILayout.HelpBox(string.IsNullOrEmpty(step.Notice) ? UiText.Get("tutorialStopped") : step.Notice, MessageType.Error);
            }
            else
            {
                Rect bar = GUILayoutUtility.GetRect(1, 6, GUILayout.ExpandWidth(true));
                EditorGUI.ProgressBar(bar, step.Total == 0 ? 0 : (step.Index - 1f) / step.Total, "");
                GUILayout.Label(UiText.Get("stepOf", step.Index, step.Total), EditorStyles.miniLabel);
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
                    if (GUILayout.Button(UiText.Get("showMe"))) TutorialController.ShowMe();
                    if (GUILayout.Button(UiText.Get("doItForMe"))) TutorialController.DoIt();
                }
            }
            // A second row: longer translations do not fit five buttons side by side.
            using (new EditorGUILayout.HorizontalScope())
            {
                using (new EditorGUI.DisabledScope(!TutorialController.Running))
                {
                    if (GUILayout.Button(UiText.Get("confirmStep"))) TutorialController.Confirm();
                    if (GUILayout.Button(UiText.Get("skip"))) TutorialController.Skip();
                }
                if (GUILayout.Button(UiText.Get("restart"))) TutorialController.Restart();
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
