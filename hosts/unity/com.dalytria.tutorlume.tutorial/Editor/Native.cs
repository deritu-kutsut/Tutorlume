// P/Invoke declarations for tutorlume_tutorial (the C ABI of the core, see tutorlume_tutorial.h).
using System;
using System.Runtime.InteropServices;
using System.Text;

namespace Tutorlume.Tutorials.Editor
{
    internal static class Native
    {
        const string Lib = "tutorlume_tutorial";

        [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
        internal delegate IntPtr RequestFn(IntPtr user, IntPtr requestJson);

        [StructLayout(LayoutKind.Sequential)]
        internal struct Host
        {
            public IntPtr user;
            public IntPtr name;
            public IntPtr request;
        }

        [DllImport(Lib, CallingConvention = CallingConvention.Cdecl)] internal static extern IntPtr rte_version();
        [DllImport(Lib, CallingConvention = CallingConvention.Cdecl)] internal static extern IntPtr rte_create(byte[] tutorialJson, ref Host host);
        [DllImport(Lib, CallingConvention = CallingConvention.Cdecl)] internal static extern void rte_destroy(IntPtr runtime);
        [DllImport(Lib, CallingConvention = CallingConvention.Cdecl)] internal static extern IntPtr rte_last_error(IntPtr runtime);
        [DllImport(Lib, CallingConvention = CallingConvention.Cdecl)] internal static extern int rte_start(IntPtr runtime);
        [DllImport(Lib, CallingConvention = CallingConvention.Cdecl)] internal static extern void rte_restart(IntPtr runtime);
        [DllImport(Lib, CallingConvention = CallingConvention.Cdecl)] internal static extern int rte_post_event(IntPtr runtime, byte[] eventJson);
        [DllImport(Lib, CallingConvention = CallingConvention.Cdecl)] internal static extern IntPtr rte_tick(IntPtr runtime);
        [DllImport(Lib, CallingConvention = CallingConvention.Cdecl)] internal static extern int rte_show_me(IntPtr runtime);
        [DllImport(Lib, CallingConvention = CallingConvention.Cdecl)] internal static extern int rte_do_it(IntPtr runtime);
        [DllImport(Lib, CallingConvention = CallingConvention.Cdecl)] internal static extern int rte_confirm_action(IntPtr runtime, int accept);
        [DllImport(Lib, CallingConvention = CallingConvention.Cdecl)] internal static extern void rte_skip(IntPtr runtime);
        [DllImport(Lib, CallingConvention = CallingConvention.Cdecl)] internal static extern IntPtr rte_save(IntPtr runtime);
        [DllImport(Lib, CallingConvention = CallingConvention.Cdecl)] internal static extern int rte_restore(IntPtr runtime, byte[] stateJson);
        [DllImport(Lib, CallingConvention = CallingConvention.Cdecl)] internal static extern IntPtr rte_snapshot(IntPtr runtime);

        [DllImport(Lib, CallingConvention = CallingConvention.Cdecl)] internal static extern int rte_localize(IntPtr runtime, byte[] stringsJson);
        [DllImport(Lib, CallingConvention = CallingConvention.Cdecl)] internal static extern int rte_set_profile(IntPtr runtime, byte[] profileJson);
        [DllImport(Lib, CallingConvention = CallingConvention.Cdecl)] internal static extern IntPtr rte_choose_locale(IntPtr runtime, byte[] requested, byte[] availableJson, byte[] fallback);

        internal static byte[] Utf8(string s) => Encoding.UTF8.GetBytes((s ?? "") + "\0");
        internal static string Str(IntPtr p) => p == IntPtr.Zero ? "" : Marshal.PtrToStringUTF8(p);
    }
}
