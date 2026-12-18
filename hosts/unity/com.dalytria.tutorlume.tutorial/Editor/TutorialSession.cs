// A running tutorial: owns the native runtime and the editor adapter that answers its questions.
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;

namespace Tutorlume.Tutorials.Editor
{
    public enum ActionOutcome { Executed = 0, NeedsConfirmation = 1, Denied = 2, Failed = 3, Unsupported = 4 }

    public sealed class UiCommand
    {
        public string Kind, Step, Text, Element;
        public int Index, Total;
    }

    public sealed class TutorialSession : IDisposable
    {
        IntPtr _runtime;
        IntPtr _hostName;
        IntPtr _answer;
        readonly Native.RequestFn _callback; // kept alive for as long as the native side may call it
        readonly IEditorAdapter _adapter;
        public string TutorialId { get; }

        TutorialSession(IEditorAdapter adapter, string tutorialId)
        {
            _adapter = adapter;
            TutorialId = tutorialId;
            _callback = OnRequest;
        }

        public static string CoreVersion => Native.Str(Native.rte_version());

        // Returns null and fills `error` (a JSON list of diagnostics) when the definition is invalid.
        public static TutorialSession Create(string tutorialJson, IEditorAdapter adapter, out string error)
        {
            error = null;
            string id = "";
            try { if (MiniJson.Parse(tutorialJson) is Dictionary<string, object> doc && doc.TryGetValue("id", out var v)) id = v as string ?? ""; }
            catch (FormatException) { /* the core reports the parse error itself */ }
            var session = new TutorialSession(adapter, id);
            session._hostName = Marshal.StringToCoTaskMemUTF8("unity");
            var host = new Native.Host
            {
                user = IntPtr.Zero,
                name = session._hostName,
                request = Marshal.GetFunctionPointerForDelegate(session._callback),
            };
            session._runtime = Native.rte_create(Native.Utf8(tutorialJson), ref host);
            if (session._runtime == IntPtr.Zero)
            {
                error = Native.Str(Native.rte_last_error(IntPtr.Zero));
                session.Dispose();
                return null;
            }
            return session;
        }

        IntPtr OnRequest(IntPtr user, IntPtr requestJson)
        {
            string answer;
            try { answer = _adapter.Handle(Native.Str(requestJson)); }
            catch (Exception e) { answer = "{\"ok\":false,\"error\":" + MiniJson.Serialize(e.Message) + "}"; }
            if (_answer != IntPtr.Zero) Marshal.FreeCoTaskMem(_answer);
            _answer = Marshal.StringToCoTaskMemUTF8(answer);
            return _answer;
        }

        // Applies a string table (see docs/LOCALIZATION.md). Call before Start or Restore.
        public bool Localize(string stringsJson) => Native.rte_localize(_runtime, Native.Utf8(stringsJson)) == 1;

        // level: "beginner", "intermediate" or "advanced". Call before Start or Restore.
        public bool SetProfile(string level, bool showHints) =>
            Native.rte_set_profile(_runtime, Native.Utf8("{\"level\":" + MiniJson.Serialize(level) + ",\"showHints\":" + (showHints ? "true" : "false") + "}")) == 1;

        // Best of `available` for `requested` (exact, same language, any variant), or `fallback`.
        public static string ChooseLocale(string requested, IList<string> available, string fallback) =>
            Native.Str(Native.rte_choose_locale(IntPtr.Zero, Native.Utf8(requested), Native.Utf8(MiniJson.Serialize(new List<object>(available))), Native.Utf8(fallback)));

        public bool Start() => Native.rte_start(_runtime) == 1;
        public void Restart() => Native.rte_restart(_runtime);
        public void Skip() => Native.rte_skip(_runtime);
        public ActionOutcome ShowMe() => (ActionOutcome)Native.rte_show_me(_runtime);
        public ActionOutcome DoIt() => (ActionOutcome)Native.rte_do_it(_runtime);
        public ActionOutcome ConfirmAction(bool accept) => (ActionOutcome)Native.rte_confirm_action(_runtime, accept ? 1 : 0);

        public void Post(string type, Dictionary<string, object> payload = null)
        {
            var e = new Dictionary<string, object> { ["type"] = type, ["payload"] = payload ?? new Dictionary<string, object>() };
            Native.rte_post_event(_runtime, Native.Utf8(MiniJson.Serialize(e)));
        }

        public void Confirm() => Post("step.confirm");

        public List<UiCommand> Tick()
        {
            var result = new List<UiCommand>();
            if (!(MiniJson.Parse(Native.Str(Native.rte_tick(_runtime))) is List<object> list)) return result;
            foreach (var item in list)
            {
                var d = (Dictionary<string, object>)item;
                result.Add(new UiCommand
                {
                    Kind = S(d, "kind"), Step = S(d, "step"), Text = S(d, "text"), Element = S(d, "element"),
                    Index = (int)(d["index"] as double? ?? 0), Total = (int)(d["total"] as double? ?? 0),
                });
            }
            return result;
        }

        static string S(Dictionary<string, object> d, string key) => d.TryGetValue(key, out var v) ? v as string ?? "" : "";

        public string Save() => Native.Str(Native.rte_save(_runtime));
        public bool Restore(string stateJson) => Native.rte_restore(_runtime, Native.Utf8(stateJson)) == 1;
        public Dictionary<string, object> Snapshot() => (Dictionary<string, object>)MiniJson.Parse(Native.Str(Native.rte_snapshot(_runtime)));
        public string Diagnostics => Native.Str(Native.rte_last_error(_runtime));

        public void Dispose()
        {
            if (_runtime != IntPtr.Zero) { Native.rte_destroy(_runtime); _runtime = IntPtr.Zero; }
            if (_hostName != IntPtr.Zero) { Marshal.FreeCoTaskMem(_hostName); _hostName = IntPtr.Zero; }
            if (_answer != IntPtr.Zero) { Marshal.FreeCoTaskMem(_answer); _answer = IntPtr.Zero; }
        }
    }

    public interface IEditorAdapter
    {
        // Answers one JSON request from the core (see tutorlume_tutorial.h) with a JSON answer.
        string Handle(string requestJson);
    }
}
