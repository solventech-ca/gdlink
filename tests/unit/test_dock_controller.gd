@tool
extends GutTest

## GDLink 2.0 step 6c-4: DockController (panel placement split out of logic_bricks_editor.gd). Headless has no
## EditorPlugin, so this checks the wiring and the no-plugin paths; real docking / floating is a GUI check (6e).

const LogicBricksEditor = preload("res://addons/gdlink/editor/logic_bricks_editor.gd")
const DockController = preload("res://addons/gdlink/editor/dock_controller.gd")

func test_editor_owns_a_dock_controller_for_its_panel():
	var editor = LogicBricksEditor.new()
	add_child_autofree(editor)
	await get_tree().process_frame
	assert_true(editor.dock is DockController, "the editor owns a DockController")
	assert_eq(editor.dock.panel, editor, "it moves the editor panel")
	assert_eq(editor.dock.current_dock_position, DockController.DockPosition.BOTTOM_PANEL, "starts in the bottom panel")
	assert_null(editor.dock.floating_window, "no floating window yet")

func test_plugin_script_uses_the_controller():
	var plugin_script: GDScript = load("res://addons/gdlink/plugin.gd")
	assert_not_null(plugin_script, "plugin.gd compiles")
	var src := FileAccess.get_file_as_string("res://addons/gdlink/plugin.gd")
	assert_true(src.contains("logic_bricks_panel.dock.current_dock_position"), "plugin reads the dock position from the controller")
	assert_false(src.contains("logic_bricks_panel.DockPosition"), "no enum lookups left on the panel")
