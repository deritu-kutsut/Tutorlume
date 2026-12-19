@tool
extends Control
## The tutorial dock: picker, preferences, progress, step card and buttons. Progress and preferences are
## saved in user://tutorlume.cfg.

const Core = preload("core.gd")
const Runtime = preload("runtime.gd")
const Adapter = preload("adapter.gd")

const STATE_PATH := "user://tutorlume.cfg"
const BACKGROUND := Color("07171f")
const CARD := Color("0c2330")
const RAISED := Color("223946")
const BORDER := Color("234d65")
const TEXT := Color("eafbff")
const MUTED := Color("93a9b1")
const ACCENT := Color("22d3c5")
const ON_ACCENT := Color("062a27")

var adapter := Adapter.new()
var runtime: Runtime = null
## Step texts and state shown by the dock; also what the tests read.
var view := {"title": "", "body": "", "hint": "", "notice": "", "progress": "", "completed": false}

var _paths: Array = []
var _doc: Dictionary = {}
var _state := ConfigFile.new()
var _ratio := 0.0
var _elapsed := 0.0
var _picker: OptionButton
var _language: OptionButton
var _level: OptionButton
var _hints: CheckBox
var _active: VBoxContainer
var _title: Label
var _progress: Label
var _bar: ProgressBar
var _card: PanelContainer
var _body: RichTextLabel
var _hint_box: PanelContainer
var _hint: Label
var _notice: Label
var _actions: HFlowContainer
var _confirm: ConfirmationDialog


func _ready() -> void:
	_state.load(STATE_PATH)
	_build()
	refresh_list()


func _box(color: Color, radius: int = 10, margin: int = 10, border: bool = false) -> StyleBoxFlat:
	var box := StyleBoxFlat.new()
	box.bg_color = color
	box.set_corner_radius_all(radius)
	box.set_content_margin_all(margin)
	if border:
		box.border_color = BORDER
		box.set_border_width_all(1)
	return box


func _weight(bold: bool) -> Font:
	var path: String = get_script().resource_path.get_base_dir().path_join("fonts/Nunito-%s.ttf" % ("Bold" if bold else "Regular"))
	if ResourceLoader.exists(path):
		return load(path)
	var font := FontFile.new()  # not imported yet (a fresh copy of the addon)
	return font if font.load_dynamic_font(path) == OK else ThemeDB.fallback_font


func _make_theme() -> Theme:
	var made := Theme.new()
	made.default_font = _weight(false)
	made.default_font_size = 14
	for type in ["Button", "OptionButton", "CheckBox"]:
		made.set_font("font", type, _weight(true))
		for item in ["font_color", "font_hover_color", "font_pressed_color", "font_focus_color"]:
			made.set_color(item, type, TEXT)
	for type in ["Button", "OptionButton"]:
		var normal := _box(CARD, 10, 8, true)
		normal.border_width_bottom = 3
		made.set_stylebox("normal", type, normal)
		made.set_stylebox("hover", type, _box(RAISED, 10, 8, true))
		made.set_stylebox("pressed", type, _box(RAISED, 10, 8, true))
		made.set_stylebox("focus", type, StyleBoxEmpty.new())
	made.set_color("font_color", "Label", TEXT)
	made.set_color("default_color", "RichTextLabel", TEXT)
	return made


func _label(parent: Node, color: Color, size: int, bold: bool = false) -> Label:
	var label := Label.new()
	label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	label.add_theme_color_override("font_color", color)
	label.add_theme_font_size_override("font_size", size)
	if bold:
		label.add_theme_font_override("font", _weight(true))
	parent.add_child(label)
	return label


func _button(parent: Node, text: String, on_press: Callable, primary: bool = false) -> Button:
	var button := Button.new()
	button.text = text
	if primary:
		for item in ["font_color", "font_hover_color", "font_pressed_color", "font_focus_color"]:
			button.add_theme_color_override(item, ON_ACCENT)
		for item in ["normal", "hover", "pressed"]:
			button.add_theme_stylebox_override(item, _box(ACCENT, 10, 8))
	button.pressed.connect(on_press)
	parent.add_child(button)
	return button


func _build() -> void:
	custom_minimum_size = Vector2(300, 320)
	auto_translate_mode = Node.AUTO_TRANSLATE_MODE_DISABLED  # the editor would translate half of the buttons
	theme = _make_theme()
	var background := Panel.new()
	background.add_theme_stylebox_override("panel", _box(BACKGROUND, 0, 0))
	background.set_anchors_preset(Control.PRESET_FULL_RECT)
	add_child(background)
	var scroll := ScrollContainer.new()
	scroll.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT, Control.PRESET_MODE_MINSIZE, 10)
	scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
	add_child(scroll)
	var column := VBoxContainer.new()
	column.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	column.add_theme_constant_override("separation", 10)
	scroll.add_child(column)

	var top := HBoxContainer.new()
	column.add_child(top)
	_picker = OptionButton.new()
	_picker.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_picker.clip_text = true
	_picker.fit_to_longest_item = false  # a long title must not widen the dock
	top.add_child(_picker)
	_button(top, "Start", func() -> void: start_selected(), true)

	var prefs := HFlowContainer.new()
	column.add_child(prefs)
	_language = OptionButton.new()
	prefs.add_child(_language)
	_level = OptionButton.new()
	for level in Core.LEVELS:
		_level.add_item(level.capitalize())
	_level.select(maxi(Core.LEVELS.find(_state.get_value("prefs", "level", "beginner")), 0))
	prefs.add_child(_level)
	_hints = CheckBox.new()
	_hints.text = "Hints"
	_hints.button_pressed = _state.get_value("prefs", "hints", true)
	prefs.add_child(_hints)
	_level.item_selected.connect(func(_i) -> void: _preferences_changed())
	_language.item_selected.connect(func(_i) -> void: _preferences_changed())
	_hints.toggled.connect(func(_on) -> void: _preferences_changed())

	_active = VBoxContainer.new()
	_active.visible = false
	_active.add_theme_constant_override("separation", 10)
	column.add_child(_active)
	_title = _label(_active, ACCENT, 20, true)
	_progress = _label(_active, MUTED, 11, true)
	_bar = ProgressBar.new()
	_bar.show_percentage = false
	_bar.max_value = 1.0
	_bar.step = 0.001
	_bar.custom_minimum_size.y = 6
	_bar.add_theme_stylebox_override("background", _box(RAISED, 3, 0))
	_bar.add_theme_stylebox_override("fill", _box(ACCENT, 3, 0))
	_active.add_child(_bar)
	_card = PanelContainer.new()
	var card := _card
	card.add_theme_stylebox_override("panel", _box(CARD, 12, 14, true))
	_active.add_child(card)
	var inside := VBoxContainer.new()
	inside.add_theme_constant_override("separation", 10)
	card.add_child(inside)
	_body = RichTextLabel.new()
	_body.fit_content = true
	_body.selection_enabled = true  # steps can carry code to copy
	_body.add_theme_stylebox_override("normal", StyleBoxEmpty.new())
	inside.add_child(_body)
	_hint_box = PanelContainer.new()
	var side := _box(RAISED, 8, 8)
	side.border_color = ACCENT
	side.border_width_left = 3
	_hint_box.add_theme_stylebox_override("panel", side)
	inside.add_child(_hint_box)
	_hint = _label(_hint_box, TEXT, 13)
	_notice = _label(inside, ACCENT, 13, true)
	_actions = HFlowContainer.new()
	_active.add_child(_actions)
	_button(_actions, "Show me", func() -> void: show_me())
	_button(_actions, "Do it for me", func() -> void: do_it(), true)
	_button(_actions, "Confirm step", func() -> void: confirm_step(), true)
	_button(_actions, "Skip", func() -> void: skip())
	_button(_actions, "Restart", func() -> void: restart())

	_confirm = ConfirmationDialog.new()
	_confirm.dialog_text = "This action changes your project. Let the tutorial do it for you?"
	_confirm.confirmed.connect(func() -> void: answer_confirmation(true))
	_confirm.canceled.connect(func() -> void: answer_confirmation(false))
	add_child(_confirm)


## Tutorial files: the addon's examples, the project's own and those of every registered tool.
func tutorial_folders() -> Array:
	var folders: Array = [get_script().resource_path.get_base_dir().path_join("tutorials"), "res://tutorlume_tutorials"]
	for host in Adapter.hosts().values():
		folders.append(host.tutorial_dir())
	return folders


func refresh_list() -> void:
	var picked: String = _paths[_picker.selected] if _picker.selected >= 0 and _picker.selected < _paths.size() else ""
	_paths = []
	_picker.clear()
	for folder in tutorial_folders():
		if not DirAccess.dir_exists_absolute(folder):
			continue
		for file in DirAccess.get_files_at(folder):
			if file.ends_with(".tutorial.json"):
				var path: String = folder.path_join(file)
				_paths.append(path)
				var doc: Variant = JSON.parse_string(FileAccess.get_file_as_string(path))
				_picker.add_item(str(doc.get("title", file)) if typeof(doc) == TYPE_DICTIONARY else file)
	if not _paths.is_empty():
		_picker.select(maxi(_paths.find(picked), 0))


## String tables next to the tutorial, by locale.
func _tables() -> Dictionary:
	var found := {}
	if _picker.selected < 0:
		return found
	var folder: String = _paths[_picker.selected].get_base_dir()
	for file in DirAccess.get_files_at(folder):
		if file.ends_with(".strings.json"):
			var doc: Variant = JSON.parse_string(FileAccess.get_file_as_string(folder.path_join(file)))
			if typeof(doc) == TYPE_DICTIONARY and doc.get("tutorialId") == _doc.get("id"):
				found[doc.get("locale", "")] = doc
	return found


func open_file(path: String) -> bool:
	refresh_list()
	var index := _paths.find(path)
	if index < 0:
		return false
	_picker.select(index)
	return start_selected()


func start_selected(keep_finished: bool = false) -> bool:
	if _picker.selected < 0:
		return false
	var doc: Variant = JSON.parse_string(FileAccess.get_file_as_string(_paths[_picker.selected]))
	var loaded := Core.load_tutorial(doc)
	_active.visible = true
	view = {"title": "", "body": "", "hint": "", "notice": "", "progress": "", "completed": false}
	_ratio = 0.0
	if loaded.tutorial.is_empty():
		runtime = null
		var first: Dictionary = loaded.diagnostics.items[0] if not loaded.diagnostics.items.is_empty() else {}
		view.notice = "The tutorial is not valid: %s %s" % [first.get("code", ""), first.get("path", "")]
		_render()
		return false
	_doc = doc
	runtime = Runtime.new(loaded.tutorial, adapter)
	runtime.set_profile({"level": Core.LEVELS[_level.selected], "showHints": _hints.button_pressed})
	_apply_language()
	var saved: Variant = _state.get_value("progress", _doc.id) if _state.has_section_key("progress", _doc.id) else null
	var resumed := false
	if saved is Dictionary and (saved.get("session") == "running" or (keep_finished and saved.get("session") == "completed")):
		resumed = runtime.restore(saved)
	if not resumed:
		runtime.start()
	if runtime.session == "completed":
		view.completed = true
		view.title = "Tutorial completed!"
		_ratio = 1.0
	pump()
	return true


func _apply_language() -> void:
	var tables := _tables()
	var codes := tables.keys()
	codes.sort()
	var wanted: String = _state.get_value("prefs", "language", "auto")
	_language.clear()
	for item in ["auto", "default"] + codes:
		_language.add_item({"auto": "Auto", "default": "Tutorial's own text"}.get(item, item))
		_language.set_item_metadata(-1 + _language.item_count, item)
		if item == wanted:
			_language.select(_language.item_count - 1)
	_language.visible = not tables.is_empty()
	if wanted == "default" or tables.is_empty():
		return
	var locale := Core.choose_locale(OS.get_locale() if wanted == "auto" else wanted, codes)
	if tables.has(locale):
		runtime.localize(tables[locale])


func _preferences_changed() -> void:
	_state.set_value("prefs", "level", Core.LEVELS[_level.selected])
	_state.set_value("prefs", "hints", _hints.button_pressed)
	if _language.selected >= 0:
		_state.set_value("prefs", "language", _language.get_item_metadata(_language.selected))
	_state.save(STATE_PATH)
	if runtime != null:
		start_selected(true)


## Lets the runtime check the current step and refreshes the dock.
func pump() -> void:
	if runtime == null:
		return
	var commands := runtime.tick()
	for command in commands:
		match command.kind:
			"step_shown":
				view.title = command.text
				view.body = runtime.tutorial.steps[command.index - 1].description
				view.hint = ""
				view.notice = ""
				view.progress = "Step %d of %d" % [command.index, command.total]
				_ratio = float(command.index - 1) / command.total
			"hint":
				view.hint = command.text
			"notice":
				view.notice = command.text
			"confirmation_needed":
				_confirm.popup_centered()
			"tutorial_completed":
				view = {"title": "Tutorial completed!", "body": "", "hint": "", "notice": "", "progress": view.progress, "completed": true}
				_ratio = 1.0
			"tutorial_failed":
				view.notice = command.text
	if not commands.is_empty():
		_state.set_value("progress", _doc.id, runtime.save())
		_state.save(STATE_PATH)
	_render()


func _render() -> void:
	_title.text = view.title
	_progress.text = view.progress.to_upper()
	_bar.value = _ratio
	_body.text = view.body
	_body.visible = view.body != ""
	_hint.text = view.hint
	_hint_box.visible = view.hint != ""
	_notice.text = view.notice
	_notice.visible = view.notice != ""
	_card.visible = _body.visible or _hint_box.visible or _notice.visible
	var running := runtime != null and runtime.session == "running"
	for button in _actions.get_children():
		button.visible = running or button.text == "Restart"


func _report(outcome: String) -> void:
	if outcome == "unsupported":
		view.notice = "This step has to be done by hand."
	elif outcome == "failed" and view.notice == "":
		view.notice = "The automatic action failed. Do this step by hand."
	pump()


func show_me() -> void:
	if runtime != null:
		_report(runtime.show_me())


func do_it() -> void:
	if runtime != null:
		_report(runtime.do_it())


func answer_confirmation(accept: bool) -> void:
	if runtime != null:
		_report(runtime.confirm_action(accept))


func confirm_step() -> void:
	if runtime != null:
		runtime.post({"type": "step.confirm"})
		pump()


func skip() -> void:
	if runtime != null:
		runtime.skip()
		pump()


func restart() -> void:
	if runtime != null:
		view.completed = false
		runtime.restart()
		pump()


func _process(delta: float) -> void:
	_elapsed += delta
	if _elapsed >= 0.25 and is_visible_in_tree():
		_elapsed = 0.0
		pump()
