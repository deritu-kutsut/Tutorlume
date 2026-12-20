extends SceneTree
## Runs conformance/vectors/*.json against the GDScript port.
##   godot --headless --path hosts/godot --script res://tests/run_conformance.gd

const Core = preload("res://addons/tutorlume/core.gd")
const Runtime = preload("res://addons/tutorlume/runtime.gd")
const Sim = preload("res://tests/sim_editor.gd")


func _initialize() -> void:
	var folder := ProjectSettings.globalize_path("res://").path_join("../../conformance/vectors")
	var files := Array(DirAccess.get_files_at(folder)).filter(func(f): return f.ends_with(".json"))
	files.sort()
	var passed := 0
	for file in files:
		var errors := _run(folder, file)
		if errors.is_empty():
			passed += 1
		print(("ok   " if errors.is_empty() else "FAIL ") + file.get_basename())
		for e in errors:
			print("       " + e)
	print("%d/%d vectors passed" % [passed, files.size()])
	quit(0 if passed == files.size() and passed > 0 else 1)


func _read(path: String) -> Variant:
	return JSON.parse_string(FileAccess.get_file_as_string(path))


func _run(folder: String, file: String) -> Array:
	var errors: Array = []
	var vector: Dictionary = _read(folder.path_join(file))
	var doc: Variant = vector.tutorial if vector.has("tutorial") else _read(folder.path_join(vector.tutorialFile))
	var loaded := Core.load_tutorial(doc)
	if loaded.tutorial.is_empty():
		for d in loaded.diagnostics.items:
			errors.append(d.code + " " + d.path)
		return errors
	var sim := Sim.new(vector.get("sim", {}))
	# A string table rewrites the tutorial's texts, so each runtime gets a freshly loaded one.
	var make := func():
		var created := Runtime.new(Core.load_tutorial(doc).tutorial, sim, vector.get("policy", {}))
		if vector.has("profile"):
			created.set_profile(vector.profile)
		if vector.has("strings"):
			created.localize(vector.strings)
		return created
	var runtime: Runtime = make.call()
	var commands: Array = []
	for index in vector.steps.size():
		var op: Dictionary = vector.steps[index]
		var where := "%s step %d (%s)" % [file, index + 1, op.op]
		var outcome := ""
		match op.op:
			"start": runtime.start()
			"restart": runtime.restart()
			"tick", "flush": pass
			"sim.select": sim.select(op.name)
			"sim.create": sim.create(op.name, op.get("type", ""))
			"sim.add_component": sim.add_component(op.name, op.component)
			"sim.set_property": sim.set_property(op.name, op.get("component", ""), op.property, op.value)
			"event": runtime.post({"type": op.type, "payload": op.get("payload", {})})
			"step_confirm": runtime.post({"type": "step.confirm"})
			"show_me": outcome = runtime.show_me()
			"do_it": outcome = runtime.do_it()
			"confirm_action": outcome = runtime.confirm_action(op.get("accept", false))
			"skip": runtime.skip()
			"save_restore":
				var saved: Variant = JSON.parse_string(JSON.stringify(runtime.save()))
				runtime = make.call()
				if not runtime.restore(saved):
					errors.append(where + ": restore failed")
			_: errors.append("unknown op " + str(op.op))
		if not op.get("hold", false):
			for e in sim.take_events():
				runtime.post(e)
			commands = runtime.tick()
		if op.has("expect"):
			_expect(op.expect, where, runtime, sim, commands, outcome, errors)
	return errors


func _expect(expect: Dictionary, where: String, runtime: Runtime, sim: Sim, commands: Array, outcome: String, errors: Array) -> void:
	var actual: Dictionary = runtime.snapshot()
	actual.outcome = outcome
	# stepText / hint / notice: the text of the last such command of this operation; "" when none was emitted.
	actual.stepText = ""
	actual.hint = ""
	actual.notice = ""
	for c in commands:
		if c.kind == "step_shown":
			actual.stepText = c.text
		elif c.kind == "hint":
			actual.hint = c.text
		elif c.kind == "notice":
			actual.notice = c.text
	for key in ["session", "step", "stepState", "outcome", "manualFallback", "alreadyDone", "awaitingConfirmation",
			"stepText", "hint", "notice"]:
		if expect.has(key) and expect[key] != actual[key]:
			errors.append("%s: %s expected '%s' but was '%s'" % [where, key, expect[key], actual[key]])
	var states: Dictionary = expect.get("steps", {})
	for id in states:
		if actual.steps.get(id) != states[id]:
			errors.append("%s: step '%s' expected %s but was %s" % [where, id, states[id], actual.steps.get(id)])
	for code in expect.get("diagnostics", []):
		if not runtime.diag.has(code):
			errors.append(where + ": missing diagnostic " + code)
	if expect.has("commands"):
		var at := 0
		for c in commands:
			if at < expect.commands.size() and expect.commands[at] == c.kind:
				at += 1
		if at != expect.commands.size():
			errors.append(where + ": expected ui commands not produced in order")
	if expect.has("focused") and Array(expect.focused) != Array(sim.focused):
		errors.append(where + ": focused elements differ")
