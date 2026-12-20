@tool
extends RefCounted
const EditorClipboard = preload("res://addons/gdlink/editor/clipboard/editor_clipboard.gd")

## Preset library: reusable brick layouts stored as .json files.
##
## A preset file is the same signed clipboard envelope that Ctrl+C puts on the system
## clipboard (see EditorClipboard), written to disk with a small top-level "preset" block
## (display name, GDLink version). Because it IS the clipboard format:
##   - anything that can be copied (bricks, or whole states via their frame) can be a preset
##   - inserting a preset is a paste into the active edit state, with fresh brick ids
##   - a preset .json can be pasted with Ctrl+V after copying its text, and vice versa
##
## A folder holds .json files directly, plus optionally one level of subfolders to organise
## them; a subfolder's name is the group label in the menu.
##   BUILTIN_DIR   ships with the addon and is where presets are saved out of the box.
##                 An addon upgrade replaces it, so keep your own presets in a custom folder.
##   custom folder any folder the user points GDLink at (Presets > Set custom presets
##                 folder...). Saved presets go there once it is set, and it is never touched
##                 by an upgrade. Stored in the editor settings, so it follows the user
##                 across projects.
## Files that are not .json, do not parse, fail the clipboard integrity check, or need a
## newer GDLink (preset.gdlink_min_version) are skipped with one console line each so a
## bad file can never break the menu.

const BUILTIN_DIR := "res://addons/gdlink/presets"
const PRESET_EXTENSION := ".json"
const PRESET_TYPE := "gdlink_preset"
const PRESET_FORMAT_VERSION := 1
const MAX_NAME_LENGTH := 64


## All valid presets, built-in first then custom, each sorted by subfolder then name.
## Entry: {path, file, name, source: "builtin"|"custom", subfolder, payload, brick_count, gdlink_version}
static func scan(builtin_dir: String = BUILTIN_DIR, custom_dir: String = "", gdlink_version: String = "") -> Array:
	var entries: Array = []
	entries.append_array(_scan_dir(builtin_dir, "builtin", gdlink_version))
	if not custom_dir.strip_edges().is_empty():
		entries.append_array(_scan_dir(custom_dir, "custom", gdlink_version))
	return entries


static func _scan_dir(dir_path: String, source: String, gdlink_version: String = "") -> Array:
	var entries: Array = []
	if not DirAccess.dir_exists_absolute(dir_path):
		return entries
	var dir := DirAccess.open(dir_path)
	if dir == null:
		return entries
	var folders: Array = [["", dir_path]]
	var subdirs: PackedStringArray = dir.get_directories()
	subdirs.sort()
	for sub in subdirs:
		if not sub.begins_with("."):
			folders.append([sub, dir_path.path_join(sub)])
	for folder in folders:
		var subfolder: String = folder[0]
		var folder_dir := DirAccess.open(folder[1])
		if folder_dir == null:
			continue
		var files: PackedStringArray = folder_dir.get_files()
		files.sort()
		for file in files:
			if file.begins_with("."):
				continue
			if not file.to_lower().ends_with(PRESET_EXTENSION):
				continue  # .import, .txt, .md, stray files: ignored silently
			var path: String = folder[1].path_join(file)
			var loaded := load_preset(path, gdlink_version)
			if not bool(loaded.get("ok", false)):
				push_warning("[GDLink Presets] Skipping %s: %s" % [path, str(loaded.get("reason", "invalid"))])
				continue
			var entry: Dictionary = loaded.get("entry", {})
			entry["source"] = source
			entry["subfolder"] = subfolder
			entries.append(entry)
	entries.sort_custom(func(a, b):
		var sa := str(a.get("subfolder", "")); var sb := str(b.get("subfolder", ""))
		if sa != sb:
			if sa.is_empty() or sb.is_empty():
				return sa.is_empty()  # top-level files first
			return sa.naturalnocasecmp_to(sb) < 0
		return str(a.get("name", "")).naturalnocasecmp_to(str(b.get("name", ""))) < 0)
	return entries


## Dotted numeric compare ("1.1.7.8" >= "1.1.8" is false). Empty required = no gate.
static func version_at_least(current: String, required: String) -> bool:
	if required.strip_edges().is_empty():
		return true
	if current.strip_edges().is_empty():
		return false
	var a := current.split(".")
	var b := required.split(".")
	for i in max(a.size(), b.size()):
		var x := int(a[i]) if i < a.size() else 0
		var y := int(b[i]) if i < b.size() else 0
		if x != y:
			return x > y
	return true


## Read and verify one preset file. Returns {ok, entry} or {ok:false, reason}.
## gdlink_version (the running addon) gates preset.gdlink_min_version when both are set.
static func load_preset(path: String, gdlink_version: String = "") -> Dictionary:
	if not FileAccess.file_exists(path):
		return {"ok": false, "reason": "file not found"}
	var f := FileAccess.open(path, FileAccess.READ)
	if f == null:
		return {"ok": false, "reason": "cannot open (%s)" % error_string(FileAccess.get_open_error())}
	var text := f.get_as_text()
	f.close()
	var verified := EditorClipboard._extract_verified_clipboard_payload(text)
	if not bool(verified.get("ok", false)):
		return {"ok": false, "reason": str(verified.get("reason", "not a GDLink preset"))}
	var payload: Dictionary = verified.get("payload", {})
	var bricks: Array = payload.get("bricks", [])
	if bricks.is_empty():
		return {"ok": false, "reason": "preset has no bricks"}

	# The "preset" block is optional metadata; a bare clipboard envelope is a valid preset
	# named after its file, so users can save Ctrl+C output straight to disk.
	var meta: Dictionary = {}
	var json := JSON.new()
	if json.parse(text) == OK and json.get_data() is Dictionary:
		var raw_meta = json.get_data().get("preset", {})
		if raw_meta is Dictionary:
			meta = raw_meta
	var name := str(meta.get("name", "")).strip_edges().left(MAX_NAME_LENGTH)
	if name.is_empty():
		name = path.get_file().get_basename().replace("_", " ").replace("-", " ")
	var min_version := str(meta.get("gdlink_min_version", "")).strip_edges()
	if not gdlink_version.is_empty() and not version_at_least(gdlink_version, min_version):
		return {"ok": false, "reason": "needs GDLink %s or newer (running %s)" % [min_version, gdlink_version]}
	return {"ok": true, "entry": {
		"path": path,
		"file": path.get_file(),
		"name": name,
		"payload": payload,
		"brick_count": bricks.size(),
		"gdlink_version": str(meta.get("gdlink_version", "")),
	}}


## Serialize a clipboard payload (the dict Ctrl+C builds) as a preset file. The graph
## itself stays in the clipboard envelope (payload + integrity); only metadata is added.
static func make_preset_text(clipboard_payload: Dictionary, name: String, gdlink_version: String) -> String:
	var envelope := EditorClipboard._wrap_clipboard_payload(clipboard_payload)
	envelope["type"] = PRESET_TYPE
	envelope["format_version"] = PRESET_FORMAT_VERSION
	envelope["preset"] = {
		"name": name.strip_edges().left(MAX_NAME_LENGTH),
		"gdlink_version": gdlink_version,
		"gdlink_min_version": "",
		"created": Time.get_datetime_string_from_system(true, true),
	}
	return JSON.stringify(envelope, "\t")


## File-safe basename: letters, digits, underscores; never empty.
static func slugify(name: String) -> String:
	var out := ""
	var last_us := true
	for ch in name.strip_edges().to_lower():
		var code := ch.unicode_at(0)
		var alnum := (code >= 97 and code <= 122) or (code >= 48 and code <= 57)
		if alnum:
			out += ch
			last_us = false
		elif not last_us:
			out += "_"
			last_us = true
	out = out.trim_suffix("_")
	return out if not out.is_empty() else "preset"


## Write a preset into dir_path (created if missing). Never overwrites: a clash gets a
## numeric suffix. Returns {ok, path} or {ok:false, reason}.
static func save_preset(dir_path: String, name: String, text: String) -> Dictionary:
	if name.strip_edges().is_empty():
		return {"ok": false, "reason": "Preset name is empty"}
	var mk := DirAccess.make_dir_recursive_absolute(dir_path)
	if mk != OK and not DirAccess.dir_exists_absolute(dir_path):
		return {"ok": false, "reason": "Cannot create %s (%s)" % [dir_path, error_string(mk)]}
	var base := slugify(name)
	var path := dir_path.path_join(base + PRESET_EXTENSION)
	var n := 2
	while FileAccess.file_exists(path):
		path = dir_path.path_join("%s_%d%s" % [base, n, PRESET_EXTENSION])
		n += 1
	var f := FileAccess.open(path, FileAccess.WRITE)
	if f == null:
		return {"ok": false, "reason": "Cannot write %s (%s)" % [path, error_string(FileAccess.get_open_error())]}
	f.store_string(text)
	f.close()
	return {"ok": true, "path": path}
