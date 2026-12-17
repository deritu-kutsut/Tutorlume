"""Runs examples/first-object.tutorial.json through the real C core with a FAKE Jasper editor.

The fake follows the response shapes assumed from the upstream source (find_entities -> {entities:[{id,name}]},
get_selection, get_entity -> {components:{Name:{prop:value}}}). It proves the wiring, not the real editor.
Usage: RUVYXO_TUTORIAL_LIB=<path to ruvyxo_tutorial.dll> python -I test_jasper_host.py
"""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from jasper_host import JasperAdapter, Session  # noqa: E402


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
    print("ok")


main()
