@tool
extends RefCounted
## Answers the runtime's questions against the edited scene. Objects are nodes found by name; a "component"
## is a child node, found by class or name. Editor access goes through `scene_root` and `selection_provider`,
## so the adapter also works headless in tests.
##
## Other tools plug their tutorials in without depending on this addon, through the Engine metadata
## "tutorlume_hosts": { "<prefix>": object with check(name) -> bool, run(name) -> String error,
## tutorial_dir() -> String, and optionally step_entered() }. "host" goals, "host.run" actions and element ids that start with "<prefix>."
## go to that object.

const HOSTS := &"tutorlume_hosts"
## Component names shared with the other editors, so the same tutorial file runs here.
const ALIASES := {"rigidbody": "RigidBody3D", "boxcollider": "CollisionShape3D", "meshrenderer": "MeshInstance3D",
	"light": "OmniLight3D", "camera": "Camera3D", "audiosource": "AudioStreamPlayer3D"}

## Returns the root of the edited scene.
var scene_root: Callable = func() -> Node: return EditorInterface.get_edited_scene_root()
## Returns the EditorSelection (or anything with get_selected_nodes, clear and add_node).
var selection_provider: Callable = func() -> Object: return EditorInterface.get_selection()


static func hosts() -> Dictionary:
	return Engine.get_meta(HOSTS, {})


func capabilities() -> Dictionary:
	return {"selection.read": "native", "objects.inspect": "native", "actions.execute": "native",
		"actions.undo": "unsupported", "ui.highlight": "partial", "events.subscribe": "unsupported",
		"ui.blocking": "unsupported", "timeline.inspect": "unsupported"}


## Lets tools take their "since the step started" snapshots and drop old highlights.
func step_entered() -> void:
	for host in hosts().values():
		if host.has_method("step_entered"):
			host.step_entered()


func _split(name: String) -> Array:
	var dot := name.find(".")
	if dot < 0:
		return [null, ""]
	return [hosts().get(name.substr(0, dot)), name.substr(dot + 1)]


func host_check(name: String) -> bool:
	var target := _split(name)
	return target[0] != null and target[0].check(target[1]) == true


func _run_host(name: String) -> Dictionary:
	var target := _split(name)
	if target[0] == null:
		return _fail("unknown host action '%s'" % name)
	var problem: String = target[0].run(target[1])
	return _ok() if problem == "" else _fail(problem)


func _find(node: Node, ref: Dictionary, out: Array) -> void:
	var type: String = ref.get("objectType", "")
	if node.name == ref.name and (type in ["", "GameObject", "Actor", "Instance"] or node.is_class(type)):
		out.append(node)
	for child in node.get_children():
		_find(child, ref, out)


func _matches(ref: Dictionary) -> Array:
	var out: Array = []
	var root: Node = scene_root.call()
	if root != null:
		_find(root, ref, out)
	return out


func resolve_object(ref: Dictionary) -> Dictionary:
	var found := _matches(ref)
	if found.size() == 1:
		return {"status": "found", "handle": str(found[0].get_instance_id())}
	return {"status": "not_found" if found.is_empty() else "ambiguous", "handle": ""}


func _node(handle: String) -> Node:
	return instance_from_id(int(handle)) as Node


func selection() -> String:
	var picked: Array = selection_provider.call().get_selected_nodes()
	return str(picked[0].get_instance_id()) if not picked.is_empty() else ""


func _component(node: Node, component: String) -> Node:
	for child in node.get_children():
		if child.is_class(ALIASES.get(component.to_lower(), component)) or str(child.name).to_lower() == component.to_lower():
			return child
	return null


func has_component(handle: String, component: String) -> bool:
	var node := _node(handle)
	return node != null and _component(node, component) != null


func get_property(handle: String, component: String, property: String) -> Array:
	var node := _node(handle)
	if node != null and component != "":
		node = _component(node, component)
	if node == null or not property in node:
		return [false, null]
	var value: Variant = node.get(property)
	match typeof(value):
		TYPE_VECTOR2:
			return [true, [value.x, value.y]]
		TYPE_VECTOR3:
			return [true, [value.x, value.y, value.z]]
		TYPE_COLOR:
			return [true, [value.r, value.g, value.b]]
		TYPE_STRING_NAME, TYPE_NODE_PATH:
			return [true, str(value)]
	return [true, value]


func _ok() -> Dictionary:
	return {"ok": true, "error": ""}


func _fail(error: String) -> Dictionary:
	return {"ok": false, "error": error}


## Creates a node of an engine class under `parent`, saved with the scene.
func _add(parent: Node, type: String, name: String) -> bool:
	if not ClassDB.class_exists(type) or not ClassDB.can_instantiate(type) or not ClassDB.is_parent_class(type, "Node"):
		return false
	var node: Node = ClassDB.instantiate(type)
	node.name = name
	parent.add_child(node, true)
	node.owner = scene_root.call()
	_mark_unsaved()
	return true


func _mark_unsaved() -> void:
	if Engine.is_editor_hint():
		EditorInterface.mark_scene_as_unsaved()


func execute(action: Dictionary) -> Dictionary:
	var args: Dictionary = action.args
	match action.id:
		"host.run":
			return _run_host(str(args.name))
		"editor.focus_element":
			return _run_host(str(args.element)) if _split(str(args.element))[0] != null else _ok()
		"editor.open_panel":
			if Engine.is_editor_hint() and args.panel == "scene_view":
				EditorInterface.set_main_screen_editor("3D")
			return _ok()
		"editor.import_asset":
			return _fail("import_asset is not supported by the Godot host yet")
		"editor.create_folder":
			var path := str(args.path).replace("\\", "/")
			if path.contains("..") or path.contains(":") or path.begins_with("/"):
				return _fail("invalid folder path")
			return _ok() if DirAccess.make_dir_recursive_absolute("res://" + path) == OK else _fail("could not create the folder")
		"editor.create_object":
			var root: Node = scene_root.call()
			if root == null:
				return _fail("open or create a scene first")
			var type: String = args.get("objectType", "")
			if type in ["", "GameObject", "Actor", "Instance"]:
				type = "Node3D" if root is Node3D else ("Node2D" if root is Node2D else "Node")
			return _ok() if _add(root, type, args.name) else _fail("unknown node type '%s'" % type)
	var ref: Variant = args.get("object")
	if typeof(ref) != TYPE_DICTIONARY:
		return _fail("missing object argument")
	var found := _matches(ref)
	if found.size() > 1:
		return _fail("the object reference is ambiguous: " + ref.name)
	if found.is_empty():
		return _fail("object not found: " + ref.name)
	var node: Node = found[0]
	match action.id:
		"editor.select_object":
			var picker: Object = selection_provider.call()
			picker.clear()
			picker.add_node(node)
			return _ok()
		"editor.add_component":
			if _component(node, args.component) != null:
				return _ok()
			return _ok() if _add(node, ALIASES.get(str(args.component).to_lower(), args.component), args.component) else _fail("unknown component '%s'" % args.component)
		"editor.set_property":
			if str(args.get("component", "")) != "":
				node = _component(node, args.component)
				if node == null:
					return _fail("component '%s' not found" % args.component)
			var property: String = args.property
			if not property in node:
				return _fail("property '%s' not found" % property)
			var current: Variant = node.get(property)
			var value: Variant = args.value
			if typeof(value) == TYPE_ARRAY:
				if typeof(current) == TYPE_VECTOR3 and value.size() == 3:
					value = Vector3(value[0], value[1], value[2])
				elif typeof(current) == TYPE_VECTOR2 and value.size() == 2:
					value = Vector2(value[0], value[1])
				elif typeof(current) == TYPE_COLOR and value.size() >= 3:
					value = Color(value[0], value[1], value[2])
			node.set(property, value)
			_mark_unsaved()
			return _ok()
	return _fail(action.id + " is not supported by the Godot host")
