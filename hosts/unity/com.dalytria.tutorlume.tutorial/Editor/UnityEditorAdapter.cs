// Answers the core's questions about the Unity editor and executes catalog actions with Unity's own APIs.
using System;
using System.Collections.Generic;
using System.Reflection;
using UnityEditor;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace Tutorlume.Tutorials.Editor
{
    public sealed class UnityEditorAdapter : IEditorAdapter
    {
        readonly Dictionary<string, GameObject> _byHandle = new Dictionary<string, GameObject>();
        readonly Dictionary<GameObject, string> _handles = new Dictionary<GameObject, string>();
        static readonly Dictionary<string, Type> TypeCache = new Dictionary<string, Type>();
        int _next = 1;

        public string Handle(string requestJson)
        {
            var req = (Dictionary<string, object>)MiniJson.Parse(requestJson);
            switch (Str(req, "op"))
            {
                case "capabilities":
                    return MiniJson.Serialize(new Dictionary<string, object>
                    {
                        ["selection.read"] = "native", ["objects.inspect"] = "native", ["actions.execute"] = "native",
                        ["actions.undo"] = "native", ["events.subscribe"] = "native", ["ui.highlight"] = "partial",
                    });
                case "resolve": return Resolve(Sub(req, "object"));
                case "selection":
                    return MiniJson.Serialize(new Dictionary<string, object> { ["handle"] = Selection.activeGameObject ? HandleOf(Selection.activeGameObject) : "" });
                case "has_component":
                {
                    var go = ObjectOf(Str(req, "handle"));
                    var type = ResolveType(Str(req, "component"));
                    return MiniJson.Serialize(new Dictionary<string, object> { ["result"] = go != null && type != null && go.GetComponent(type) != null });
                }
                case "get_property": return GetProperty(req);
                case "check": return MiniJson.Serialize(new Dictionary<string, object> { ["result"] = TutorialExtensions.Check(Str(req, "name")) });
                case "execute": return Execute(Str(req, "action"), Sub(req, "args"));
            }
            return "{}";
        }

        // ---- helpers -------------------------------------------------------------------------------

        static string Str(Dictionary<string, object> d, string key) => d != null && d.TryGetValue(key, out var v) ? v as string ?? "" : "";
        static Dictionary<string, object> Sub(Dictionary<string, object> d, string key) => d != null && d.TryGetValue(key, out var v) ? v as Dictionary<string, object> : null;
        static string Ok() => "{\"ok\":true,\"error\":\"\"}";
        static string Fail(string why) => MiniJson.Serialize(new Dictionary<string, object> { ["ok"] = false, ["error"] = why });

        string HandleOf(GameObject go)
        {
            if (_handles.TryGetValue(go, out var h)) return h;
            h = "go-" + _next++;
            _handles[go] = h;
            _byHandle[h] = go;
            return h;
        }

        GameObject ObjectOf(string handle) => _byHandle.TryGetValue(handle ?? "", out var go) && go != null ? go : null;

        static IEnumerable<GameObject> Walk(GameObject go)
        {
            yield return go;
            foreach (Transform child in go.transform)
                foreach (var d in Walk(child.gameObject)) yield return d;
        }

        static IEnumerable<GameObject> AllObjects()
        {
            foreach (var root in SceneManager.GetActiveScene().GetRootGameObjects())
                foreach (var go in Walk(root)) yield return go;
        }

        public static Type ResolveType(string name)
        {
            if (string.IsNullOrEmpty(name)) return null;
            if (TypeCache.TryGetValue(name, out var cached)) return cached;
            Type best = null;
            foreach (var asm in AppDomain.CurrentDomain.GetAssemblies())
            {
                Type[] types;
                try { types = asm.GetTypes(); }
                catch (ReflectionTypeLoadException e) { types = e.Types; }
                foreach (var t in types)
                {
                    if (t == null || t.Name != name || !typeof(Component).IsAssignableFrom(t)) continue;
                    if (best == null || (t.Namespace == "UnityEngine" && best.Namespace != "UnityEngine")) best = t;
                }
            }
            TypeCache[name] = best;
            return best;
        }

        List<GameObject> Matches(string name, string objectType)
        {
            var list = new List<GameObject>();
            Type type = string.IsNullOrEmpty(objectType) || objectType == "GameObject" ? null : ResolveType(objectType);
            if (!string.IsNullOrEmpty(objectType) && objectType != "GameObject" && type == null) return list;
            foreach (var go in AllObjects())
            {
                if (go.name != name) continue;
                if (type != null && go.GetComponent(type) == null) continue;
                list.Add(go);
            }
            return list;
        }

        string Resolve(Dictionary<string, object> obj)
        {
            var matches = Matches(Str(obj, "name"), Str(obj, "objectType"));
            var answer = new Dictionary<string, object>();
            if (matches.Count == 0) { answer["status"] = "not_found"; answer["diagnostic"] = "no object named '" + Str(obj, "name") + "'"; }
            else if (matches.Count > 1) { answer["status"] = "ambiguous"; answer["diagnostic"] = matches.Count + " objects match"; }
            else { answer["status"] = "found"; answer["handle"] = HandleOf(matches[0]); answer["confidence"] = 1.0; }
            return MiniJson.Serialize(answer);
        }

        // ---- properties ----------------------------------------------------------------------------

        static Component FindComponent(GameObject go, string componentName, string property, out MemberInfo member)
        {
            member = null;
            if (!string.IsNullOrEmpty(componentName))
            {
                var type = ResolveType(componentName);
                var c = type != null ? go.GetComponent(type) : null;
                if (c != null) member = MemberOf(c.GetType(), property);
                return member != null ? c : null;
            }
            foreach (var c in go.GetComponents<Component>())
            {
                if (c == null) continue;
                member = MemberOf(c.GetType(), property);
                if (member != null) return c;
            }
            return null;
        }

        static MemberInfo MemberOf(Type type, string name)
        {
            const BindingFlags flags = BindingFlags.Public | BindingFlags.Instance | BindingFlags.IgnoreCase;
            return (MemberInfo)type.GetProperty(name, flags) ?? type.GetField(name, flags);
        }

        static object ReadMember(MemberInfo m, object target) => m is PropertyInfo p ? p.GetValue(target) : ((FieldInfo)m).GetValue(target);
        static Type MemberType(MemberInfo m) => m is PropertyInfo p ? p.PropertyType : ((FieldInfo)m).FieldType;

        static object ToJson(object value)
        {
            switch (value)
            {
                case null: return null;
                case bool _: case string _: case int _: case double _: return value;
                case float f: return (double)f;
                case long l: return (double)l;
                case Enum e: return e.ToString();
                case Vector3 v: return new Dictionary<string, object> { ["x"] = (double)v.x, ["y"] = (double)v.y, ["z"] = (double)v.z };
                case Vector2 v2: return new Dictionary<string, object> { ["x"] = (double)v2.x, ["y"] = (double)v2.y };
                case Color c: return new Dictionary<string, object> { ["r"] = (double)c.r, ["g"] = (double)c.g, ["b"] = (double)c.b, ["a"] = (double)c.a };
                default: return value.ToString();
            }
        }

        static bool FromJson(object json, Type target, out object result)
        {
            result = null;
            try
            {
                if (target == typeof(bool) && json is bool b) { result = b; return true; }
                if (target == typeof(string) && json is string s) { result = s; return true; }
                if (json is double d && (target.IsPrimitive || target == typeof(decimal))) { result = Convert.ChangeType(d, target); return true; }
                if (json is string name && target.IsEnum) { result = Enum.Parse(target, name, true); return true; }
                if (json is Dictionary<string, object> dict)
                {
                    float F(string k) => dict.TryGetValue(k, out var v) && v is double dv ? (float)dv : 0f;
                    if (target == typeof(Vector3)) { result = new Vector3(F("x"), F("y"), F("z")); return true; }
                    if (target == typeof(Vector2)) { result = new Vector2(F("x"), F("y")); return true; }
                    if (target == typeof(Color)) { result = new Color(F("r"), F("g"), F("b"), dict.ContainsKey("a") ? F("a") : 1f); return true; }
                }
            }
            catch (Exception) { /* falls through to "cannot convert" */ }
            return false;
        }

        string GetProperty(Dictionary<string, object> req)
        {
            var go = ObjectOf(Str(req, "handle"));
            var answer = new Dictionary<string, object> { ["found"] = false };
            if (go != null)
            {
                var c = FindComponent(go, Str(req, "component"), Str(req, "property"), out var member);
                if (c != null) { answer["found"] = true; answer["value"] = ToJson(ReadMember(member, c)); }
            }
            return MiniJson.Serialize(answer);
        }

        // ---- actions -------------------------------------------------------------------------------

        string Single(Dictionary<string, object> obj, out GameObject go)
        {
            go = null;
            var matches = Matches(Str(obj, "name"), Str(obj, "objectType"));
            if (matches.Count == 0) return "object not found: " + Str(obj, "name");
            if (matches.Count > 1) return "the object reference is ambiguous: " + Str(obj, "name");
            go = matches[0];
            return null;
        }

        string Execute(string action, Dictionary<string, object> args)
        {
            string problem;
            GameObject go;
            switch (action)
            {
                case "host.run":
                {
                    string error = TutorialExtensions.Run(Str(args, "name"));
                    return error == null ? Ok() : Fail(error);
                }
                case "editor.open_panel":
                    return HighlightService.PanelKnown(Str(args, "panel")) && HighlightService.Highlight("editor." + Str(args, "panel"), true, "Tutorial") ? Ok() : Fail("unknown panel '" + Str(args, "panel") + "'");
                case "editor.focus_element":
                    if (TutorialExtensions.Handles(Str(args, "element")))
                    {
                        string problem2 = TutorialExtensions.Run(Str(args, "element"));
                        return problem2 == null ? Ok() : Fail(problem2);
                    }
                    return HighlightService.Highlight(Str(args, "element"), true) ? Ok() : Fail("cannot highlight '" + Str(args, "element") + "' in this editor");
                case "editor.select_object":
                    problem = Single(Sub(args, "object"), out go);
                    if (problem != null) return Fail(problem);
                    Selection.activeGameObject = go;
                    return Ok();
                case "editor.create_object":
                {
                    var created = new GameObject(Str(args, "name"));
                    var type = ResolveType(Str(args, "objectType"));
                    if (type != null) created.AddComponent(type);
                    Undo.RegisterCreatedObjectUndo(created, "Tutorlume Tutorial: create " + created.name);
                    return Ok();
                }
                case "editor.add_component":
                {
                    problem = Single(Sub(args, "object"), out go);
                    if (problem != null) return Fail(problem);
                    var type = ResolveType(Str(args, "component"));
                    if (type == null) return Fail("unknown component type '" + Str(args, "component") + "'");
                    Undo.AddComponent(go, type);
                    return Ok();
                }
                case "editor.set_property":
                {
                    problem = Single(Sub(args, "object"), out go);
                    if (problem != null) return Fail(problem);
                    var c = FindComponent(go, Str(args, "component"), Str(args, "property"), out var member);
                    if (c == null) return Fail("property '" + Str(args, "property") + "' not found");
                    args.TryGetValue("value", out var json);
                    if (!FromJson(json, MemberType(member), out var value)) return Fail("cannot convert the value for '" + Str(args, "property") + "'");
                    Undo.RecordObject(c, "Tutorlume Tutorial: set " + Str(args, "property"));
                    if (member is PropertyInfo p) p.SetValue(c, value); else ((FieldInfo)member).SetValue(c, value);
                    EditorUtility.SetDirty(c);
                    return Ok();
                }
                case "editor.create_folder": return CreateFolder(Str(args, "path"));
                case "editor.import_asset": return Fail("import_asset is not supported by the Unity host yet");
            }
            return Fail("unsupported action " + action);
        }

        static string CreateFolder(string path)
        {
            path = (path ?? "").Replace('\\', '/').TrimEnd('/');
            if (path != "Assets" && !path.StartsWith("Assets/", StringComparison.Ordinal)) return Fail("folders must be inside Assets");
            if (path.Contains("..")) return Fail("invalid folder path");
            var parts = path.Split('/');
            string current = parts[0];
            for (int i = 1; i < parts.Length; i++)
            {
                string next = current + "/" + parts[i];
                if (!AssetDatabase.IsValidFolder(next)) AssetDatabase.CreateFolder(current, parts[i]);
                current = next;
            }
            return Ok();
        }
    }
}
