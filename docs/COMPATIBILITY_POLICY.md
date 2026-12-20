# Compatibility policy

- Tutorials declare `schemaVersion`. The core refuses versions it does not know (`definition.schema_version`).
- Within a schema major version, new properties are only added as optional ones. Unknown properties are errors, so typos never go unnoticed; a tutorial written for a newer minor version must say so through `schemaVersion`.
- Adapters declare capabilities and must have tests proving them. A tutorial lists what a step needs in `requires`; a missing capability degrades to manual confirmation instead of breaking.
- Saved progress (`tutorlume.tutorial.state`, version 1) is tied to the tutorial id. If a saved step no longer exists, the runtime resumes at the first unfinished step (`persistence.step_missing`). Saved progress is never trusted: the current goal is re-checked against the real editor.
- Supported editor versions are listed per adapter in its own README once an adapter exists.
- A change of default behaviour bumps the core's minor version. Core 0.2.0: a step whose goal already holds when it is shown waits for Confirm step instead of completing unseen. Tutorials that relied on the old behaviour set the optional top-level `"onAlreadyDone": "advance"` (schema 1.0, optional property; cores before 0.2 reject it as an unknown key). Saved progress gains an optional `alreadyDone` field and stays at version 1.
