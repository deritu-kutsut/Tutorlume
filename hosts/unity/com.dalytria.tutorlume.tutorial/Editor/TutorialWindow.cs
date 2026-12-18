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
        Theme _theme;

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
                GUILayout.Label(UiText.Get("language"), _theme.Label, GUILayout.Width(70), GUILayout.Height(24));
                int language = EditorGUILayout.Popup(codes.IndexOf(TutorialController.Language), names.ToArray(), _theme.Field);
                if (language >= 0 && codes[language] != TutorialController.Language) TutorialController.Language = codes[language];
            }
            using (new EditorGUILayout.HorizontalScope())
            {
                GUILayout.Label(UiText.Get("level"), _theme.Label, GUILayout.Width(70), GUILayout.Height(24));
                int level = EditorGUILayout.Popup(System.Array.IndexOf(TutorialController.Levels, TutorialController.Level), new[] { UiText.Get("beginner"), UiText.Get("intermediate"), UiText.Get("advanced") }, _theme.Field);
                if (level >= 0 && TutorialController.Levels[level] != TutorialController.Level) TutorialController.Level = TutorialController.Levels[level];
                bool hints = GUILayout.Toggle(TutorialController.Hints, UiText.Get("hints"), _theme.Chip, GUILayout.Width(80));
                if (hints != TutorialController.Hints) TutorialController.Hints = hints;
            }
        }

        void OnGUI()
        {
            if (_theme == null) _theme = new Theme();
            Theme.Fill(new Rect(0, 0, position.width, position.height), Theme.Background);
            using (new EditorGUILayout.VerticalScope(new GUIStyle { padding = new RectOffset(10, 10, 8, 8) }))
                Panel();
        }

        static string Caps(string text) => text.ToUpper(System.Globalization.CultureInfo.CurrentCulture);

        bool Chunky(string key, GUIStyle style, params GUILayoutOption[] options) => GUILayout.Button(Caps(UiText.Get(key)), style, options);

        void Panel()
        {
            using (new EditorGUILayout.HorizontalScope())
            {
                if (_paths.Count > 0) _selected = EditorGUILayout.Popup(_selected, _names.ToArray(), _theme.Field);
                else GUILayout.Label(UiText.Get("noTutorials"), _theme.Field);
                using (new EditorGUI.DisabledScope(_paths.Count == 0))
                    if (GUILayout.Button(UiText.Get("start"), _theme.Chip, GUILayout.Width(70))) LoadSelected();
                if (GUILayout.Button(UiText.Get("openFile"), _theme.Chip, GUILayout.Width(100)))
                {
                    string file = EditorUtility.OpenFilePanel("Open a tutorial", "", "json");
                    if (!string.IsNullOrEmpty(file)) TutorialController.Load(File.ReadAllText(file));
                }
                if (GUILayout.Button("↻", _theme.Chip, GUILayout.Width(26))) Refresh();
            }

            Preferences();
            GUILayout.Space(6);
            Theme.Fill(GUILayoutUtility.GetRect(1, 1, GUILayout.ExpandWidth(true)), Theme.Border);

            if (!string.IsNullOrEmpty(TutorialController.LoadError))
            {
                Card(_theme.ErrorBox, UiText.Get("invalidTutorial") + "\n" + TutorialController.LoadError);
                return;
            }
            if (TutorialController.Session == null)
            {
                Card(_theme.CardBox, UiText.Get("pickAndStart"));
                return;
            }

            _scroll = EditorGUILayout.BeginScrollView(_scroll);
            GUILayout.Space(8);
            GUILayout.Label(Caps(TutorialController.TutorialTitle), _theme.Heading);
            var step = TutorialController.Current;
            if (TutorialController.Completed)
            {
                using (new EditorGUILayout.VerticalScope(_theme.CardBox))
                {
                    GUILayout.Label(UiText.Get("completedTitle"), _theme.Title);
                    GUILayout.Label(UiText.Get("completedBody"), _theme.Body);
                }
            }
            else if (TutorialController.Failed)
                Card(_theme.ErrorBox, string.IsNullOrEmpty(step.Notice) ? UiText.Get("tutorialStopped") : step.Notice);
            else
            {
                GUILayout.Label(Caps(UiText.Get("stepOf", step.Index, step.Total)), _theme.Step);
                Rect bar = GUILayoutUtility.GetRect(1, 8, GUILayout.ExpandWidth(true));
                Theme.Fill(bar, Theme.Raised);
                bar.width *= step.Total == 0 ? 0 : (step.Index - 1f) / step.Total;
                Theme.Fill(bar, Theme.Accent);
                using (new EditorGUILayout.VerticalScope(_theme.CardBox))
                {
                    GUILayout.Label(step.Title, _theme.Title);
                    if (step.Description.Length > 0) GUILayout.Label(step.Description, _theme.Body);
                    if (step.Hint.Length > 0) Card(_theme.HintBox, step.Hint);
                    if (step.Notice.Length > 0) GUILayout.Label(step.Notice, _theme.Small);
                }
            }
            EditorGUILayout.EndScrollView();

            using (new EditorGUILayout.HorizontalScope())
            {
                using (new EditorGUI.DisabledScope(!TutorialController.Running))
                {
                    if (Chunky("showMe", _theme.Secondary)) TutorialController.ShowMe();
                    if (Chunky("doItForMe", _theme.Primary)) TutorialController.DoIt();
                }
            }
            // A second row: longer translations do not fit five buttons side by side.
            using (new EditorGUILayout.HorizontalScope())
            {
                using (new EditorGUI.DisabledScope(!TutorialController.Running))
                {
                    if (Chunky("confirmStep", _theme.Primary)) TutorialController.Confirm();
                    if (Chunky("skip", _theme.Secondary)) TutorialController.Skip();
                }
                if (Chunky("restart", _theme.Secondary)) TutorialController.Restart();
            }
        }

        void Card(GUIStyle box, string text)
        {
            using (new EditorGUILayout.VerticalScope(box)) GUILayout.Label(text, _theme.Body);
        }

        void LoadSelected()
        {
            if (_paths.Count == 0) return;
            TutorialController.Load(File.ReadAllText(_paths[_selected]));
        }
    }
}
