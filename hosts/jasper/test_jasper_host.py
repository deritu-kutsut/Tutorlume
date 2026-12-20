"""Runs examples/first-object.tutorial.json through the real C core with a FAKE Jasper editor.

The fake follows the response shapes of a real editor (find_entities -> {entities:[{id,name}]}, get_selection,
get_entity -> {components:{name:{prop:value}}} with lowercase component names). It proves the wiring without one.
Usage: TUTORLUME_TUTORIAL_LIB=<path to tutorlume_tutorial.dll> python -I test_jasper_host.py
"""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import argparse  # noqa: E402

from jasper_host import JasperAdapter, Session, UI_DEFAULTS, Ui, add_preference_arguments, find_string_tables, find_ui_tables, open_session, pick_strings  # noqa: E402


class FakeJasper:
    def __init__(self):
        self.entities, self.selection, self.next_id, self.calls = {}, [], 1001, []

    def call(self, tool, arguments=None):
        a = arguments or {}
        self.calls.append(tool)
        if tool == "find_entities":
            pattern = a.get("name", "").lower()
            return {"entities": [{"id": i, "name": e["name"]} for i, e in self.entities.items() if e["name"].lower() == pattern]}
        if tool == "get_selection":
            return {"entities": [{"id": i, "name": self.entities[i]["name"]} for i in self.selection]}
        if tool == "create_entity":
            self.entities[self.next_id] = {"name": a["name"], "components": {"transform": {}}}
            self.next_id += 1
            return {"id": self.next_id - 1}
        if tool == "select_entities":
            self.selection = [a["entity"]]
            return {}
        if tool == "add_component":
            self.entities[a["entity"]]["components"][a["component"].lower()] = {}
            return {}
        if tool == "set_properties":
            for comp, props in a["values"].items():
                self.entities[a["entity"]]["components"].setdefault(comp.lower(), {}).update(props)
            return {}
        if tool == "get_entity":
            return {"components": self.entities[a["entity"]]["components"]}
        raise RuntimeError("unexpected tool " + tool)


def main():
    root = Path(__file__).resolve().parents[2]
    text = (root / "examples" / "first-object.tutorial.json").read_text(encoding="utf-8")
    doc = json.loads(text)
    fake = FakeJasper()
    session = Session(text, JasperAdapter(fake))
    session.start()
    kinds = [c["kind"] for c in session.tick()]
    assert "step_shown" in kinds, kinds
    # Let the tutorial do the work for us, confirming every risky action.
    for _ in range(40):
        snap = session.snapshot()
        if snap["session"] != "running":
            break
        outcome = session.do_it()
        if outcome == "needs_confirmation":
            outcome = session.confirm_action(True)
        assert outcome in ("executed", "unsupported"), outcome
        session.tick()
        if outcome == "unsupported":
            session.confirm_step()
            session.tick()
    snap = session.snapshot()
    print("session:", snap["session"], "| tools called:", sorted(set(fake.calls)))
    assert snap["session"] == "completed", snap
    player = next(e for e in fake.entities.values() if e["name"] == "Player")
    assert player["components"]["rigidbody"] == {"mass": 2, "automaticMass": False, "type": "dynamic"}, player
    session.close()

    # A step whose goal already holds when it is shown is not skipped unseen: the terminal prints the notice and the
    # step waits for "c" (Confirm step).
    ready = FakeJasper()
    ready.entities[1000] = {"name": "Player", "components": {"transform": {}}}
    again = Session(text, JasperAdapter(ready))
    again.start()
    shown = again.tick()
    notices = [c["text"] for c in shown if c["kind"] == "notice"]
    assert notices == ["Already done in your project. Read this step, then press Confirm step to continue."], shown
    assert again.snapshot()["step"] == "create-object" and again.snapshot()["alreadyDone"] is True
    again.tick()
    assert again.snapshot()["step"] == "create-object", "it waits"
    again.confirm_step()
    again.tick()
    assert again.snapshot()["steps"]["create-object"] == "completed" and again.snapshot()["step"] == "select-object"
    again.close()

    # Language and level: the CLI options pick a table, apply the level and silence hints.
    # The test-only pseudo-locale (en-XA) tables live in tests/fixtures: English marked with a "[XA] " prefix.
    parser = argparse.ArgumentParser()
    add_preference_arguments(parser)
    tutorial = root / "examples" / "first-object.tutorial.json"
    strings_dir = root / "tests" / "fixtures" / "strings"

    def first_shown(options):
        s = open_session(tutorial, JasperAdapter(FakeJasper()), parser.parse_args(options))
        s.start()
        commands = s.tick()
        s.close()
        return [c["text"] for c in commands if c["kind"] == "step_shown"], any(c["kind"] == "hint" for c in commands)

    tables = find_string_tables(text, [tutorial.parent, strings_dir])
    assert sorted(tables) == ["en-XA"], tables
    assert first_shown(["--strings", str(strings_dir), "--language", "en-XA"])[0] == ["[XA] Create an object named Player"]
    assert first_shown(["--strings", str(strings_dir), "--language", "default"])[0] == ["Create an object named Player"]
    assert first_shown(["--language", "en-XA"])[0] == ["Create an object named Player"]  # no table next to the tutorial: own text
    probe = Session(text, JasperAdapter(FakeJasper()))
    assert pick_strings("en-XA", tables, probe.choose_locale) == tables["en-XA"] and pick_strings("de", tables, probe.choose_locale) is None
    assert probe.choose_locale("pt", ["en", "pt-BR"], "en") == "pt-BR"
    probe.close()
    # Terminal labels: built-in English matches the shipped catalog; the en-XA labels come from the test fixture.
    ui_dir = root / "examples" / "ui"
    fixture_ui_dir = root / "tests" / "fixtures" / "ui"
    assert sorted(p.name for p in ui_dir.glob("*.ui.json")) == ["tutorlume.en.ui.json"], "only the English catalog is shipped"
    english = json.loads((ui_dir / "tutorlume.en.ui.json").read_text(encoding="utf-8"))["strings"]
    assert english == UI_DEFAULTS, "UI_DEFAULTS must match examples/ui/tutorlume.en.ui.json"
    xa = find_ui_tables([fixture_ui_dir])["en-XA"]
    assert set(xa) == set(english), set(xa) ^ set(english)
    assert all(text.startswith("[XA] ") for text in xa.values())
    assert Ui().get("terminalStep", 1, 5, "X") == "Step 1/5: X" and Ui(xa).get("terminalStep", 1, 5, "X") == "[XA] Step 1/5: X"
    assert Ui().yes("s") and Ui().yes("y") and not Ui().yes("")
    xa_session = open_session(tutorial, JasperAdapter(FakeJasper()), parser.parse_args(["--strings", str(fixture_ui_dir), "--language", "en-XA"]))
    assert xa_session.ui.get("skip") == "[XA] Skip"
    xa_session.close()
    default_session = open_session(tutorial, JasperAdapter(FakeJasper()), parser.parse_args(["--language", "default"]))
    assert default_session.ui.get("skip") == "Skip"
    default_session.close()
    try:
        Session(text, JasperAdapter(FakeJasper()), level="expert")
        raise SystemExit("an unknown level must be refused")
    except ValueError:
        pass
    print("ok")


main()
