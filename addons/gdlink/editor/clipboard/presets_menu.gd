@tool
extends RefCounted
const EditorPresetLibrary = preload("res://addons/gdlink/editor/clipboard/editor_preset_library.gd")

## The Presets toolbar menu.
## Owns the preset library (scan, folders, the menu, the save dialog and its file I/O). It never edits the graph:
## inserting a preset goes through the editor's paste command (insert_preset callback, one undo step), and saving
## reads the clipboard / selection through providers; copying the selection is an editor command.

const EditorClipboard = preload("res://addons/gdlink/editor/clipboard/editor_clipboard.gd")
const UIComponents = preload("res://addons/gdlink/editor/ui_components.gd")
const PRESET_MENU_ID_SAVE := 100000
const PRESET_MENU_ID_OPEN_FOLDER := 100001
const PRESET_MENU_ID_SET_CUSTOM := 100002
const PRESET_MENU_ID_CLEAR_CUSTOM := 100003
const PRESET_MENU_ID_RESCAN := 100004
const PRESET_CUSTOM_FOLDER_SETTING := "gdlink/presets/custom_folder"
var _preset_menu_entries: Array = []  # index == menu item id for preset rows

var editor_plugin = null
var _preset_menu_button: MenuButton = null
var _editing_node_p: Callable
var _clipboard_p: Callable
var _selected_bricks_p: Callable
var _selected_frames_p: Callable
var _dialog_parent_p: Callable  # the editor panel: dialogs are its children
var _copy_selection: Callable   # () editor copies the selection into its clipboard
var _insert_preset: Callable    # (entry) editor pastes the preset payload into the active State

func setup(p_editor_plugin, providers: Dictionary, callbacks: Dictionary) -> void:
	editor_plugin = p_editor_plugin
	_editing_node_p = providers.editing_node
	_clipboard_p = providers.clipboard
	_selected_bricks_p = providers.selected_bricks
	_selected_frames_p = providers.selected_frames
	_dialog_parent_p = providers.dialog_parent
	_copy_selection = callbacks.copy_selection
	_insert_preset = callbacks.insert_preset

func _dialog_parent() -> Node:
	return _dialog_parent_p.call()

func _editing_node():
	return _editing_node_p.call()

func _clipboard() -> Dictionary:
	return _clipboard_p.call()

func _selected_bricks() -> Array:
	return _selected_bricks_p.call()

func _selected_frames() -> Array:
	return _selected_frames_p.call()

func _make_preset_menu_button() -> MenuButton:
	var btn := MenuButton.new()
	btn.name = "PresetsButton"
	btn.text = "Presets"
	btn.tooltip_text = "Insert a saved brick layout into the active edit state, or save the clipboard as a new preset"
	btn.focus_mode = Control.FOCUS_NONE
	btn.flat = false
	var popup := btn.get_popup()
	popup.about_to_popup.connect(_rebuild_preset_menu)
	popup.id_pressed.connect(_on_preset_menu_id_pressed)
	return btn

## User-chosen presets folder (editor setting, follows the user across projects). Empty =
## built-in folder only. Presets saved there survive addon upgrades.
func _preset_custom_folder() -> String:
	if not editor_plugin:
		return ""
	var es: EditorSettings = editor_plugin.get_editor_interface().get_editor_settings()
	if es.has_setting(PRESET_CUSTOM_FOLDER_SETTING):
		return str(es.get_setting(PRESET_CUSTOM_FOLDER_SETTING)).strip_edges()
	return ""

func _set_preset_custom_folder(path: String) -> void:
	if not editor_plugin:
		return
	var es: EditorSettings = editor_plugin.get_editor_interface().get_editor_settings()
	es.set_setting(PRESET_CUSTOM_FOLDER_SETTING, path.strip_edges())

## Where 'Save clipboard as preset' writes: the custom folder when set, else built-in.
func _preset_save_folder() -> String:
	var custom := _preset_custom_folder()
	return custom if not custom.is_empty() else EditorPresetLibrary.BUILTIN_DIR

## Rescan the folders every time the menu opens, so a .json dropped in shows up without
## restarting the editor.
func _rebuild_preset_menu() -> void:
	if not _preset_menu_button or not is_instance_valid(_preset_menu_button):
		return
	var popup := _preset_menu_button.get_popup()
	popup.clear()
	var custom := _preset_custom_folder()
	_preset_menu_entries = EditorPresetLibrary.scan(EditorPresetLibrary.BUILTIN_DIR, custom, _preset_running_version())
	var has_target := _editing_node() != null
	var last_group := ""
	for i in _preset_menu_entries.size():
		var entry: Dictionary = _preset_menu_entries[i]
		# Group labels: the built-in top level invites the click, a subfolder is simply its
		# own name (organise by naming folders), the custom folder's top level says Custom.
		var sub := str(entry.get("subfolder", ""))
		var group: String
		if not sub.is_empty():
			group = sub
		elif str(entry.get("source", "")) == "builtin":
			group = "Click to add" if has_target else "Select node - click to add"
		else:
			group = "Custom"
		if group != last_group:
			popup.add_separator(group)
			last_group = group
		popup.add_item("%s  (%d)" % [str(entry.get("name", "")), int(entry.get("brick_count", 0))], i)
		var idx := popup.get_item_index(i)
		popup.set_item_tooltip(idx, str(entry.get("path", "")))
		popup.set_item_disabled(idx, not has_target)
	if _preset_menu_entries.is_empty():
		popup.add_item("(no presets found)", -1)
		popup.set_item_disabled(popup.get_item_index(-1), true)
	popup.add_separator()
	popup.add_item("Save clipboard as preset...", PRESET_MENU_ID_SAVE)
	popup.set_item_tooltip(popup.get_item_index(PRESET_MENU_ID_SAVE),
			"Writes the copied bricks (or the current selection) to %s" % _preset_save_folder())
	popup.add_item("Open presets folder", PRESET_MENU_ID_OPEN_FOLDER)
	popup.add_separator()
	if custom.is_empty():
		popup.add_item("Set custom presets folder...", PRESET_MENU_ID_SET_CUSTOM)
		popup.set_item_tooltip(popup.get_item_index(PRESET_MENU_ID_SET_CUSTOM), ("Presets saved into the built-in addon "
				+ "folder are replaced when the addon is upgraded. Point GDLink at a folder of your own to keep them."))
	else:
		popup.add_item("Change custom presets folder...", PRESET_MENU_ID_SET_CUSTOM)
		popup.set_item_tooltip(popup.get_item_index(PRESET_MENU_ID_SET_CUSTOM), custom)
		popup.add_item("Use built-in folder only", PRESET_MENU_ID_CLEAR_CUSTOM)
	popup.add_item("Rescan", PRESET_MENU_ID_RESCAN)

func _preset_running_version() -> String:
	var version := str(get_meta("gdlink_plugin_version", ""))
	if version.is_empty():
		var plugin_cfg := ConfigFile.new()
		if plugin_cfg.load("res://addons/gdlink/plugin.cfg") == OK:
			version = str(plugin_cfg.get_value("plugin", "version", ""))
	return version

func _on_preset_menu_id_pressed(id: int) -> void:
	match id:
		PRESET_MENU_ID_SAVE:
			_show_save_preset_dialog()
		PRESET_MENU_ID_OPEN_FOLDER:
			var folder := _preset_save_folder()
			DirAccess.make_dir_recursive_absolute(folder)
			OS.shell_open(ProjectSettings.globalize_path(folder))
		PRESET_MENU_ID_SET_CUSTOM:
			_show_custom_preset_folder_dialog()
		PRESET_MENU_ID_CLEAR_CUSTOM:
			_set_preset_custom_folder("")
		PRESET_MENU_ID_RESCAN:
			pass  # about_to_popup rescans; the item exists so the behaviour is discoverable
		_:
			if id >= 0 and id < _preset_menu_entries.size():
				_insert_preset.call(_preset_menu_entries[id])

func _show_custom_preset_folder_dialog() -> void:
	var dialog := EditorFileDialog.new()
	dialog.title = "Custom Presets Folder"
	dialog.file_mode = EditorFileDialog.FILE_MODE_OPEN_DIR
	dialog.access = EditorFileDialog.ACCESS_FILESYSTEM
	var current := _preset_custom_folder()
	if not current.is_empty() and DirAccess.dir_exists_absolute(current):
		dialog.current_dir = current
	dialog.dir_selected.connect(func(dir: String):
		_set_preset_custom_folder(dir)
		dialog.queue_free()
	)
	dialog.canceled.connect(dialog.queue_free)
	_dialog_parent().add_child(dialog)
	dialog.popup_centered_ratio(0.6)

## What 'Save clipboard as preset' saves: the verified system clipboard if it holds a
## GDLink payload, else the in-editor clipboard, else the current selection (copied first).
func _resolve_preset_source_payload() -> Dictionary:
	var system_text := DisplayServer.clipboard_get()
	if not system_text.is_empty() and system_text.begins_with("{"):
		var verified := EditorClipboard._extract_verified_clipboard_payload(system_text)
		if bool(verified.get("ok", false)):
			return verified.get("payload", {})
	if not _clipboard().is_empty() and _clipboard().has("bricks") and not _clipboard().get("bricks", []).is_empty():
		return _clipboard()
	if _editing_node() and (not _selected_bricks().is_empty() or not _selected_frames().is_empty()):
		_copy_selection.call()
		if not _clipboard().is_empty() and _clipboard().has("bricks"):
			return _clipboard()
	return {}

func _show_save_preset_dialog(from_selection: bool = false) -> void:
	var payload: Dictionary = _clipboard() if from_selection else _resolve_preset_source_payload()
	if payload.is_empty() or payload.get("bricks", []).is_empty():
		push_warning("Nothing to save: copy bricks (Ctrl+C) or select bricks or a state frame first")
		return
	var brick_count: int = payload.get("bricks", []).size()
	var target_dir := _preset_save_folder()

	var dialog := AcceptDialog.new()
	dialog.title = "Save Preset"
	var vbox := VBoxContainer.new()
	var info := Label.new()
	info.text = "%d brick(s), %d connection(s)  ->  %s" % [brick_count, payload.get("connections", []).size(), target_dir]
	info.add_theme_font_size_override("font_size", 11)
	var name_edit := LineEdit.new()
	name_edit.placeholder_text = "Name shown in the Presets menu"
	name_edit.max_length = EditorPresetLibrary.MAX_NAME_LENGTH
	name_edit.custom_minimum_size = Vector2(360, 0)
	vbox.add_child(info)
	vbox.add_child(name_edit)
	dialog.add_child(vbox)
	_dialog_parent().add_child(dialog)
	dialog.popup_centered()
	name_edit.grab_focus.call_deferred()  # after the popup has taken focus

	var confirm_action := func():
		var preset_name := name_edit.text.strip_edges()
		if preset_name.is_empty():
			push_warning("Preset not saved: name is empty")
			dialog.queue_free()
			return
		var text: String = EditorPresetLibrary.make_preset_text(payload, preset_name, _preset_running_version())
		var result := EditorPresetLibrary.save_preset(target_dir, preset_name, text)
		if bool(result.get("ok", false)):
			UIComponents.notice("Saved preset '%s' (%d bricks) to %s" % [preset_name, brick_count, str(result.get("path", ""))])
			if editor_plugin and target_dir.begins_with("res://"):
				editor_plugin.get_editor_interface().get_resource_filesystem().scan()
		else:
			push_warning("Preset not saved: %s" % str(result.get("reason", "unknown error")))
		dialog.queue_free()
	dialog.confirmed.connect(confirm_action)
	name_edit.text_submitted.connect(func(_t):
		dialog.hide()
		confirm_action.call()
	)
	dialog.close_requested.connect(dialog.queue_free)
