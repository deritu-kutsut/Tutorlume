// Lets another editor tool drive its own tutorials: "host" goals and "host.run" actions are answered by the
// handlers it registers. Names are "prefix.rest", and the handler receives "rest".
using System;
using System.Collections.Generic;

namespace Tutorlume.Tutorials.Editor
{
    public static class TutorialExtensions
    {
        static readonly Dictionary<string, Func<string, bool>> Checks = new Dictionary<string, Func<string, bool>>();
        static readonly Dictionary<string, Func<string, string>> Actions = new Dictionary<string, Func<string, string>>();

        // run returns null on success, or the reason it failed.
        public static void Register(string prefix, Func<string, bool> check, Func<string, string> run)
        {
            Checks[prefix] = check;
            Actions[prefix] = run;
        }

        // A tool's own element ids ("prefix.rest") are also shown by its run handler.
        public static bool Handles(string name) => Find(Actions, name, out _, out _);

        public static bool Check(string name) => Find(Checks, name, out var check, out var rest) && check(rest);

        public static string Run(string name) => Find(Actions, name, out var run, out var rest) ? run(rest) : "unknown host action '" + name + "'";

        static bool Find<T>(Dictionary<string, T> handlers, string name, out T handler, out string rest) where T : class
        {
            int dot = (name ?? "").IndexOf('.');
            rest = dot < 0 ? "" : name.Substring(dot + 1);
            handler = null;
            return dot > 0 && handlers.TryGetValue(name.Substring(0, dot), out handler) && handler != null;
        }
    }
}
