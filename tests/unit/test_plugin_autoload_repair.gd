extends "res://addons/gut/test.gd"
## Updating GDLink (replacing addons/gdlink) gives global_variables_manager.gd a new uid; a GDLinkGlobals autoload stored
## as the old uid:// pointed at nothing and global variables were silently off. The plugin repairs such an entry.

const Plugin = preload("res://addons/gdlink/plugin.gd")


func test_entries_that_resolve_are_kept():
	assert_true(Plugin._autoload_target_exists("*" + Plugin.GLOBALS_AUTOLOAD_PATH), "the res:// path")
	var uid := ResourceUID.id_to_text(ResourceLoader.get_resource_uid(Plugin.GLOBALS_AUTOLOAD_PATH))
	if uid.begins_with("uid://") and uid != "uid://<invalid>":
		assert_true(Plugin._autoload_target_exists("*" + uid), "the script's current uid")


func test_entries_that_resolve_to_nothing_are_repaired():
	assert_false(Plugin._autoload_target_exists("*uid://ittfwasuel5"), "an unknown uid (after an update)")
	assert_false(Plugin._autoload_target_exists("*res://addons/gdlink/editor/NoSuchManager.gd"), "a missing file")
	assert_false(Plugin._autoload_target_exists(""), "an empty entry")
