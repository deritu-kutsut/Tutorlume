"""Runs examples/first-object.tutorial.json through the real C core with a FAKE Jasper editor.

The fake follows the response shapes assumed from the upstream source (find_entities -> {entities:[{id,name}]},
get_selection, get_entity -> {components:{Name:{prop:value}}}). It proves the wiring, not the real editor.
Usage: RUVYXO_TUTORIAL_LIB=<path to ruvyxo_tutorial.dll> python -I test_jasper_host.py
"""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import argparse  # noqa: E402

from jasper_host import JasperAdapter, Session, add_preference_arguments, find_string_tables, open_session, pick_strings  # noqa: E402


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
            self.entities[self.next_id] = {"name": a["name"], "components": {"Transform": {}}}
            self.next_id += 1
            return {"id": self.next_id - 1}
        if tool == "select_entities":
            self.selection = [a["entity"]]
            return {}
        if tool == "add_component":
            self.entities[a["entity"]]["components"][a["component"]] = {}
            return {}
        if tool == "set_properties":
            for comp, props in a["values"].items():
                self.entities[a["entity"]]["components"].setdefault(comp, {}).update(props)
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
    session.close()

    # Language and level: the CLI options pick a table, apply the level and silence hints.
    parser = argparse.ArgumentParser()
    add_preference_arguments(parser)
    tutorial = root / "examples" / "first-object.tutorial.json"
    strings_dir = root / "examples" / "strings"

    def first_shown(options):
        s = open_session(tutorial, JasperAdapter(FakeJasper()), parser.parse_args(options))
        s.start()
        commands = s.tick()
        s.close()
        return [c["text"] for c in commands if c["kind"] == "step_shown"], any(c["kind"] == "hint" for c in commands)

    tables = find_string_tables(text, [tutorial.parent, strings_dir])
    assert sorted(tables) == ["es"], tables
    assert first_shown(["--strings", str(strings_dir), "--language", "es"])[0] == ["Crea un objeto llamado Player"]
    assert first_shown(["--strings", str(strings_dir), "--language", "default"])[0] == ["Create an object named Player"]
    assert first_shown(["--language", "es"])[0] == ["Create an object named Player"]  # no table next to the tutorial: own text
    probe = Session(text, JasperAdapter(FakeJasper()))
    assert pick_strings("es-MX", tables, probe.choose_locale) == tables["es"] and pick_strings("de", tables, probe.choose_locale) is None
    assert probe.choose_locale("pt", ["en", "pt-BR"], "en") == "pt-BR"
    probe.close()
    try:
        Session(text, JasperAdapter(FakeJasper()), level="expert")
        raise SystemExit("an unknown level must be refused")
    except ValueError:
        pass
    print("ok")


main()
