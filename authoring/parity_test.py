"""Checks that the authoring validator and the C++ core agree on which documents are valid and why.
Run from the repo root: TUTORLUME_TUTORIAL_LIB=<dll> python -I authoring/parity_test.py"""
import json
import subprocess
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "hosts" / "jasper"))
from jasper_host import Session  # noqa: E402


class Nothing:
    def handle(self, request):
        return {}


emitted = json.loads(subprocess.run(["node", str(root / "authoring" / "emit_cases.js")], capture_output=True, text=True, check=True).stdout)
cases = emitted["cases"]
bad = 0
for case in cases:
    try:
        Session(json.dumps(case["doc"]), Nothing()).close()
        core = []
    except ValueError as error:
        text = str(error).removeprefix("invalid tutorial: ")
        core = sorted({d["code"] for d in json.loads(text)})
    ok = core == case["codes"]
    bad += not ok
    if not ok:
        print(f"MISMATCH {case['name']}: authoring={case['codes']} core={core}")
print(f"{len(cases) - bad}/{len(cases)} cases agree")

# String tables: same diagnostic codes from the core's localizer and the authoring validator.
string_bad = 0
for case in emitted["strings"]:
    session = Session(json.dumps(case["doc"]), Nothing())
    session.localize(json.dumps(case["table"]))
    core = sorted({d["code"] for d in session.diagnostics()})
    session.close()
    if core != case["codes"]:
        string_bad += 1
        print(f"MISMATCH strings/{case['name']}: authoring={case['codes']} core={core}")
print(f"{len(emitted['strings']) - string_bad}/{len(emitted['strings'])} string-table cases agree")
bad += string_bad
sys.exit(1 if bad else 0)
