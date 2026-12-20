extends SceneTree
## Runs the example tutorial on the Godot adapter and dock (headless, on a scene built here).
##   godot --headless --path hosts/godot --script res://tests/run_host.gd

const Panel_ = preload("res://addons/tutorlume/panel.gd")

var _failed := 0


class Selection_ extends RefCounted:
	var picked: Array = []
	func get_selected_nodes() -> Array: return picked
	func clear() -> void: picked = []
	func add_node(node: Node) -> void: picked.append(node)


class Tool extends RefCounted:
	var done := false
	func check(name: String) -> bool: return name == "flag" and done
	func run(name: String) -> String:
		done = name == "set"
		return "" if done else "no"
	func tutorial_dir() -> String: return "user://tool_tutorials"


func _initialize() -> void:
	_run.call_deferred()


func _check(label: String, ok: bool) -> void:
	if not ok:
		_failed += 1
	print(("ok   " if ok else "FAIL ") + label)


func _walk(panel: Control) -> void:
	for i in 20:
		if panel.view.completed:
			return
		var before: String = panel.view.progress
		panel.do_it()
		if panel.runtime.snapshot().awaitingConfirmation:
			panel.answer_confirmation(true)
		if panel.view.progress == before and not panel.view.completed:
			panel.confirm_step()


func _run() -> void:
	DirAccess.remove_absolute(Panel_.STATE_PATH)
	var scene := Node3D.new()
	scene.name = "Main"
	root.add_child(scene)
	var selection := Selection_.new()
	DirAccess.make_dir_recursive_absolute("user://tool_tutorials")
	var file := FileAccess.open("user://tool_tutorials/tool.tutorial.json", FileAccess.WRITE)
	file.store_string(JSON.stringify({"schemaVersion": "1.0", "id": "tool", "title": "Tool", "steps": [
		{"id": "a", "title": "A", "goal": {"type": "host", "check": "tool.flag"}, "doIt": [{"action": "host.run", "args": {"name": "tool.set"}}]}]}))
	file.close()
	Engine.set_meta(&"tutorlume_hosts", {"tool": Tool.new()})

	var panel: Control = Panel_.new()
	panel.adapter.scene_root = func() -> Node: return scene
	panel.adapter.selection_provider = func() -> Object: return selection
	root.add_child(panel)

	_check("example tutorial starts", panel.open_file("res://addons/tutorlume/tutorials/first-object.tutorial.json") and panel.view.progress == "Step 1 of 5")
	panel.do_it()
	_check("creates the object", scene.get_node_or_null("Player") != null and panel.view.progress == "Step 2 of 5")

	# A second dock resumes where the first one left off.
	var other: Control = Panel_.new()
	other.adapter.scene_root = func() -> Node: return scene
	other.adapter.selection_provider = func() -> Object: return selection
	root.add_child(other)
	other.open_file("res://addons/tutorlume/tutorials/first-object.tutorial.json")
	_check("progress resumes", other.view.progress == "Step 2 of 5")
	other.free()

	panel.do_it()
	_check("selects it", selection.picked.size() == 1 and panel.view.progress == "Step 3 of 5")
	_walk(panel)
	_check("example tutorial completes (%s %s)" % [panel.view.progress, panel.view.notice], panel.view.completed)

	# Started again on a scene where Player already exists: the first step is shown with the notice and waits.
	panel.open_file("res://addons/tutorlume/tutorials/first-object.tutorial.json")
	var confirm: Button = panel._actions.get_children().filter(func(b): return b.text == "Confirm step")[0]
	panel.pump()
	_check("a step already done is shown with the notice", panel.view.progress == "Step 1 of 5"
		and panel.view.notice == panel.runtime.tutorial.messages.alreadyDone and panel.runtime.already_done)
	_check("the Confirm step button is shown for it", confirm.visible)
	panel.confirm_step()
	_check("Confirm step completes it", panel.view.progress == "Step 2 of 5" and panel.runtime.snapshot().steps["create-object"] == "completed")

	_check("a registered tool's tutorial is listed and runs", panel.open_file("user://tool_tutorials/tool.tutorial.json"))
	_walk(panel)
	_check("its host goal completes", panel.view.completed)

	DirAccess.remove_absolute(Panel_.STATE_PATH)
	DirAccess.remove_absolute("user://tool_tutorials/tool.tutorial.json")
	print("FAILED: %d" % _failed if _failed > 0 else "ALL PASSED")
	quit(1 if _failed > 0 else 0)
