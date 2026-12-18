// Draws attention to editor windows for a semantic element id (partial support: a notification on the window).
using System;
using System.Collections.Generic;
using UnityEditor;
using UnityEngine;

namespace Tutorlume.Tutorials.Editor
{
    public static class HighlightService
    {
        static readonly Dictionary<string, string> WindowTypes = new Dictionary<string, string>
        {
            { "editor.hierarchy", "UnityEditor.SceneHierarchyWindow" },
            { "editor.inspector", "UnityEditor.InspectorWindow" },
            { "editor.inspector.add_component", "UnityEditor.InspectorWindow" },
            { "editor.scene_view", "UnityEditor.SceneView" },
            { "editor.project_browser", "UnityEditor.ProjectBrowser" },
            { "editor.console", "UnityEditor.ConsoleWindow" },
        };

        public static bool IsKnown(string elementId) => WindowTypes.ContainsKey(elementId);

        public static bool PanelKnown(string panel) => IsKnown("editor." + panel);

        // focus = true opens/focuses the window (user pressed Show me); false only marks windows that are already open.
        public static bool Highlight(string elementId, bool focus, string note = "Tutorial: look here")
        {
            if (!WindowTypes.TryGetValue(elementId, out var typeName)) return false;
            Type type = typeof(EditorWindow).Assembly.GetType(typeName);
            if (type == null) return false;
            EditorWindow window = null;
            if (focus) window = EditorWindow.GetWindow(type);
            else
            {
                var open = Resources.FindObjectsOfTypeAll(type);
                if (open.Length > 0) window = open[0] as EditorWindow;
            }
            if (window == null) return false;
            window.ShowNotification(new GUIContent(note), 3.0);
            return true;
        }
    }
}
