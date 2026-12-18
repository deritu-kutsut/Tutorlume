// Panel labels: English is built in; other languages come from *.ui.json tables (kind "ui", see docs/LOCALIZATION.md).
using System;
using System.Collections.Generic;
using System.IO;
using UnityEditor;

namespace Tutorlume.Tutorials.Editor
{
    public static class UiText
    {
        public static readonly Dictionary<string, string> Defaults = new Dictionary<string, string>
        {
            ["stepOf"] = "Step {0} of {1}",
            ["showMe"] = "Show me",
            ["doItForMe"] = "Do it for me",
            ["confirmStep"] = "Confirm step",
            ["skip"] = "Skip",
            ["restart"] = "Restart",
            ["allTutorials"] = "All tutorials",
            ["start"] = "Start",
            ["chooseTutorial"] = "Choose a tutorial",
            ["openFile"] = "Open file…",
            ["noTutorials"] = "No *.tutorial.json found",
            ["pickAndStart"] = "Pick a tutorial and press Start.",
            ["fileUnreadable"] = "The tutorial file could not be read.",
            ["invalidTutorial"] = "The tutorial is not valid:",
            ["language"] = "Language",
            ["level"] = "Level",
            ["hints"] = "Hints",
            ["languageAuto"] = "Auto",
            ["languageDefault"] = "Tutorial's own text",
            ["beginner"] = "Beginner",
            ["intermediate"] = "Intermediate",
            ["advanced"] = "Advanced",
            ["completedTitle"] = "Tutorial completed!",
            ["completedBody"] = "Nice work. You can restart it or pick another tutorial.",
            ["tutorialStopped"] = "The tutorial stopped.",
            ["confirmAction"] = "This action changes your project (you can undo it with Ctrl+Z). Let the tutorial do it?",
            ["confirmYes"] = "Yes, do it",
            ["confirmNo"] = "No",
            ["actionFailed"] = "The automatic action failed. Do this step by hand.",
            ["handOnly"] = "This step has to be done by hand.",
            ["lookAt"] = "Look at: {0}",
            ["windowExplorer"] = "the Explorer window",
            ["windowProperties"] = "the Properties window",
            ["windowOutput"] = "the Output window",
            ["commandsHelp"] = "Commands: [s]how me  [d]o it for me  [c]onfirm step  s[k]ip  [q]uit. Press Enter to refresh.",
            ["terminalStep"] = "Step {0}/{1}: {2}",
            ["terminalConfirm"] = "Run '{0}' for you? It changes your project.",
            ["terminalCompleted"] = "Tutorial completed!",
            ["terminalStopped"] = "Tutorial stopped: {0}",
            ["terminalYesNo"] = "[y/N]",
        };

        static Dictionary<string, Dictionary<string, string>> _tables;
        static string _cacheKey;
        static Dictionary<string, string> _cache;

        // Locale -> labels found among the *.ui.json files of the project and packages.
        static Dictionary<string, Dictionary<string, string>> Tables()
        {
            if (_tables != null) return _tables;
            _tables = new Dictionary<string, Dictionary<string, string>>();
            foreach (var guid in AssetDatabase.FindAssets("t:TextAsset"))
            {
                string path = AssetDatabase.GUIDToAssetPath(guid);
                if (!path.EndsWith(".ui.json", StringComparison.OrdinalIgnoreCase)) continue;
                try
                {
                    if (!(MiniJson.Parse(File.ReadAllText(path)) is Dictionary<string, object> doc)) continue;
                    if (!(doc.TryGetValue("kind", out var kind) && kind as string == "ui")) continue;
                    if (!(doc.TryGetValue("locale", out var locale) && locale is string code && code.Length > 0)) continue;
                    if (!(doc.TryGetValue("strings", out var strings) && strings is Dictionary<string, object> map)) continue;
                    var labels = new Dictionary<string, string>();
                    foreach (var pair in map) if (pair.Value is string text) labels[pair.Key] = text;
                    _tables[code] = labels;
                }
                catch (Exception) { /* an unreadable table is ignored; English stays available */ }
            }
            return _tables;
        }

        public static void Reload() { _tables = null; _cacheKey = null; }

        // The labels for the Language preference ("auto" follows the editor's language; "default" keeps English).
        static Dictionary<string, string> Current()
        {
            string language = TutorialController.Language;
            string requested = language == "auto" ? System.Globalization.CultureInfo.CurrentUICulture.Name : language;
            if (_cacheKey == requested && _cache != null) return _cache;
            _cacheKey = requested;
            _cache = null;
            if (language != "default")
            {
                var tables = Tables();
                string locale = TutorialSession.ChooseLocale(requested, new List<string>(tables.Keys), "");
                if (locale.Length > 0) _cache = tables[locale];
            }
            if (_cache == null) _cache = new Dictionary<string, string>();
            return _cache;
        }

        // Get("stepOf", 2, 5) -> "Step 2 of 5"; {0}, {1}... are replaced by the arguments.
        public static string Get(string key, params object[] args)
        {
            if (!Current().TryGetValue(key, out var text) && !Defaults.TryGetValue(key, out text)) text = key;
            for (int i = 0; i < args.Length; i++) text = text.Replace("{" + i + "}", Convert.ToString(args[i]));
            return text;
        }
    }
}
