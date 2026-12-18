"""Checks the panel-label tables (kind "ui") and the string tables (kind "strings"): same keys and placeholders as the
English catalog, host copies in sync, and the test-only pseudo-locale (en-XA) fixtures used by the host tests.
Usage, from the repository root: python tests/check_ui_tables.py"""
import json
import re
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[1]
ui_dir = root / "examples" / "ui"
fixture_ui_dir = root / "tests" / "fixtures" / "ui"
fixture_strings_dir = root / "tests" / "fixtures" / "strings"
failures = []


def load(path):
    return json.loads(path.read_text(encoding="utf-8"))


def placeholders(text):
    return sorted(re.findall(r"\{\d+\}", text))


def check_ui_table(table_path, english):
    table = load(table_path)
    strings = table["strings"]
    name = table_path.relative_to(root).as_posix()
    if table["kind"] != "ui" or table_path.name != f"tutorlume.{table['locale']}.ui.json":
        failures.append(f"{name}: kind/locale do not match the file name")
    for key in sorted(set(english) ^ set(strings)):
        failures.append(f"{name}: key '{key}' is not in both the table and the English catalog")
    for key in set(english) & set(strings):
        if placeholders(english[key]) != placeholders(strings[key]):
            failures.append(f"{name}: '{key}' uses different placeholders than English")


english = load(ui_dir / "tutorlume.en.ui.json")["strings"]

# Shipped tables: the English catalog and any translation an example adds.
for table_path in sorted(ui_dir.glob("*.ui.json")):
    check_ui_table(table_path, english)

# A copy of a table inside a host package must be identical to the one in examples/ui.
for folder in ("hosts/unity/com.dalytria.tutorlume.tutorial/Editor/Tutorials", "hosts/unreal/TutorlumeTutorial/Content/Tutorials"):
    for copy in sorted((root / folder).glob("*.ui.json")):
        shipped = ui_dir / copy.name
        if not shipped.exists() or load(copy) != load(shipped):
            failures.append(f"{copy.relative_to(root)} is not a copy of a table in examples/ui")

# Test-only fixtures: the pseudo-locale en-XA tables, English marked with a "[XA] " prefix. They live outside every
# package folder and translate every key of the English catalog.
for table_path in sorted(fixture_ui_dir.glob("*.ui.json")):
    check_ui_table(table_path, english)
    table = load(table_path)
    if table["locale"] != "en-XA":
        failures.append(f"{table_path.name}: a test fixture must use the pseudo-locale en-XA")
    for key, text in table["strings"].items():
        if not text.startswith("[XA] "):
            failures.append(f"{table_path.name}: '{key}' is not marked with the '[XA] ' prefix")

fixture_strings = sorted(fixture_strings_dir.glob("*.strings.json"))
if not fixture_strings:
    failures.append("tests/fixtures/strings has no *.strings.json fixture")
for table_path in fixture_strings:
    table = load(table_path)
    name = table_path.relative_to(root).as_posix()
    if table["kind"] != "strings" or table_path.name != f"{table['tutorialId']}.{table['locale']}.strings.json":
        failures.append(f"{name}: kind/locale do not match the file name")
    if table["locale"] != "en-XA":
        failures.append(f"{name}: a test fixture must use the pseudo-locale en-XA")
    for section in ("title", "description"):
        if section in table and not table[section].startswith("[XA] "):
            failures.append(f"{name}: '{section}' is not marked with the '[XA] ' prefix")
    for message, text in table.get("messages", {}).items():
        if not text.startswith("[XA] "):
            failures.append(f"{name}: message '{message}' is not marked with the '[XA] ' prefix")
    for step, texts in table.get("steps", {}).items():
        for field, text in texts.items():
            if not text.startswith("[XA] "):
                failures.append(f"{name}: step '{step}' {field} is not marked with the '[XA] ' prefix")

if failures:
    print("\n".join("FAIL " + f for f in failures))
    sys.exit(1)
print(f"ui tables: ok ({len(english)} labels, {len(fixture_strings)} string fixture(s))")
