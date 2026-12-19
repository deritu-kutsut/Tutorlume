@tool
extends EditorPlugin
## Adds the Tutorlume dock and a Project > Tools entry. Other tools open it through the Engine metadata
## "tutorlume_open" (a Callable taking a *.tutorial.json path, or "" to just show the dock).

const Panel_ = preload("panel.gd")
const OPEN := &"tutorlume_open"
const MENU := "Tutorlume Tutorials"

var _dock: Control


func _enter_tree() -> void:
	_dock = Panel_.new()
	_dock.name = "Tutorlume"
	add_control_to_dock(DOCK_SLOT_RIGHT_UL, _dock)
	add_tool_menu_item(MENU, func() -> void: open(""))
	Engine.set_meta(OPEN, open)


func _exit_tree() -> void:
	Engine.remove_meta(OPEN)
	remove_tool_menu_item(MENU)
	remove_control_from_docks(_dock)
	_dock.queue_free()


func open(path: String) -> void:
	_dock.refresh_list()
	# Newer editors wrap a dock's control in their own node, so look up for the tab bar.
	var tab: Node = _dock
	while tab.get_parent() != null and not tab.get_parent() is TabContainer:
		tab = tab.get_parent()
	var tabs := tab.get_parent() as TabContainer
	if tabs != null:
		tabs.current_tab = tabs.get_tab_idx_from_control(tab as Control)
	if path != "":
		_dock.open_file(path)
