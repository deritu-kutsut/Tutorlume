"""Checks the panel-label tables (kind "ui"): same keys and placeholders as the English catalog, and host copies in sync.
Usage, from the repository root: python tests/check_ui_tables.py"""
import json
import re
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[1]
ui_dir = root / "examples" / "ui"
failures = []


def load(path):
    return json.loads(path.read_text(encoding="utf-8"))


def placeholders(text):
    return sorted(re.findall(r"\{\d+\}", text))


english = load(ui_dir / "ruvyxo.en.ui.json")["strings"]
for table_path in sorted(ui_dir.glob("*.ui.json")):
    table = load(table_path)
    strings = table["strings"]
    if table["kind"] != "ui" or table_path.name != f"ruvyxo.{table['locale']}.ui.json":
        failures.append(f"{table_path.name}: kind/locale do not match the file name")
    for key in sorted(set(english) ^ set(strings)):
        failures.append(f"{table_path.name}: key '{key}' is not in both the table and the English catalog")
    for key in set(english) & set(strings):
        if placeholders(english[key]) != placeholders(strings[key]):
            failures.append(f"{table_path.name}: '{key}' uses different placeholders than English")

# Hosts that cannot read outside their folder ship copies; they must stay identical.
copies = [
    root / "hosts/unity/com.dalytria.ruvyxo.tutorial/Editor/Tutorials/ruvyxo.es.ui.json",
    root / "hosts/unreal/RuvyxoTutorial/Content/Tutorials/ruvyxo.es.ui.json",
]
for copy in copies:
    if not copy.exists() or load(copy) != load(ui_dir / "ruvyxo.es.ui.json"):
        failures.append(f"{copy.relative_to(root)} is missing or differs from examples/ui/ruvyxo.es.ui.json")

if failures:
    print("\n".join("FAIL " + f for f in failures))
    sys.exit(1)
print(f"ui tables: ok ({len(english)} labels)")
