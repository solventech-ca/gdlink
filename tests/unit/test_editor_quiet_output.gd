extends "res://addons/gut/test.gd"
## The editor does not write to Godot's Output panel on ordinary clicks (2.0 public readiness review).
## Routine actions (hide, unhide, copy bricks) give no message; actions a user wants confirmed (copied executor ID,
## cleared all bricks, preset saved) show an editor toast through UIComponents.notice(). The only Output lines left
## are the version line and the autoload repair notice when the plugin starts.

const EDITOR_DIR := "res://addons/gdlink/editor"
const ALLOWED := {
	"res://addons/gdlink/plugin.gd": ["GDLink v%s", "[GDLink] Repaired the GDLinkGlobals autoload"],
}


func _print_lines(path: String) -> Array:
	var out: Array = []
	var text := FileAccess.get_file_as_string(path)
	var lines := text.split("\n")
	var re := RegEx.create_from_string("^\\s*print(_rich)?\\(")
	for i in lines.size():
		if re.search(lines[i]) != null:
			out.append("%s:%d %s" % [path, i + 1, lines[i].strip_edges()])
	return out


func _editor_scripts(dir: String, out: Array) -> void:
	for sub in DirAccess.get_directories_at(dir):
		_editor_scripts(dir.path_join(sub), out)
	for file_name in DirAccess.get_files_at(dir):
		if file_name.ends_with(".gd"):
			out.append(dir.path_join(file_name))


func test_editor_scripts_do_not_print():
	var scripts: Array = []
	_editor_scripts(EDITOR_DIR, scripts)
	# Every editor script, in every subfolder (52 at 2.0); a scan of the top folder alone would check only 12.
	assert_gte(scripts.size(), 50, "the scan reaches the editor subfolders")
	var found: Array = []
	for path in scripts:
		found.append_array(_print_lines(path))
	assert_eq(found, [], "editor scripts print to the Output panel: %s" % str(found))


func test_plugin_prints_only_startup_lines():
	for path in ALLOWED:
		for line in _print_lines(path):
			var allowed := false
			for fragment in ALLOWED[path]:
				if fragment in line:
					allowed = true
			assert_true(allowed, "unexpected Output line in plugin: %s" % line)


func test_notice_is_safe_outside_the_editor():
	# Headless test runs have no editor toaster; notice() must not error there.
	var ui = load("res://addons/gdlink/editor/ui_components.gd")
	assert_true(ui.has_method("notice") or "notice" in ui.new(), "UIComponents has notice()")
	assert_false(Engine.is_editor_hint(), "the unit run is not the editor")
	ui.notice("GDLink test notice")
	assert_eq(get_errors().size(), 0, "notice() outside the editor raises no error")
