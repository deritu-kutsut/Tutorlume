@tool
extends RefCounted
## Tutorlume - GDScript port of the runtime. The adapter answers for the editor: capabilities(),
## resolve_object(ref), selection(), has_component(handle, component), get_property(handle, component, property)
## -> [found, value], execute(action) -> {ok, error}, and host_check(name).

const Core = preload("core.gd")

var tutorial: Dictionary
var adapter: Object
var diag := Core.Diagnostics.new()
var session := "idle"
var profile := {"level": "beginner", "showHints": true}
var current := -1
var manual_fallback := false
## The current step's goal already held when it was shown, so it waits for step.confirm (see onAlreadyDone).
var already_done := false
var policy := {"autoMaxRisk": 2, "maxQueuedEvents": 1024, "maxTransitions": 10000}

var _states: Array = []
var _capabilities: Dictionary
var _history := {"events": [], "actions": {}, "confirmed": false}
var _queue: Array = []
var _outbox: Array = []
var _transitions := 0
var _pending := -1
var _warned := {}


func _init(p_tutorial: Dictionary, p_adapter: Object, p_policy: Dictionary = {}) -> void:
	tutorial = p_tutorial
	adapter = p_adapter
	for key in policy:
		policy[key] = p_policy.get(key, policy[key])
	_capabilities = adapter.capabilities()
	_states.resize(tutorial.steps.size())
	_states.fill("pending")


func set_profile(values: Dictionary) -> bool:
	if values.has("level"):
		if not Core.LEVELS.has(values.level):
			return false
		profile.level = values.level
	if values.has("showHints"):
		profile.showHints = values.showHints == true
	return true


## Overlays a string table (kind "strings") onto the tutorial; ids, goals and actions are never localized.
func localize(strings: Variant) -> bool:
	if typeof(strings) != TYPE_DICTIONARY or strings.get("kind") != "strings" or strings.get("schemaVersion") != "1.0":
		diag.error("l10n.wrong_document", "", "not a string table (expected kind 'strings' and schemaVersion 1.0)")
		return false
	if strings.get("tutorialId") != tutorial.id:
		diag.error("l10n.wrong_tutorial", "/tutorialId", "the string table belongs to another tutorial")
		return false
	_overlay(strings, tutorial, ["title", "description"], "")
	if typeof(strings.get("messages")) == TYPE_DICTIONARY:
		_overlay(strings.messages, tutorial.messages, Core.MESSAGE_KEYS, "/messages")
	var translated := {}
	if typeof(strings.get("steps")) == TYPE_DICTIONARY:
		for id in strings.steps:
			var index := _index_of(id)
			var entry: Variant = strings.steps[id]
			if index < 0:
				diag.add("l10n.unknown_step", "warning", "/steps/" + id, "the tutorial has no step '%s'" % id)
			elif typeof(entry) == TYPE_DICTIONARY:
				_overlay(entry, tutorial.steps[index], ["title", "description", "hint"], "/steps/" + id)
				translated[id] = true
	for step in tutorial.steps:
		if not translated.has(step.id):
			diag.add("l10n.untranslated_step", "info", "/steps/" + step.id, "step '%s' has no translation and keeps its current text" % step.id)
	return true


func _overlay(source: Dictionary, target: Dictionary, keys: Array, path: String) -> void:
	for key in keys:
		if not source.has(key):
			continue
		if typeof(source[key]) == TYPE_STRING:
			target[key] = source[key]
		else:
			diag.error("l10n.wrong_type", path + "/" + key, "expected a string")


func start() -> bool:
	if session != "idle":
		return false
	session = "running"
	_enter(0)
	return true


func restart() -> void:
	_states.fill("pending")
	_queue = []
	_outbox = []
	_warned = {}
	_transitions = 0
	_pending = -1
	current = -1
	session = "running"
	_enter(0)


func post(event: Dictionary) -> void:
	if _queue.size() >= policy.maxQueuedEvents:
		_warn_once("runtime.event_queue_full", event.type, "the event queue is full, events are being dropped")
		return
	_queue.append({"type": event.type, "payload": event.get("payload", {})})


## Events are handled one at a time so an event meant for the next step is never swallowed by the previous one.
func tick() -> Array:
	if session == "running":
		while not _queue.is_empty() and session == "running":
			var event: Dictionary = _queue.pop_front()
			if event.type == "step.confirm":
				_history.confirmed = true
			_history.events.append(event)
			_settle()
		_settle()
	var out := _outbox
	_outbox = []
	return out


func show_me() -> String:
	if session != "running" or current < 0:
		return "denied"
	var step: Dictionary = tutorial.steps[current]
	if step.show.is_empty():
		if step.highlight != "" and _support("ui.highlight") != "unsupported":
			_emit("highlight", step.id, "", step.highlight)
			return "executed"
		return "unsupported"
	if _support("actions.execute") == "unsupported":
		return "unsupported"
	return _run_actions(step.show, 0, false)


func do_it() -> String:
	if session != "running" or current < 0:
		return "denied"
	var step: Dictionary = tutorial.steps[current]
	if already_done and not step.goal.is_empty():
		# Nothing is left to do, so this completes the step like Confirm step. If the work was undone meanwhile, the
		# step goes back to normal detection and the actions run.
		if _evaluate(step.goal):
			_history.confirmed = true
			return "executed"
		already_done = false
	if step.doIt.is_empty() or _support("actions.execute") == "unsupported":
		_emit("notice", step.id, tutorial.messages.manualOnly)
		return "unsupported"
	return _run_actions(step.doIt, 0, false)


func confirm_action(accept: bool) -> String:
	if _pending < 0 or session != "running":
		return "denied"
	var from := _pending
	_pending = -1
	if not accept:
		_emit("notice", _step_id(), "Automatic action cancelled.")
		return "denied"
	return _run_actions(tutorial.steps[current].doIt, from, true)


func skip() -> void:
	if session != "running" or current < 0:
		return
	var index := current
	_states[index] = "skipped"
	_emit("clear_highlight", tutorial.steps[index].id)
	_enter(index + 1)


func save() -> Dictionary:
	return {"format": "tutorlume.tutorial.state", "version": 1, "tutorialId": tutorial.id,
		"tutorialVersion": tutorial.version, "session": session, "currentStep": _step_id(), "alreadyDone": already_done,
		"steps": _step_table()}


func restore(state: Variant) -> bool:
	if typeof(state) != TYPE_DICTIONARY or state.get("format") != "tutorlume.tutorial.state" or state.get("tutorialId") != tutorial.id:
		diag.error("persistence.mismatch", "", "the saved state belongs to a different tutorial")
		return false
	if typeof(state.get("steps")) != TYPE_DICTIONARY:
		diag.error("persistence.corrupt", "/steps", "the saved state has no step table")
		return false
	for i in tutorial.steps.size():
		var v: Variant = state.steps.get(tutorial.steps[i].id, "pending")
		_states[i] = v if ["completed", "skipped", "waiting_for_detection"].has(v) else "pending"
	var index := _index_of(str(state.get("currentStep", "")))
	_queue = []
	_outbox = []
	_pending = -1
	already_done = false
	if state.get("session") == "completed":
		session = "completed"
		current = -1
		return true
	if state.get("session") != "running" or index < 0:
		diag.add("persistence.step_missing", "warning", "/currentStep", "the saved step no longer exists, resuming at the first unfinished step")
		var first := 0
		while first < _states.size() and (_states[first] == "completed" or _states[first] == "skipped"):
			first += 1
		session = "running"
		_enter(first)
		return true
	session = "running"
	# The goal is re-checked against the real editor, never trusted from disk. The learner already saw this step, so a
	# goal that holds now completes it; a step that was waiting as already done keeps waiting for step.confirm.
	_enter(index, false)
	if state.get("alreadyDone") == true and session == "running" and current == index and not manual_fallback \
			and tutorial.get("onAlreadyDone", "confirm") != "advance" and not tutorial.steps[index].goal.is_empty():
		already_done = true
		_emit("notice", tutorial.steps[index].id, tutorial.messages.alreadyDone)
	return true


func snapshot() -> Dictionary:
	return {"session": session, "step": _step_id(), "stepState": _states[current] if current >= 0 else "pending",
		"manualFallback": manual_fallback, "alreadyDone": already_done, "awaitingConfirmation": _pending >= 0,
		"steps": _step_table()}


func _step_table() -> Dictionary:
	var out := {}
	for i in tutorial.steps.size():
		out[tutorial.steps[i].id] = _states[i]
	return out


func _step_id() -> String:
	return tutorial.steps[current].id if current >= 0 else ""


func _index_of(id: String) -> int:
	for i in tutorial.steps.size():
		if tutorial.steps[i].id == id:
			return i
	return -1


func _support(capability: String) -> String:
	return _capabilities.get(capability, "unsupported")


func _warn_once(code: String, path: String, message: String) -> void:
	var key := code + "|" + path
	if not _warned.has(key):
		_warned[key] = true
		diag.add(code, "warning", path, message)


func _emit(kind: String, step_id: String, text: String = "", element: String = "", index: int = 0, total: int = 0) -> void:
	_outbox.append({"kind": kind, "step": step_id, "text": text, "element": element, "index": index, "total": total})


func _finish(state: String, text: String) -> void:
	session = state
	already_done = false
	if current >= 0:
		_emit("clear_highlight", tutorial.steps[current].id)
	_emit("tutorial_completed" if state == "completed" else "tutorial_failed", "", text)


func _required(c: Dictionary, out: Dictionary) -> void:
	match c.kind:
		"selection-matches":
			out["selection.read"] = true
			out["objects.inspect"] = true
		"object-exists", "component-exists", "property-equals":
			out["objects.inspect"] = true
		"property-changed":
			out["objects.inspect"] = true
			out["events.subscribe"] = true
		"event-received":
			out["events.subscribe"] = true
	for child in c.children:
		_required(child, out)


## fresh = false only when restoring a step the learner already saw.
func _enter(index: int, fresh: bool = true) -> void:
	var steps: Array = tutorial.steps
	if index < 0 or index >= steps.size():
		_finish("completed", tutorial.title)
		return
	_transitions += 1
	if _transitions > policy.maxTransitions:
		diag.error("runtime.transition_limit", steps[index].id, "too many step transitions, the tutorial looks like an endless loop")
		_finish("failed", "The tutorial was stopped because it never ends.")
		return
	var step: Dictionary = steps[index]
	if not step.levels.is_empty() and not step.levels.has(profile.level):
		_states[index] = "skipped"  # not meant for this learner level
		_enter(index + 1)
		return
	current = index
	_states[index] = "waiting_for_detection"
	_history = {"events": [], "actions": {}, "confirmed": false}
	_pending = -1
	already_done = false
	if adapter.has_method("step_entered"):
		adapter.step_entered()  # before the goal is first checked
	var needed := {}
	for c in step.requires:
		needed[c] = true
	if not step.goal.is_empty():
		_required(step.goal, needed)
	manual_fallback = false
	var names := needed.keys()
	names.sort()
	for capability in names:
		if _support(capability) == "unsupported":
			manual_fallback = true
			_warn_once("runtime.capability_missing", step.id, "adapter does not support '%s'; the step needs manual confirmation" % capability)
	_emit("step_shown", step.id, step.title, "", index + 1, steps.size())
	if step.highlight != "" and _support("ui.highlight") != "unsupported":
		_emit("highlight", step.id, "", step.highlight)
	if step.hint != "" and profile.showHints:
		_emit("hint", step.id, step.hint)
	if manual_fallback:
		_emit("notice", step.id, "This editor cannot verify this step automatically. Confirm it when you are done.")
	# A goal that already holds before the learner did anything here (the project, or an earlier tutorial, did it) does
	# not complete the step unseen: it waits for step.confirm. The event history is still empty, so only state counts;
	# events and changes after the step was shown complete it as usual.
	if fresh and tutorial.get("onAlreadyDone", "confirm") != "advance" and not manual_fallback and not step.goal.is_empty() \
			and _evaluate(step.goal):
		already_done = true
		_emit("notice", step.id, tutorial.messages.alreadyDone)


func _resolve(c: Dictionary) -> Dictionary:
	var r: Dictionary = adapter.resolve_object(c.object)
	if r.status == "ambiguous":
		_warn_once("runtime.ambiguous_object", c.object.name, "more than one object matches '%s'; add an objectType to the tutorial" % c.object.name)
	return r


func _evaluate(c: Dictionary) -> bool:
	match c.kind:
		"manual":
			return _history.confirmed
		"selection-matches":
			var r := _resolve(c)
			return r.status == "found" and r.handle != "" and adapter.selection() == r.handle
		"object-exists":
			return _resolve(c).status == "found"
		"component-exists":
			var r := _resolve(c)
			return r.status == "found" and adapter.has_component(r.handle, c.component)
		"property-equals":
			var r := _resolve(c)
			if r.status != "found":
				return false
			var got: Array = adapter.get_property(r.handle, c.component, c.property)
			return got[0] and _equal(got[1], c.value)
		"property-changed":
			if _resolve(c).status != "found":
				return false
			for e in _history.events:
				if e.type == "editor.property.changed" and e.payload.get("object") == c.object.name and e.payload.get("property") == c.property:
					var component: String = e.payload.get("component", "")
					if not (c.component != "" and component != "" and component != c.component):
						return true
			return false
		"event-received":
			return _history.events.any(func(e): return e.type == c.event)
		"action-succeeded":
			return _history.actions.has(c.action)
		"host":
			return adapter.has_method("host_check") and adapter.host_check(c.check) == true
		"all":
			return c.children.all(_evaluate)
		"any":
			return c.children.any(_evaluate)
		"not":
			return not c.children.is_empty() and not _evaluate(c.children[0])
	return false


## JSON numbers are floats while editor properties may be ints; anything else must match in type and value.
func _equal(a: Variant, b: Variant) -> bool:
	if typeof(a) in [TYPE_INT, TYPE_FLOAT] and typeof(b) in [TYPE_INT, TYPE_FLOAT]:
		return is_equal_approx(a, b)
	if typeof(a) != typeof(b):
		return false
	if typeof(a) == TYPE_ARRAY:
		if a.size() != b.size():
			return false
		for i in a.size():
			if not _equal(a[i], b[i]):
				return false
		return true
	if typeof(a) == TYPE_DICTIONARY:
		if a.size() != b.size():
			return false
		for key in a:
			if not b.has(key) or not _equal(a[key], b[key]):
				return false
		return true
	return a == b


func _advance_from(index: int) -> void:
	for branch in tutorial.steps[index].next:
		if branch.has("when") and not _evaluate(branch.when):
			continue
		if branch.target == "$end":
			_finish("completed", tutorial.title)
			return
		_enter(_index_of(branch.target))
		return
	_enter(index + 1)


func _goal_satisfied() -> bool:
	var step: Dictionary = tutorial.steps[current]
	if step.goal.is_empty() or manual_fallback or already_done:
		return _history.confirmed
	return _evaluate(step.goal)


func _settle() -> void:
	while session == "running" and current >= 0 and _states[current] == "waiting_for_detection" and _goal_satisfied():
		var done := current
		var step: Dictionary = tutorial.steps[done]
		_states[done] = "completed"
		_emit("step_completed", step.id, step.title)
		_emit("clear_highlight", step.id)
		_advance_from(done)


func _run_actions(list: Array, from: int, first_confirmed: bool) -> String:
	for i in range(from, list.size()):
		var risk: int = Core.CATALOG[list[i].id].risk
		if (risk >= 4 or risk > policy.autoMaxRisk) and not (first_confirmed and i == from):
			_pending = i
			_emit("confirmation_needed", _step_id(), list[i].id)
			return "needs_confirmation"
		var result: Dictionary = adapter.execute(list[i])
		if not result.ok:
			var error: String = result.get("error", "")
			diag.error("runtime.action_failed", list[i].id, error if error != "" else "the action failed")
			_emit("notice", _step_id(), "%s %s" % [tutorial.messages.actionFailed, error])
			return "failed"
		_history.actions[list[i].id] = true
	return "executed"
