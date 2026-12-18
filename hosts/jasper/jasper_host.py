#!/usr/bin/env python3
"""Tutorlume - JasperEngine host (MCP-client adapter).

Runs the C++ core through its C ABI and answers its questions by calling the tools of a running
JasperEngine editor with `jasperengine-editor call --structured`. No third party packages.

Checked against a real editor (nightly-20261218, Windows); see README.md. Usage:

    python jasper_host.py --tutorial ../../examples/first-object.tutorial.json --port 47615
"""
from __future__ import annotations

import argparse
import ctypes
import json
import os
import subprocess
import sys
import time
from pathlib import Path
from typing import Any, Callable, Optional

# Semantic panel ids -> focus_window names.
PANELS = {"hierarchy": "hierarchy", "inspector": "inspector", "scene_view": "scene", "project_browser": "project", "console": "console"}


class McpError(RuntimeError):
    pass


class McpClient:
    """Calls one editor tool through the `jasperengine-editor call` command line."""

    def __init__(self, editor: list[str], connect: list[str], timeout: float = 30.0):
        self.editor = editor  # e.g. ["jasperengine-editor"]
        self.connect = connect  # e.g. ["--port", "47615"]
        self.timeout = timeout

    def call(self, tool: str, arguments: Optional[dict] = None) -> Any:
        cmd = [*self.editor, "call", *self.connect, "--structured", "--quiet", tool]
        if arguments:
            cmd.append(json.dumps(arguments))
        done = subprocess.run(cmd, capture_output=True, text=True, timeout=self.timeout)
        if done.returncode != 0:
            raise McpError((done.stderr or done.stdout or f"exit {done.returncode}").strip())
        text = done.stdout.strip()
        return json.loads(text) if text else {}


def _entity_list(result: Any) -> list[dict]:
    if isinstance(result, dict):
        result = result.get("entities", [])
    return [e for e in result if isinstance(e, dict) and "id" in e]


def _key(name: str) -> str:
    """The editor reports component and property names in its own casing ('rigidbody' for Rigidbody)."""
    return name.replace("_", "").replace(" ", "").lower()


class JasperAdapter:
    """Implements the core's host requests (see tutorlume_tutorial.h) on top of MCP tools."""

    def __init__(self, mcp: Any, extensions: Optional[dict] = None):
        self.mcp = mcp
        # prefix -> (check(rest) -> bool, run(rest) -> error text or None), for "host" goals and "host.run".
        self.extensions = extensions or {}

    # -- request dispatch ----------------------------------------------------------------------
    def handle(self, request: dict) -> dict:
        op = request.get("op")
        try:
            if op == "capabilities":
                return {
                    "selection.read": "native", "objects.inspect": "native", "actions.execute": "native",
                    "actions.undo": "native", "ui.highlight": "partial",
                    # Jasper has no event stream over MCP; steps that need events fall back to manual.
                    "events.subscribe": "unsupported",
                }
            if op == "resolve":
                return self.resolve(request.get("object", {}))
            if op == "selection":
                selected = _entity_list(self.mcp.call("get_selection"))
                return {"handle": str(selected[0]["id"]) if selected else ""}
            if op == "has_component":
                wanted = _key(request.get("component", ""))
                return {"result": any(_key(name) == wanted for name in self.components(request["handle"]))}
            if op == "check":
                prefix, _, rest = str(request.get("name", "")).partition(".")
                handler = self.extensions.get(prefix)
                return {"result": bool(handler and handler[0](rest))}
            if op == "get_property":
                return self.get_property(request)
            if op == "execute":
                return self.execute(request.get("action", ""), request.get("args", {}))
        except (McpError, KeyError, ValueError, subprocess.TimeoutExpired) as error:
            if op == "execute":
                return {"ok": False, "error": str(error)}
            return {"status": "unavailable", "diagnostic": str(error)} if op == "resolve" else {}
        return {}

    # -- queries ---------------------------------------------------------------------------------
    def find(self, name: str, object_type: str = "") -> list[dict]:
        args: dict[str, Any] = {"name": name, "limit": 50}
        if object_type and object_type != "GameObject":
            args["component"] = object_type
        # find_entities treats `name` as a case-insensitive glob, so keep only exact matches.
        return [e for e in _entity_list(self.mcp.call("find_entities", args)) if e.get("name") == name]

    def resolve(self, ref: dict) -> dict:
        found = self.find(ref.get("name", ""), ref.get("objectType", ""))
        if not found:
            return {"status": "not_found", "diagnostic": f"no object named '{ref.get('name', '')}'"}
        if len(found) > 1:
            return {"status": "ambiguous", "diagnostic": f"{len(found)} objects match"}
        return {"status": "found", "handle": str(found[0]["id"]), "confidence": 1.0}

    def entity(self, handle: str, detail: str = "values", **extra: Any) -> dict:
        return self.mcp.call("get_entity", {"entity": int(handle), "detail": detail, **extra}) or {}

    @staticmethod
    def _components(data: dict) -> dict:
        comps = data.get("components", data.get("entity", {}).get("components", {}))
        if isinstance(comps, list):
            return {c if isinstance(c, str) else c.get("name", ""): (c if isinstance(c, dict) else {}) for c in comps}
        return comps if isinstance(comps, dict) else {}

    def components(self, handle: str) -> list[str]:
        return list(self._components(self.entity(handle, "summary")).keys())

    def get_property(self, request: dict) -> dict:
        component, prop = request.get("component", ""), request.get("property", "")
        extra: dict[str, Any] = {"properties": [prop]}
        if component:
            extra["components"] = [component]
        comps = self._components(self.entity(request["handle"], "values", **extra))
        for name, values in comps.items():
            values = values.get("values", values) if isinstance(values, dict) else {}
            if (not component or _key(name) == _key(component)) and prop in values:
                return {"found": True, "value": values[prop]}
        return {"found": False}

    # -- actions ---------------------------------------------------------------------------------
    def _single(self, ref: dict) -> str:
        found = self.find(ref.get("name", ""), ref.get("objectType", ""))
        if not found:
            raise McpError(f"object not found: {ref.get('name', '')}")
        if len(found) > 1:
            raise McpError(f"the object reference is ambiguous: {ref.get('name', '')}")
        return str(found[0]["id"])

    def execute(self, action: str, args: dict) -> dict:
        ok = {"ok": True, "error": ""}
        if action == "host.run":
            prefix, _, rest = str(args.get("name", "")).partition(".")
            handler = self.extensions.get(prefix)
            problem = handler[1](rest) if handler else f"unknown host action '{args.get('name')}'"
            return {"ok": False, "error": problem} if problem else ok
        if action == "editor.create_object":
            self.mcp.call("create_entity", {"type": "empty", "name": args["name"], "select": False})
        elif action == "editor.select_object":
            self.mcp.call("select_entities", {"entity": int(self._single(args["object"]))})
        elif action == "editor.add_component":
            self.mcp.call("add_component", {"entity": int(self._single(args["object"])), "component": args["component"]})
        elif action == "editor.set_property":
            if not args.get("component"):
                return {"ok": False, "error": "Jasper needs a component name to set a property"}
            fields = {args["property"]: args["value"]}
            if _key(args["component"]).startswith("rigidbody") and _key(args["property"]) == "mass":
                fields["automaticMass"] = False  # otherwise the engine computes the mass and ignores this one
                fields["type"] = "dynamic"  # a static body (the default) has no mass, and the inspector hides the field
            values = {args["component"]: fields}
            self.mcp.call("set_properties", {"entity": int(self._single(args["object"])), "values": values})
        elif action in ("editor.open_panel", "editor.focus_element"):
            key = args.get("panel") or str(args.get("element", "")).removeprefix("editor.").split(".")[0]
            if key not in PANELS:
                return {"ok": False, "error": f"cannot show '{key}' in this editor"}
            self.mcp.call("focus_window", {"window": PANELS[key]})
        elif action == "editor.create_folder":
            path = args["path"].replace("\\", "/")
            if ".." in path.split("/") or path.startswith("/"):
                return {"ok": False, "error": "invalid folder path"}
            self.mcp.call("create_folder", {"path": path})
        else:
            return {"ok": False, "error": f"{action} is not supported by the Jasper host yet"}
        return ok


# ---- C ABI binding --------------------------------------------------------------------------------

REQUEST_FN = ctypes.CFUNCTYPE(ctypes.c_void_p, ctypes.c_void_p, ctypes.c_char_p)


class RteHost(ctypes.Structure):
    _fields_ = [("user", ctypes.c_void_p), ("name", ctypes.c_char_p), ("request", REQUEST_FN)]


def find_library() -> str:
    env = os.environ.get("TUTORLUME_TUTORIAL_LIB")
    if env:
        return env
    root = Path(__file__).resolve().parents[2]
    for candidate in ("build/tutorlume_tutorial.dll", "build/libtutorlume_tutorial.so", "build/libtutorlume_tutorial.dylib",
                      "build/Release/tutorlume_tutorial.dll"):
        if (root / candidate).exists():
            return str(root / candidate)
    raise FileNotFoundError("tutorlume_tutorial library not found; build the core or set TUTORLUME_TUTORIAL_LIB")


class Session:
    """A tutorial running in the core, answered by `adapter` (anything with handle(dict) -> dict)."""

    OUTCOMES = {0: "executed", 1: "needs_confirmation", 2: "denied", 3: "failed", 4: "unsupported"}

    def __init__(self, tutorial_json: str, adapter: Any, library: Optional[str] = None,
                 level: str = "beginner", hints: bool = True, strings: Optional[str] = None):
        lib = ctypes.CDLL(library or find_library())
        lib.rte_create.restype = ctypes.c_void_p
        lib.rte_create.argtypes = [ctypes.c_char_p, ctypes.POINTER(RteHost)]
        for name in ("rte_tick", "rte_save", "rte_snapshot", "rte_last_error", "rte_version", "rte_diagnostics"):
            getattr(lib, name).restype = ctypes.c_char_p
        lib.rte_last_error.argtypes = [ctypes.c_void_p]
        lib.rte_diagnostics.argtypes = [ctypes.c_void_p]
        for name in ("rte_tick", "rte_save", "rte_snapshot"):
            getattr(lib, name).argtypes = [ctypes.c_void_p]
        for name in ("rte_start", "rte_show_me", "rte_do_it"):
            getattr(lib, name).argtypes = [ctypes.c_void_p]
        lib.rte_confirm_action.argtypes = [ctypes.c_void_p, ctypes.c_int]
        lib.rte_post_event.argtypes = [ctypes.c_void_p, ctypes.c_char_p]
        lib.rte_skip.argtypes = [ctypes.c_void_p]
        lib.rte_destroy.argtypes = [ctypes.c_void_p]
        lib.rte_restore.argtypes = [ctypes.c_void_p, ctypes.c_char_p]
        lib.rte_localize.argtypes = [ctypes.c_void_p, ctypes.c_char_p]
        lib.rte_set_profile.argtypes = [ctypes.c_void_p, ctypes.c_char_p]
        lib.rte_choose_locale.restype = ctypes.c_char_p
        lib.rte_choose_locale.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_char_p, ctypes.c_char_p]
        self._lib, self._adapter = lib, adapter
        self.descriptions = {s.get("id"): s.get("description", "") for s in json.loads(tutorial_json).get("steps", [])}
        self._answer = ctypes.create_string_buffer(1)  # kept alive: the core reads it after the callback returns

        def on_request(_user: Any, request: bytes) -> int:
            self._answer = ctypes.create_string_buffer(json.dumps(self._adapter.handle(json.loads(request))).encode())
            return ctypes.addressof(self._answer)

        self._callback = REQUEST_FN(on_request)
        host = RteHost(None, b"jasper", self._callback)
        self._rt = lib.rte_create(tutorial_json.encode(), ctypes.byref(host))
        if not self._rt:
            raise ValueError("invalid tutorial: " + lib.rte_last_error(None).decode())
        # Learner preferences are applied before the tutorial starts (or resumes).
        if not self.set_profile(level, hints):
            raise ValueError(f"unknown level '{level}' (use beginner, intermediate or advanced)")
        self.localized = bool(strings) and self.localize(strings)

    version = property(lambda self: self._lib.rte_version().decode())

    def diagnostics(self) -> list[dict]: return json.loads(self._lib.rte_diagnostics(self._rt))
    def localize(self, strings_json: str) -> bool: return bool(self._lib.rte_localize(self._rt, strings_json.encode()))
    def set_profile(self, level: str, hints: bool = True) -> bool:
        return bool(self._lib.rte_set_profile(self._rt, json.dumps({"level": level, "showHints": hints}).encode()))
    def choose_locale(self, requested: str, available: list[str], fallback: str = "") -> str:
        return self._lib.rte_choose_locale(self._rt, requested.encode(), json.dumps(available).encode(), fallback.encode()).decode()

    def start(self) -> bool: return bool(self._lib.rte_start(self._rt))
    def tick(self) -> list[dict]: return json.loads(self._lib.rte_tick(self._rt))
    def show_me(self) -> str: return self.OUTCOMES[self._lib.rte_show_me(self._rt)]
    def do_it(self) -> str: return self.OUTCOMES[self._lib.rte_do_it(self._rt)]
    def confirm_action(self, accept: bool) -> str: return self.OUTCOMES[self._lib.rte_confirm_action(self._rt, int(accept))]
    def skip(self) -> None: self._lib.rte_skip(self._rt)
    def confirm_step(self) -> None: self.post("step.confirm")
    def post(self, kind: str, payload: Optional[dict] = None) -> None:
        self._lib.rte_post_event(self._rt, json.dumps({"type": kind, "payload": payload or {}}).encode())
    def snapshot(self) -> dict: return json.loads(self._lib.rte_snapshot(self._rt))
    def save(self) -> str: return self._lib.rte_save(self._rt).decode()
    def restore(self, state: str) -> bool: return bool(self._lib.rte_restore(self._rt, state.encode()))
    def close(self) -> None:
        if self._rt:
            self._lib.rte_destroy(self._rt)
            self._rt = None


# ---- panel labels -------------------------------------------------------------------------------------

UI_DEFAULTS = {
    "stepOf": "Step {0} of {1}",
    "showMe": "Show me",
    "doItForMe": "Do it for me",
    "confirmStep": "Confirm step",
    "skip": "Skip",
    "restart": "Restart",
    "allTutorials": "All tutorials",
    "start": "Start",
    "chooseTutorial": "Choose a tutorial",
    "openFile": "Open file…",
    "noTutorials": "No *.tutorial.json found",
    "pickAndStart": "Pick a tutorial and press Start.",
    "fileUnreadable": "The tutorial file could not be read.",
    "invalidTutorial": "The tutorial is not valid:",
    "language": "Language",
    "level": "Level",
    "hints": "Hints",
    "languageAuto": "Auto",
    "languageDefault": "Tutorial's own text",
    "beginner": "Beginner",
    "intermediate": "Intermediate",
    "advanced": "Advanced",
    "completedTitle": "Tutorial completed!",
    "completedBody": "Nice work. You can restart it or pick another tutorial.",
    "tutorialStopped": "The tutorial stopped.",
    "confirmAction": "This action changes your place (you can undo it with Ctrl+Z). Let the tutorial do it?",
    "confirmYes": "Yes, do it",
    "confirmNo": "No",
    "actionFailed": "The automatic action failed. Do this step by hand.",
    "handOnly": "This step has to be done by hand.",
    "lookAt": "Look at: {0}",
    "windowExplorer": "the Explorer window",
    "windowProperties": "the Properties window",
    "windowOutput": "the Output window",
    "commandsHelp": "Commands: [s]how me  [d]o it for me  [c]onfirm step  s[k]ip  [q]uit. Press Enter to refresh.",
    "terminalStep": "Step {0}/{1}: {2}",
    "terminalConfirm": "Run '{0}' for you? It changes your project.",
    "terminalCompleted": "Tutorial completed!",
    "terminalStopped": "Tutorial stopped: {0}",
    "terminalYesNo": "[y/N]",
}


class Ui:
    """Terminal labels: English built in, translated by a *.ui.json table (kind "ui")."""

    def __init__(self, strings: Optional[dict] = None):
        self.strings = strings or {}

    def get(self, key: str, *args: Any) -> str:
        text = self.strings.get(key) or UI_DEFAULTS.get(key) or key
        for index, value in enumerate(args):
            text = text.replace("{" + str(index) + "}", str(value))
        return text

    def yes(self, answer: str) -> bool:
        return answer.strip().lower() in {"y", "yes", "s"}


def find_ui_tables(folders: list[Path]) -> dict[str, dict]:
    """Locale -> labels from every *.ui.json in `folders`."""
    found: dict[str, dict] = {}
    for folder in folders:
        for path in sorted(folder.glob("*.ui.json")):
            try:
                table = json.loads(path.read_text(encoding="utf-8"))
            except (OSError, ValueError):
                continue
            if table.get("kind") == "ui" and table.get("locale") and isinstance(table.get("strings"), dict):
                found[table["locale"]] = table["strings"]
    return found


# ---- language and learner level ---------------------------------------------------------------------

def system_locale() -> str:
    """The user's language (for example 'pt-BR'), or '' when it cannot be told."""
    if sys.platform == "win32":
        buffer = ctypes.create_unicode_buffer(85)
        if ctypes.windll.kernel32.GetUserDefaultLocaleName(buffer, 85):
            return buffer.value
        return ""
    for key in ("LC_ALL", "LC_MESSAGES", "LANG"):
        value = os.environ.get(key, "")
        if value and value not in ("C", "POSIX"):
            return value.split(".")[0].replace("_", "-")
    return ""


def find_string_tables(tutorial_json: str, folders: list[Path]) -> dict[str, str]:
    """Locale -> string table JSON for this tutorial, from every *.strings.json in `folders`."""
    tutorial_id = json.loads(tutorial_json).get("id", "")
    found: dict[str, str] = {}
    for folder in folders:
        for path in sorted(folder.glob("*.strings.json")):
            try:
                text = path.read_text(encoding="utf-8")
                table = json.loads(text)
            except (OSError, ValueError):
                continue
            if table.get("kind") == "strings" and table.get("tutorialId") == tutorial_id and table.get("locale"):
                found[table["locale"]] = text
    return found


def pick_strings(language: str, tables: dict[str, str], choose: Callable[[str, list[str]], str]) -> Optional[str]:
    """The table for `language` ('auto', 'default' for the tutorial's own text, or a locale code), or None."""
    if language == "default" or not tables:
        return None
    if language == "auto":
        language = system_locale()
    locale_code = choose(language, sorted(tables)) if language else ""
    return tables.get(locale_code)


def add_preference_arguments(parser: argparse.ArgumentParser) -> None:
    parser.add_argument("--language", default="auto", help="'auto' (the system language), 'default' (the tutorial's own text) or a locale such as 'fr'")
    parser.add_argument("--level", default="beginner", choices=["beginner", "intermediate", "advanced"], help="learner level")
    parser.add_argument("--no-hints", action="store_true", help="do not show hints")
    parser.add_argument("--strings", action="append", default=[], metavar="DIR", help="folder with *.strings.json tables (the tutorial's folder is always searched)")


def open_session(tutorial: Path, adapter: Any, options: argparse.Namespace) -> Session:
    """Creates the session with the language, level and hints the user chose on the command line.
    The returned session has a `.ui` attribute with the terminal labels in the same language."""
    text = tutorial.read_text(encoding="utf-8")
    folders = [tutorial.parent, *map(Path, options.strings), Path(__file__).resolve().parents[2] / "examples" / "ui"]
    tables = find_string_tables(text, folders)
    ui_tables = find_ui_tables(folders)
    probe = Session(text, adapter)  # only used to ask the core which locale fits
    try:
        choose = lambda wanted, available: probe.choose_locale(wanted, available)  # noqa: E731
        strings = pick_strings(options.language, tables, choose)
        wanted = system_locale() if options.language == "auto" else options.language
        ui_locale = "" if options.language == "default" or not wanted else choose(wanted, sorted(ui_tables))
    finally:
        probe.close()
    if options.language not in ("auto", "default") and strings is None:
        print(f"No '{options.language}' translation found for this tutorial; showing its own text.")
    session = Session(text, adapter, level=options.level, hints=not options.no_hints, strings=strings)
    session.ui = Ui(ui_tables.get(ui_locale))
    return session


# ---- terminal host --------------------------------------------------------------------------------

def run_terminal(session: Session, ask: Callable[[str], bool], poll: float = 1.0, resume: bool = False) -> None:
    import select  # noqa: F401  (stdin polling is platform specific; keep it simple and line based)
    ui = getattr(session, "ui", None) or Ui()
    if not resume:  # a restored session is already running
        session.start()
    print(ui.get("commandsHelp"))
    while True:
        answered = False
        for cmd in session.tick():
            kind = cmd["kind"]
            if kind == "step_shown":
                print("\n" + ui.get("terminalStep", cmd["index"], cmd["total"], cmd["text"]))
                if session.descriptions.get(cmd.get("step")):
                    print(session.descriptions[cmd["step"]])
            elif kind in ("hint", "notice"):
                print("  " + cmd["text"])
            elif kind == "confirmation_needed":
                session.confirm_action(ask(ui.get("terminalConfirm", cmd["text"])))
                answered = True
            elif kind == "tutorial_completed":
                print("\n" + ui.get("terminalCompleted"))
                return
            elif kind == "tutorial_failed":
                print("\n" + ui.get("terminalStopped", cmd["text"]))
                return
        if answered:
            continue  # show what the answer changed before asking for the next command
        choice = input("> ").strip().lower()
        if choice == "q":
            return
        {"s": session.show_me, "d": session.do_it, "c": session.confirm_step, "k": session.skip}.get(choice, lambda: None)()
        time.sleep(0)


def main(argv: Optional[list[str]] = None) -> int:
    parser = argparse.ArgumentParser(description="Run a Tutorlume tutorial against a JasperEngine editor.")
    parser.add_argument("--tutorial", required=True)
    parser.add_argument("--editor", default="jasperengine-editor", help="path of the jasperengine-editor executable")
    parser.add_argument("--port", type=int, help="MCP port of the running editor")
    parser.add_argument("--project", help="project directory (the CLI finds or starts an editor)")
    add_preference_arguments(parser)
    options = parser.parse_args(argv)
    if not options.port and not options.project:
        parser.error("pass --port or --project")
    connect = ["--port", str(options.port)] if options.port else ["--project", options.project]
    adapter = JasperAdapter(McpClient([options.editor], connect))
    session = open_session(Path(options.tutorial), adapter, options)
    try:
        run_terminal(session, lambda q: session.ui.yes(input(q + " " + session.ui.get("terminalYesNo") + " ")))
    finally:
        session.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
