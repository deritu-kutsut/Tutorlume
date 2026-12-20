@tool
extends RefCounted
## Tutorlume - GDScript port of the core: catalog and loader. Same behaviour as the C++ core: it must pass
## every vector in conformance/vectors. Documents are Dictionaries (JSON.parse_string).

const VERSION := "0.2.0"
const SCHEMA_VERSION := "1.0"
const CATALOG := {
	"editor.open_panel": {"risk": 0, "args": ["panel"]},
	"editor.focus_element": {"risk": 0, "args": ["element"]},
	"editor.select_object": {"risk": 1, "args": ["object"]},
	"editor.create_object": {"risk": 2, "args": ["name"]},
	"editor.add_component": {"risk": 2, "args": ["object", "component"]},
	"editor.create_folder": {"risk": 2, "args": ["path"]},
	"editor.set_property": {"risk": 3, "args": ["object", "property", "value"]},
	"editor.import_asset": {"risk": 4, "args": ["path"]},
	"host.run": {"risk": 2, "args": ["name"]},
}
const CAPABILITIES := ["selection.read", "objects.inspect", "ui.highlight", "actions.execute", "actions.undo",
	"events.subscribe", "ui.blocking", "timeline.inspect"]
const LEVELS := ["beginner", "intermediate", "advanced"]
const STEP_KEYS := ["id", "title", "description", "hint", "highlight", "requires", "goal", "show", "doIt", "next", "levels"]
const MESSAGE_KEYS := ["manualFallback", "manualOnly", "actionCancelled", "actionFailed", "endlessLoop", "alreadyDone"]


class Diagnostics extends RefCounted:
	var items: Array = []

	func add(code: String, severity: String, path: String, message: String) -> void:
		items.append({"code": code, "severity": severity, "path": path, "message": message})

	func error(code: String, path: String, message: String) -> void:
		add(code, "error", path, message)

	func has(code: String) -> bool:
		return items.any(func(d): return d.code == code)

	func has_errors() -> bool:
		return items.any(func(d): return d.severity == "error")


static func valid_id(s: String) -> bool:
	var regex := RegEx.create_from_string("^[a-z0-9][a-z0-9._\\-]*$")
	return regex.search(s) != null


static func _check_keys(diag: Diagnostics, obj: Dictionary, path: String, allowed: Array) -> void:
	for key in obj:
		if not allowed.has(key):
			diag.error("definition.unknown_key", "%s/%s" % [path, key], "unknown property '%s'" % key)


static func _string(diag: Diagnostics, obj: Dictionary, key: String, path: String, required: bool) -> String:
	if not obj.has(key):
		if required:
			diag.error("definition.missing_property", path + "/" + key, "missing required property '%s'" % key)
		return ""
	var v: Variant = obj[key]
	if typeof(v) != TYPE_STRING or (required and v == ""):
		diag.error("definition.wrong_type", path + "/" + key, "'%s' must be a non-empty string" % key)
		return ""
	return v


static func _object_ref(diag: Diagnostics, v: Variant, path: String) -> Dictionary:
	if typeof(v) != TYPE_DICTIONARY:
		diag.error("definition.wrong_type", path, "expected an object reference")
		return {}
	_check_keys(diag, v, path, ["name", "objectType"])
	var name := _string(diag, v, "name", path, true)
	if name == "":
		return {}
	return {"name": name, "objectType": _string(diag, v, "objectType", path, false)}


## Returns {} when the condition is invalid (and records why).
static func _condition(diag: Diagnostics, v: Variant, path: String, depth: int) -> Dictionary:
	if typeof(v) != TYPE_DICTIONARY:
		diag.error("definition.wrong_type", path, "a condition must be an object")
		return {}
	if depth > 16:
		diag.error("definition.too_deep", path, "conditions are nested too deeply")
		return {}
	var t := _string(diag, v, "type", path, true)
	if t == "":
		return {}
	var c := {"kind": t, "children": []}
	match t:
		"manual":
			_check_keys(diag, v, path, ["type"])
		"selection-matches", "object-exists", "component-exists", "property-equals", "property-changed":
			var allowed := ["type", "object"]
			if t == "component-exists":
				allowed.append("component")
			elif t.begins_with("property"):
				allowed.append_array(["component", "property", "value"])
			_check_keys(diag, v, path, allowed)
			c.object = _object_ref(diag, v.get("object"), path + "/object")
			var ok: bool = not c.object.is_empty()
			if t == "component-exists":
				c.component = _string(diag, v, "component", path, true)
				ok = ok and c.component != ""
			elif t.begins_with("property"):
				c.property = _string(diag, v, "property", path, true)
				c.component = _string(diag, v, "component", path, false)
				ok = ok and c.property != ""
				if t == "property-equals":
					if not v.has("value"):
						diag.error("definition.missing_property", path + "/value", "property-equals needs a 'value'")
						ok = false
					c.value = v.get("value")
			if not ok:
				return {}
		"event-received":
			_check_keys(diag, v, path, ["type", "event"])
			c.event = _string(diag, v, "event", path, true)
			if c.event == "":
				return {}
		"action-succeeded":
			_check_keys(diag, v, path, ["type", "action"])
			c.action = _string(diag, v, "action", path, true)
			if c.action == "":
				return {}
			if not CATALOG.has(c.action):
				diag.error("definition.unknown_action", path + "/action", "unknown action '%s'" % c.action)
				return {}
		"host":
			_check_keys(diag, v, path, ["type", "check"])
			c.check = _string(diag, v, "check", path, true)
			if c.check == "":
				return {}
		"all", "any":
			_check_keys(diag, v, path, ["type", "conditions"])
			var list: Variant = v.get("conditions")
			if typeof(list) != TYPE_ARRAY or list.is_empty():
				diag.error("definition.wrong_type", path + "/conditions", "'%s' needs a non-empty 'conditions' array" % t)
				return {}
			var ok := true
			for i in list.size():
				var child := _condition(diag, list[i], "%s/conditions/%d" % [path, i], depth + 1)
				if child.is_empty():
					ok = false
				else:
					c.children.append(child)
			if not ok:
				return {}
		"not":
			_check_keys(diag, v, path, ["type", "condition"])
			if not v.has("condition"):
				diag.error("definition.missing_property", path + "/condition", "'not' needs a 'condition'")
				return {}
			var child := _condition(diag, v.condition, path + "/condition", depth + 1)
			if child.is_empty():
				return {}
			c.children.append(child)
		_:
			diag.error("definition.unknown_condition", path + "/type", "unknown condition type '%s'" % t)
			return {}
	return c


static func _actions(diag: Diagnostics, list: Variant, path: String, out: Array, max_risk: int) -> void:
	if list == null:
		return
	if typeof(list) != TYPE_ARRAY:
		diag.error("definition.wrong_type", path, "expected an array of actions")
		return
	for i in list.size():
		var item: Variant = list[i]
		var p := "%s/%d" % [path, i]
		if typeof(item) != TYPE_DICTIONARY:
			diag.error("definition.wrong_type", p, "an action must be an object")
			continue
		_check_keys(diag, item, p, ["action", "args"])
		var id := _string(diag, item, "action", p, true)
		if id == "":
			continue
		if not CATALOG.has(id):
			diag.error("definition.unknown_action", p + "/action", "unknown action '%s'" % id)
			continue
		var args: Variant = item.get("args", {})
		if typeof(args) != TYPE_DICTIONARY:
			diag.error("definition.wrong_type", p + "/args", "'args' must be an object")
			continue
		var info: Dictionary = CATALOG[id]
		if info.risk > max_risk:
			diag.error("definition.action_risk", p + "/action", "action '%s' has risk %d and is not allowed here" % [id, info.risk])
			continue
		var ok := true
		for name in info.args:
			if not args.has(name):
				diag.error("definition.missing_argument", p + "/args/" + name, "action '%s' needs argument '%s'" % [id, name])
				ok = false
		if ok:
			out.append({"id": id, "args": args})


static func _step(diag: Diagnostics, v: Variant, path: String) -> Dictionary:
	var s := {"id": "", "title": "", "description": "", "hint": "", "highlight": "", "requires": [], "goal": {},
		"show": [], "doIt": [], "next": [], "levels": []}
	if typeof(v) != TYPE_DICTIONARY:
		diag.error("definition.wrong_type", path, "a step must be an object")
		return s
	_check_keys(diag, v, path, STEP_KEYS)
	s.id = _string(diag, v, "id", path, true)
	if s.id != "" and not valid_id(s.id):
		diag.error("definition.invalid_id", path + "/id", "step id '%s' must match ^[a-z0-9][a-z0-9._-]*$" % s.id)
	s.title = _string(diag, v, "title", path, true)
	for key in ["description", "hint", "highlight"]:
		s[key] = _string(diag, v, key, path, false)
	if v.has("requires"):
		if typeof(v.requires) != TYPE_ARRAY:
			diag.error("definition.wrong_type", path + "/requires", "'requires' must be an array of capability ids")
		else:
			for i in v.requires.size():
				if CAPABILITIES.has(v.requires[i]):
					s.requires.append(v.requires[i])
				else:
					diag.error("definition.unknown_capability", "%s/requires/%d" % [path, i], "unknown capability")
	if v.has("levels"):
		if typeof(v.levels) != TYPE_ARRAY:
			diag.error("definition.wrong_type", path + "/levels", "'levels' must be an array of learner levels")
		else:
			for i in v.levels.size():
				if LEVELS.has(v.levels[i]):
					s.levels.append(v.levels[i])
				else:
					diag.error("definition.unknown_level", "%s/levels/%d" % [path, i], "level must be beginner, intermediate or advanced")
	if v.has("goal"):
		s.goal = _condition(diag, v.goal, path + "/goal", 0)
	_actions(diag, v.get("show"), path + "/show", s.show, 1)
	_actions(diag, v.get("doIt"), path + "/doIt", s.doIt, 4)
	if v.has("next"):
		var next: Variant = v.next
		if typeof(next) == TYPE_STRING:
			s.next.append({"target": next})
		elif typeof(next) == TYPE_ARRAY:
			for i in next.size():
				var b: Variant = next[i]
				var p := "%s/next/%d" % [path, i]
				if typeof(b) != TYPE_DICTIONARY:
					diag.error("definition.wrong_type", p, "a branch must be an object")
					continue
				_check_keys(diag, b, p, ["when", "goto"])
				var target := _string(diag, b, "goto", p, true)
				if target == "":
					continue
				var branch := {"target": target}
				if b.has("when"):
					branch.when = _condition(diag, b.when, p + "/when", 0)
					if branch.when.is_empty():
						continue
				s.next.append(branch)
		else:
			diag.error("definition.wrong_type", path + "/next", "'next' must be a step id or an array of branches")
	return s


## Picks the best of `available` locale codes for `requested`: exact, same language, any variant, else fallback.
static func choose_locale(requested: String, available: Array, fallback: String = "") -> String:
	var want := requested.replace("_", "-").to_lower()
	if want == "":
		return fallback
	var language := want.get_slice("-", 0)
	var norm := func(l: String) -> String: return l.replace("_", "-").to_lower()
	for a in available:
		if norm.call(a) == want:
			return a
	for a in available:
		if norm.call(a) == language:
			return a
	for a in available:
		if norm.call(a).get_slice("-", 0) == language:
			return a
	return fallback


## Returns {tutorial, diagnostics}. `tutorial` is {} when there are errors.
static func load_tutorial(doc: Variant) -> Dictionary:
	var diag := Diagnostics.new()
	var failed := {"tutorial": {}, "diagnostics": diag}
	if typeof(doc) != TYPE_DICTIONARY:
		diag.error("definition.wrong_type", "", "the tutorial document must be an object")
		return failed
	_check_keys(diag, doc, "", ["$schema", "schemaVersion", "id", "title", "description", "version", "onAlreadyDone", "steps"])
	var t := {"steps": [], "messages": {
		"manualFallback": "This editor cannot verify this step automatically. Confirm it when you are done.",
		"manualOnly": "This step has to be done by hand.",
		"actionCancelled": "Automatic action cancelled.",
		"actionFailed": "The automatic action failed:",
		"endlessLoop": "The tutorial was stopped because it never ends.",
		"alreadyDone": "Already done in your project. Read this step, then press Confirm step to continue.",
	}}
	t.schemaVersion = _string(diag, doc, "schemaVersion", "", true)
	if t.schemaVersion != "" and t.schemaVersion != SCHEMA_VERSION:
		diag.error("definition.schema_version", "/schemaVersion", "unsupported schemaVersion '%s'" % t.schemaVersion)
	t.id = _string(diag, doc, "id", "", true)
	if t.id != "" and not valid_id(t.id):
		diag.error("definition.invalid_id", "/id", "tutorial id must match ^[a-z0-9][a-z0-9._-]*$")
	t.title = _string(diag, doc, "title", "", true)
	t.description = _string(diag, doc, "description", "", false)
	t.version = _string(diag, doc, "version", "", false)
	# What a step does when its goal already holds the moment it is shown: "confirm" (default) or "advance".
	t.onAlreadyDone = "confirm"
	if doc.has("onAlreadyDone"):
		var on_done := _string(diag, doc, "onAlreadyDone", "", false)
		if typeof(doc.onAlreadyDone) == TYPE_STRING:
			if on_done == "confirm" or on_done == "advance":
				t.onAlreadyDone = on_done
			else:
				diag.error("definition.invalid_value", "/onAlreadyDone", "'onAlreadyDone' must be confirm or advance")
	var steps: Variant = doc.get("steps")
	if typeof(steps) != TYPE_ARRAY or steps.is_empty():
		diag.error("definition.missing_property", "/steps", "'steps' must be a non-empty array")
		return failed
	for i in steps.size():
		t.steps.append(_step(diag, steps[i], "/steps/%d" % i))
	var seen := {}
	for i in t.steps.size():
		var id: String = t.steps[i].id
		if id != "":
			if seen.has(id):
				diag.error("definition.duplicate_step", "/steps/%d/id" % i, "duplicate step id '%s'" % id)
			seen[id] = true
	for i in t.steps.size():
		for b in t.steps[i].next.size():
			var target: String = t.steps[i].next[b].target
			if target != "$end" and not seen.has(target):
				diag.error("definition.unknown_target", "/steps/%d/next/%d/goto" % [i, b], "unknown step '%s'" % target)
	if diag.has_errors():
		return failed
	return {"tutorial": t, "diagnostics": diag}
