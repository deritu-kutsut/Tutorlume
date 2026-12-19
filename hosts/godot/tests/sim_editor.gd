extends RefCounted
## Simulated editor, same behaviour as the C++ SimEditor; used by the conformance vectors.

var objects: Array = []
var focused: Array = []
var _caps := {}
var _selected := ""
var _events: Array = []
var _next_id := 1


func _init(state: Dictionary = {}) -> void:
	for id in ["selection.read", "objects.inspect", "ui.highlight", "actions.execute", "events.subscribe"]:
		_caps[id] = "native"
	for id in ["actions.undo", "ui.blocking", "timeline.inspect"]:
		_caps[id] = "unsupported"
	_caps.merge(state.get("capabilities", {}), true)
	for item in state.get("objects", []):
		create(item.name, item.get("type", "GameObject"))
		objects[-1].components.append_array(item.get("components", []))
		objects[-1].properties.merge(item.get("properties", {}), true)
	if state.get("selection", "") != "":
		select(state.selection)
	_events = []


func _matches(ref: Dictionary) -> Array:
	return objects.filter(func(o): return o.name == ref.name and (ref.get("objectType", "") == "" or o.type == ref.objectType))


func _by_handle(handle: String) -> Dictionary:
	for o in objects:
		if o.handle == handle:
			return o
	return {}


func capabilities() -> Dictionary:
	return _caps


func resolve_object(ref: Dictionary) -> Dictionary:
	var found := _matches(ref)
	if found.size() == 1:
		return {"status": "found", "handle": found[0].handle}
	return {"status": "not_found" if found.is_empty() else "ambiguous", "handle": ""}


func selection() -> String:
	return _selected


func has_component(handle: String, component: String) -> bool:
	return _by_handle(handle).get("components", []).has(component)


func get_property(handle: String, component: String, property: String) -> Array:
	var properties: Dictionary = _by_handle(handle).get("properties", {})
	if component != "":
		var key := component + "." + property
		return [properties.has(key), properties.get(key)]
	for key in properties:
		if key == property or key.ends_with("." + property):
			return [true, properties[key]]
	return [false, null]


func select(name: String) -> void:
	var r := resolve_object({"name": name})
	if r.status == "found":
		_selected = r.handle
		_events.append({"type": "editor.selection.changed", "payload": {"object": name}})


func create(name: String, type: String = "") -> void:
	objects.append({"handle": "obj-%d" % _next_id, "name": name, "type": type if type != "" else "GameObject",
		"components": ["Transform"], "properties": {}})
	_next_id += 1
	_events.append({"type": "editor.object.created", "payload": {"object": name}})


func add_component(name: String, component: String) -> void:
	var r := resolve_object({"name": name})
	if r.status == "found":
		_by_handle(r.handle).components.append(component)
		_events.append({"type": "editor.component.added", "payload": {"object": name, "component": component}})


func set_property(name: String, component: String, property: String, value: Variant) -> void:
	var r := resolve_object({"name": name})
	if r.status == "found":
		_by_handle(r.handle).properties[(component + "." if component != "" else "") + property] = value
		_events.append({"type": "editor.property.changed", "payload": {"object": name, "component": component, "property": property}})


func take_events() -> Array:
	var out := _events
	_events = []
	return out


func execute(action: Dictionary) -> Dictionary:
	var ok := {"ok": true, "error": ""}
	var args: Dictionary = action.args
	match action.id:
		"editor.open_panel", "editor.create_folder", "editor.import_asset":
			return ok
		"editor.focus_element":
			focused.append(args.element)
			return ok
		"editor.create_object":
			create(args.name, args.get("objectType", ""))
			return ok
	var ref: Variant = args.get("object")
	if typeof(ref) != TYPE_DICTIONARY:
		return {"ok": false, "error": "missing object argument"}
	var r := resolve_object(ref)
	if r.status != "found":
		return {"ok": false, "error": ("the object reference is ambiguous: " if r.status == "ambiguous" else "object not found: ") + ref.name}
	match action.id:
		"editor.select_object":
			select(ref.name)
		"editor.add_component":
			add_component(ref.name, args.component)
		"editor.set_property":
			set_property(ref.name, args.get("component", ""), args.property, args.value)
		_:
			return {"ok": false, "error": "unsupported action " + action.id}
	return ok
