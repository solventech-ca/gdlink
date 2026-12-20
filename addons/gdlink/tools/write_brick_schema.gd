extends SceneTree
## Writes brick_schema.json for builders (GDLink 2.0 schema format) from the GDLink addon installed in this project.
##   godot --headless --path <project> -s res://addons/gdlink/tools/write_brick_schema.gd -- <output.json>
## Refuses to write when the registry reports errors. Writes a temporary file next to the output, reads it back,
## checks it byte for byte, then replaces the output, so a known-good dump is never left half written.

func _fail(message: String) -> void:
	printerr("brick_schema: ", message)
	quit(1)

func _init() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() != 1:
		_fail("usage: -- <output.json>")
		return
	if not ClassDB.class_exists("GDLinkBrickRegistry"):
		_fail("the GDLink native library is not loaded in this project")
		return
	var result: Dictionary = GDLinkBrickRegistry.export_schema_json()
	if not result.ok:
		for e in result.errors:
			printerr("brick_schema: ", e)
		_fail("registry errors; nothing written")
		return
	var out_path := (ProjectSettings.globalize_path(args[0])
			if args[0].begins_with("res://") or args[0].begins_with("user://") else args[0])
	var tmp_path := out_path + ".tmp"
	var f := FileAccess.open(tmp_path, FileAccess.WRITE)
	if f == null:
		_fail("cannot write %s" % tmp_path)
		return
	f.store_string(result.json)
	f.close()
	if FileAccess.get_file_as_string(tmp_path) != result.json:
		DirAccess.remove_absolute(tmp_path)
		_fail("read-back mismatch; nothing replaced")
		return
	if FileAccess.file_exists(out_path):
		DirAccess.remove_absolute(out_path)
	var err := DirAccess.rename_absolute(tmp_path, out_path)
	if err != OK:
		_fail("cannot replace %s (error %d)" % [out_path, err])
		return
	print("brick_schema: wrote %s (sha256 %s)" % [out_path, result.schema_sha256])
	quit(0)
