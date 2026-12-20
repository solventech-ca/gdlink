@tool
extends EditorPlugin

## GDLink Editor Plugin
## Provides the GDLink Logic Bricks interface

const DockController = preload("res://addons/gdlink/editor/dock_controller.gd")
const LogicBricksEditor = preload("res://addons/gdlink/editor/logic_bricks_editor.gd")
const GlobalVariablesManager = preload("res://addons/gdlink/editor/global_variables_manager.gd")
const GlobalVariablesPanel = preload("res://addons/gdlink/editor/variables/global_variables_panel.gd")
const BrickCatalog = preload("res://addons/gdlink/editor/bricks/brick_catalog.gd")
const GDLinkDebuggerPlugin = preload("res://addons/gdlink/editor/gdlink_debugger_plugin.gd")
const TOOL_MENU_TUTORIALS := "GDLink Tutorials"
const TOOL_MENU_GUIDE := "GDLink User Guide"

# Project Settings > GDLink > About (GDLink 2.0: free and open source, MIT; no keys, no activation, no network calls).
const ABOUT_VERSION_SETTING := "gdlink/about/version"
const ABOUT_LICENSE_SETTING := "gdlink/about/license"
const ABOUT_GUIDE_SETTING := "gdlink/about/documentation"
const ABOUT_WEBSITE_SETTING := "gdlink/about/website"
const ABOUT_CONTACT_SETTING := "gdlink/about/contact"
const ABOUT_LICENSE_TEXT := "MIT (see addons/gdlink/LICENSE)"
const ABOUT_WEBSITE_URL := "https://solventech.ca"
const ABOUT_CONTACT_EMAIL := "solventechca@gmail.com"
const ABOUT_SETTING_ORDER := [ABOUT_VERSION_SETTING, ABOUT_LICENSE_SETTING, ABOUT_GUIDE_SETTING, ABOUT_WEBSITE_SETTING,
		ABOUT_CONTACT_SETTING]
const ABOUT_HINTS := {
	ABOUT_VERSION_SETTING: "The installed GDLink version.",
	ABOUT_LICENSE_SETTING: "GDLink is free and open source under the MIT license.",
	ABOUT_GUIDE_SETTING: "The GDLink user guide.",
	ABOUT_WEBSITE_SETTING: "Solven Technology Inc.: help, training and custom projects built with GDLink.",
	ABOUT_CONTACT_SETTING: "Questions, support or work with Solven Technology Inc."
}

var logic_bricks_panel: Control
var globals_panel: Control
var bottom_panel_button: Button
var was_game_running: bool = false  # Track previous game state to detect changes
var _plugin_version: String = "unknown"
var _editor_initialized: bool = false
var _writing_about: bool = false
var _added_gdlink_globals_autoload: bool = false
var _debugger_plugin: EditorDebuggerPlugin = null  # remote visual-debug bridge

const GLOBALS_AUTOLOAD_PATH := "res://addons/gdlink/editor/global_variables_manager.gd"


## True when an autoload entry ("*res://..." or "*uid://...") resolves to a file in the project.
static func _autoload_target_exists(entry: String) -> bool:
	var path := entry.trim_prefix("*")
	if path.begins_with("uid://"):
		var id := ResourceUID.text_to_id(path)
		if id == ResourceUID.INVALID_ID or not ResourceUID.has_id(id):
			return false
		path = ResourceUID.get_id_path(id)
	return FileAccess.file_exists(path)


func _enter_tree():
	if not Engine.is_editor_hint():
		return
	if DisplayServer.get_name() == "headless":
		_setup_project_settings()
		var headless_version := _read_plugin_version()
		_print_startup_banner(headless_version)
		_run_startup_self_test(headless_version)
		return
	_editor_initialized = true
	# Help links under Project > Tools (the GDLink panel also has a Tutorials button).
	add_tool_menu_item(TOOL_MENU_TUTORIALS, func() -> void: OS.shell_open(LogicBricksEditor.GDLINK_TUTORIALS_URL))
	add_tool_menu_item(TOOL_MENU_GUIDE, func() -> void: OS.shell_open(LogicBricksEditor.GDLINK_GUIDE_URL))
	# Register GlobalVariablesManager as autoload singleton when the project does not already provide it. Godot
	# stores the entry as a uid:// path; replacing addons/gdlink (updating GDLink) gives the script a new uid, which
	# left the old entry pointing at nothing and global variables silently off. Repair an entry that resolves to no file.
	if not ProjectSettings.has_setting("autoload/GDLinkGlobals"):
		add_autoload_singleton("GDLinkGlobals", GLOBALS_AUTOLOAD_PATH)
		_added_gdlink_globals_autoload = true
	elif not _autoload_target_exists(str(ProjectSettings.get_setting("autoload/GDLinkGlobals"))):
		remove_autoload_singleton("GDLinkGlobals")
		add_autoload_singleton("GDLinkGlobals", GLOBALS_AUTOLOAD_PATH)
		print("[GDLink] Repaired the GDLinkGlobals autoload (it pointed at a file that no longer exists).")

	# Initialize Project Settings for global variables
	_setup_project_settings()
	call_deferred("_refresh_project_settings_dialog")

	# Create the Logic Bricks editor
	logic_bricks_panel = LogicBricksEditor.new()
	logic_bricks_panel.name = "LogicBricksPanel"
	logic_bricks_panel.editor_plugin = self

	# Always start in bottom panel (required for initialization)
	bottom_panel_button = add_control_to_bottom_panel(logic_bricks_panel, "GDLink")

	# Register the remote visual-debug bridge so a game launched from the
	# editor can stream LGE events back to this panel's graph for live pulsing.
	_debugger_plugin = GDLinkDebuggerPlugin.new()
	_debugger_plugin.panel = logic_bricks_panel
	add_debugger_plugin(_debugger_plugin)

	# Connect to object selection to update panel title
	logic_bricks_panel.object_selected.connect(_on_object_selected)

	# Create Global Variables panel in a real dock so Godot exposes Dock Position controls
	globals_panel = GlobalVariablesPanel.new()
	globals_panel.name = "Global Vars"
	add_control_to_dock(EditorPlugin.DOCK_SLOT_LEFT_BR, globals_panel)
	if logic_bricks_panel:
		globals_panel.variable_changed.connect(func(var_name: String, value: Variant):
			if has_node("/root/GDLinkGlobals"):
				get_node("/root/GDLinkGlobals").load_from_project_settings()
			logic_bricks_panel.notify_global_variable_changed(var_name, value)
		)
		globals_panel.variable_deleted.connect(func(var_name: String):
			if has_node("/root/GDLinkGlobals"):
				get_node("/root/GDLinkGlobals").load_from_project_settings()
			logic_bricks_panel.notify_global_variable_deleted(var_name)
		)
		globals_panel.variable_renamed.connect(func(old_name: String, new_name: String, value: Variant):
			if has_node("/root/GDLinkGlobals"):
				get_node("/root/GDLinkGlobals").load_from_project_settings()
			logic_bricks_panel.notify_global_variable_renamed(old_name, new_name, value)
		)
	call_deferred("_focus_docked_control", globals_panel)

	# Connect to editor signals to maintain panel visibility
	var editor_interface = get_editor_interface()
	if editor_interface:
		# Hook into main screen changes (when switching between 2D/3D/Script editors)
		var main_screen = editor_interface.get_editor_main_screen()
		if main_screen:
			# Connect to main screen changes to restore panel visibility
			if main_screen.has_signal("screen_changed"):
				main_screen.screen_changed.connect(_on_main_screen_changed)

		# Hook into play/stop signals to restore panel after game stops
		# EditorInterface has no play/stop signals, so a timer watches for the change
		call_deferred("_setup_panel_visibility_hooks")

		# Make panel visible immediately and after a short delay to ensure it sticks
		call_deferred("_ensure_panel_visible")
		# A timer rather than await, so _enter_tree does not become a coroutine
		var timer = Timer.new()
		timer.wait_time = 0.1
		timer.one_shot = true
		timer.timeout.connect(_ensure_panel_visible)
		timer.autostart = true
		add_child(timer)

		# Restore saved dock position (deferred to let panel fully initialize first)
		call_deferred("_restore_dock_position")

	# Print version to help confirm reloads
	_plugin_version = _read_plugin_version()
	if logic_bricks_panel and logic_bricks_panel.has_method("set_plugin_version"):
		logic_bricks_panel.set_plugin_version(public_version(_plugin_version))
	_setup_about_watch()
	_print_startup_banner(_plugin_version)

	_run_startup_self_test(_plugin_version)

func enable_live_visual_debug() -> void:
	if _debugger_plugin:
		_debugger_plugin.enable_active_sessions()

func broadcast_visual_debug_focus(bricks: Array) -> void:
	# Forward a live focus change (user selected a different graph during play) to the
	# remote-debugger bridge so debug switches graphs without restarting.
	if _debugger_plugin and _debugger_plugin.has_method("broadcast_focus"):
		_debugger_plugin.broadcast_focus(bricks)

func _save_external_data() -> void:
	# Ctrl+S must flush the current graph before Godot writes the scene. The editor's
	# save_bricks() preserves persisted other-State edges when the visibility cache is
	# incomplete, while honoring explicit user disconnections.
	if is_instance_valid(logic_bricks_panel) and logic_bricks_panel.has_method("flush_for_scene_save"):
		logic_bricks_panel.flush_for_scene_save()

func _print_startup_banner(version: String) -> void:
	print("GDLink v%s" % public_version(version))

func _read_plugin_version() -> String:
	var cfg := ConfigFile.new()
	if cfg.load("res://addons/gdlink/plugin.cfg") != OK:
		return "unknown"
	return str(cfg.get_value("plugin", "version", "unknown"))

# A pre-release build shows the release version without its -rcN suffix.
static func public_version(version: String) -> String:
	var rc := RegEx.create_from_string("-rc[0-9]+$")
	return rc.sub(version.strip_edges(), "")

# The About section is read-only: it is written on every start-up and put back if edited.
func _write_about_settings() -> void:
	_writing_about = true
	var values := {
		ABOUT_VERSION_SETTING: public_version(_read_plugin_version()),
		ABOUT_LICENSE_SETTING: ABOUT_LICENSE_TEXT,
		ABOUT_GUIDE_SETTING: LogicBricksEditor.GDLINK_GUIDE_URL,
		ABOUT_WEBSITE_SETTING: ABOUT_WEBSITE_URL,
		ABOUT_CONTACT_SETTING: ABOUT_CONTACT_EMAIL
	}
	for i in ABOUT_SETTING_ORDER.size():
		var path: String = ABOUT_SETTING_ORDER[i]
		ProjectSettings.set_setting(path, values[path])
		ProjectSettings.set_initial_value(path, values[path])
		ProjectSettings.add_property_info({"name": path, "type": TYPE_STRING, "hint": PROPERTY_HINT_NONE,
				"hint_string": ABOUT_HINTS[path]})
		ProjectSettings.set_as_basic(path, true)
		ProjectSettings.set_order(path, i)
	_writing_about = false

func _setup_about_watch() -> void:
	if not ProjectSettings.settings_changed.is_connected(_on_project_settings_changed):
		ProjectSettings.settings_changed.connect(_on_project_settings_changed)

func _on_project_settings_changed() -> void:
	if _writing_about:
		return
	for path in ABOUT_SETTING_ORDER:
		if ProjectSettings.get_setting(path, null) != ProjectSettings.property_get_revert(path):
			call_deferred("_write_about_settings")
			return

# Godot's Project Settings dialog builds its section list when it opens, so settings added while it is open (enabling
# the plugin from its Plugins tab) stayed hidden until it was reopened or searched.
# Re-running its filter rebuilds the list, the same as typing in "Filter Settings".
func _project_settings_dialog() -> Window:
	if not is_inside_tree():
		return null
	var base := EditorInterface.get_base_control()
	if base == null:
		return null
	for dialog in base.find_children("*", "ProjectSettingsEditor", true, false):
		return dialog as Window
	return null

func _refresh_project_settings_dialog() -> void:
	var dialog := _project_settings_dialog()
	if dialog:
		for box in dialog.find_children("*", "LineEdit", true, false):
			for connection in box.get_signal_connection_list("text_changed"):
				var target = (connection["callable"] as Callable).get_object()
				if target and target.is_class("SectionedInspector"):
					box.text_changed.emit(box.text)
					break

## Initialize GDLink section in Project Settings
func _setup_project_settings():
	# Create global_variables setting if it doesn't exist
	if not ProjectSettings.has_setting("gdlink/global_variables"):
		ProjectSettings.set_setting("gdlink/global_variables", {})
		ProjectSettings.set_initial_value("gdlink/global_variables", {})
		ProjectSettings.add_property_info({
			"name": "gdlink/global_variables",
			"type": TYPE_DICTIONARY,
			"hint": PROPERTY_HINT_NONE,
			"hint_string": "Global variables for GDLink Logic Bricks"
		})
		ProjectSettings.save()

	# DPI Scale Override Setting (enabled by default - scale=1.0 works at all resolutions)
	# Requires restart: read once at editor _ready(), not polled live.
	if not ProjectSettings.has_setting("gdlink/dpi_scale_override_enabled"):
		ProjectSettings.set_setting("gdlink/dpi_scale_override_enabled", true)
		ProjectSettings.set_initial_value("gdlink/dpi_scale_override_enabled", true)
	# Godot warns that add_property_info() ignores "usage", so keep these
	# registrations warning-free even though the settings are effectively read on restart.
	ProjectSettings.add_property_info({
		"name": "gdlink/dpi_scale_override_enabled",
		"type": TYPE_BOOL,
		"hint": PROPERTY_HINT_NONE,
		"hint_string": "Enable manual DPI scale override (disable auto-detection). Requires editor restart."
	})

	if not ProjectSettings.has_setting("gdlink/dpi_scale_value"):
		ProjectSettings.set_setting("gdlink/dpi_scale_value", 1.0)
		ProjectSettings.set_initial_value("gdlink/dpi_scale_value", 1.0)
		ProjectSettings.save()
	ProjectSettings.add_property_info({
		"name": "gdlink/dpi_scale_value",
		"type": TYPE_FLOAT,
		"hint": PROPERTY_HINT_RANGE,
		"hint_string": "0.5,4.0,0.1,or_greater"
	})

	# Undo history limit — default 10 (configurable in Project Settings > gdlink/editor)
	# Requires restart: read when each UndoRedoManager is instantiated (per-node, on first edit).
	if not ProjectSettings.has_setting("gdlink/editor/undo_history_limit"):
		ProjectSettings.set_setting("gdlink/editor/undo_history_limit", 10)
		ProjectSettings.set_initial_value("gdlink/editor/undo_history_limit", 10)
		ProjectSettings.save()
	ProjectSettings.add_property_info({
		"name": "gdlink/editor/undo_history_limit",
		"type": TYPE_INT,
		"hint": PROPERTY_HINT_RANGE,
		"hint_string": "3,50,1"
	})

	_write_about_settings()

## Set up hooks to maintain Logic Bricks panel visibility
func _setup_panel_visibility_hooks():
	# Use a timer to detect game state changes and restore panel only when needed
	if not logic_bricks_panel:
		return

	# Create a timer that checks game state changes
	# Only restore Logic Bricks when game state changes (start/stop), not constantly
	var timer = Timer.new()
	timer.wait_time = 0.1  # Check frequently to catch state changes quickly
	timer.timeout.connect(_on_panel_visibility_timer_timeout)
	timer.autostart = true
	add_child(timer)

	# Store timer reference for cleanup
	if not has_meta("_panel_visibility_timer"):
		set_meta("_panel_visibility_timer", timer)


func _on_panel_visibility_timer_timeout():
	if has_method("_check_game_state_change"):
		_check_game_state_change()

## Called when main editor screen changes (2D/3D/Script)
func _on_main_screen_changed(_screen_name: String):
	# Don't restore on screen changes - respect user's tab choice
	pass

## Check if game state changed and restore Logic Bricks only on state transitions
func _check_game_state_change():
	if not logic_bricks_panel:
		return

	# Only manage visibility when panel is in the bottom panel
	if logic_bricks_panel.dock.current_dock_position != DockController.DockPosition.BOTTOM_PANEL:
		return

	var editor_interface = get_editor_interface()
	if not editor_interface:
		return

	var is_game_running = editor_interface.is_playing_scene()

	# Only restore Logic Bricks when game state changes:
	# 1. Game just started (was stopped, now running) - override Output switch
	# 2. Game just stopped (was running, now stopped) - restore from Output
	if is_game_running != was_game_running:
		if is_game_running:
			# Game just started - restore Logic Bricks to override Output switch
			call_deferred("_ensure_panel_visible")
			# Also restore after a short delay in case Godot switches later
			var restore_timer = Timer.new()
			restore_timer.wait_time = 0.2
			restore_timer.one_shot = true
			restore_timer.timeout.connect(_ensure_panel_visible)
			restore_timer.autostart = true
			add_child(restore_timer)
		else:
			# Game just stopped - restore Logic Bricks from Output
			call_deferred("_ensure_panel_visible")

		was_game_running = is_game_running

## Update bottom panel button text to show selected object name
func _on_object_selected(_object: Node):
	if bottom_panel_button:
		# Keep static title to prevent width flickering/shifting
		bottom_panel_button.text = "GDLink"

## Ensure Logic Bricks panel is visible when docked in bottom panel
func _ensure_panel_visible():
	if not logic_bricks_panel:
		return

	# Only manage visibility when panel is in the bottom panel
	if logic_bricks_panel.dock.current_dock_position != DockController.DockPosition.BOTTOM_PANEL:
		return

	make_bottom_panel_item_visible(logic_bricks_panel)

## Restore saved dock position from EditorSettings on plugin load
func _restore_dock_position():
	if not logic_bricks_panel:
		return
	var saved_pos = logic_bricks_panel.dock.get_saved_dock_position()
	if saved_pos != DockController.DockPosition.BOTTOM_PANEL:
		logic_bricks_panel.dock._dock_to_position(saved_pos)

## Activate the dock tab containing the given control when possible
func _focus_docked_control(control: Control):
	if not control or not is_instance_valid(control):
		return

	var node: Node = control
	while node and node.get_parent():
		var parent := node.get_parent()
		if parent is TabContainer:
			var tab_index := node.get_index()
			if tab_index >= 0:
				parent.current_tab = tab_index
			return
		node = parent


## Called when editor saves or loses focus - Force save all logic bricks
func _apply_changes():
	_save_external_data()

func _exit_tree():
	if not _editor_initialized:
		return
	_editor_initialized = false
	remove_tool_menu_item(TOOL_MENU_TUTORIALS)
	remove_tool_menu_item(TOOL_MENU_GUIDE)
	# Remove the remote visual-debug bridge before the panel it references is freed.
	if _debugger_plugin:
		remove_debugger_plugin(_debugger_plugin)
		_debugger_plugin = null
	# Clean up visibility timer if it exists
	if has_meta("_panel_visibility_timer"):
		var timer = get_meta("_panel_visibility_timer")
		if is_instance_valid(timer):
			timer.queue_free()
		remove_meta("_panel_visibility_timer")

	# Remove only the autoload singleton this plugin instance added.
	if _added_gdlink_globals_autoload:
		remove_autoload_singleton("GDLinkGlobals")
		_added_gdlink_globals_autoload = false

	# Remove the panels when plugin is disabled
	if logic_bricks_panel:
		match logic_bricks_panel.dock.current_dock_position:
			DockController.DockPosition.BOTTOM_PANEL:
				remove_control_from_bottom_panel(logic_bricks_panel)
			DockController.DockPosition.FLOATING:
				if logic_bricks_panel.dock.floating_window and is_instance_valid(logic_bricks_panel.dock.floating_window):
					logic_bricks_panel.dock.floating_window.remove_child(logic_bricks_panel)
					logic_bricks_panel.dock.floating_window.queue_free()
			_:  # Side docks
				remove_control_from_docks(logic_bricks_panel)
		logic_bricks_panel.queue_free()
		logic_bricks_panel = null

	if globals_panel:
		remove_control_from_docks(globals_panel)
		globals_panel.queue_free()
		globals_panel = null


func _run_startup_self_test(version: String) -> void:
	var confirmations: Array = []
	var issues: Array = []
	confirmations.append("Addon version " + version)

	_check_required_binaries(confirmations, issues)
	_log_self_test_results(confirmations, issues, version)


func _check_required_binaries(confirmations: Array, issues: Array) -> void:
	var cfg := ConfigFile.new()
	var err := cfg.load("res://addons/gdlink/gdlink.gdextension")
	if err != OK:
		issues.append("Unable to load res://addons/gdlink/gdlink.gdextension (error " + str(err) + ").")
		return

	var required_key := _release_library_key()
	if required_key.is_empty():
		confirmations.append("Self-test platform '" + OS.get_name() + "' has no mandatory binaries to verify.")
	else:
		var rel_path := cfg.get_value("libraries", required_key, "")
		_verify_binary_presence(rel_path, required_key, confirmations, issues)


func _release_library_key() -> String:
	var os_name := OS.get_name().to_lower()
	match os_name:
		"windows":
			return "windows.release.x86_64"
		"linux":
			return "linux.release.x86_64"
		"macos":
			return "macos.release"
		_:
			return ""

func _verify_binary_presence(rel_path: String, label: String, confirmations: Array, issues: Array) -> void:
	if rel_path.is_empty():
		issues.append("gdlink.gdextension entry '" + label + "' is missing or blank.")
		return
	if FileAccess.file_exists(rel_path):
		confirmations.append(rel_path + " present (" + label + ").")
		return
	var abs_path := ProjectSettings.globalize_path(rel_path)
	if FileAccess.file_exists(abs_path):
		confirmations.append(abs_path + " present (" + label + ").")
	else:
		issues.append("Release library missing: " + rel_path + " (" + label + ("). The editor works without it, but games "
				+ "exported on this platform need it (build with target=template_release)."))


func _log_self_test_results(_confirmations: Array, issues: Array, _version: String) -> void:
	if issues.is_empty():
		return
	else:
		var issue_lines := PackedStringArray(issues)
		var message := "GDLink self-test detected " + str(issues.size()) + " issue(s):\n - " + "\n - ".join(issue_lines)
		push_warning(message)
