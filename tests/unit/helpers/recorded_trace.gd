extends RefCounted
# Expected per-tick results stored as text fixtures (tests/fixtures/recorded/<group>/<label>.txt, var_to_str).
# The motion fixtures were recorded on 2026-12-15 from the GDScript reference resolvers that GDLink 2.0 replaced;
# native output had been proven equal to them tick for tick, so they pin today's behaviour. A test that needs new
# expectations after a deliberate behaviour change re-records with GDLINK_RECORD_TRACE=1 (see save()) and the
# fixture diff is reviewed like code.

const ROOT := "res://tests/fixtures/recorded"

## "2D node local diagonal, then stop" -> 2d_node_local_diagonal_then_stop.txt
static func path(group: String, label: String) -> String:
	var file := RegEx.create_from_string("[^a-z0-9]+").sub(label.to_lower(), "_", true).strip_edges().trim_prefix("_")
	return "%s/%s/%s.txt" % [ROOT, group, file.trim_suffix("_")]

static func load_trace(group: String, label: String) -> Array:
	var p := path(group, label)
	if not FileAccess.file_exists(p):
		push_error("recorded trace missing: " + p)
		return []
	var data = str_to_var(FileAccess.get_file_as_string(p))
	return data if data is Array else []

## Writes the trace only when GDLINK_RECORD_TRACE is set; returns true when it wrote.
static func save(group: String, label: String, trace: Array) -> bool:
	if OS.get_environment("GDLINK_RECORD_TRACE").is_empty():
		return false
	var p := path(group, label)
	DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(p.get_base_dir()))
	var f := FileAccess.open(p, FileAccess.WRITE)
	f.store_string(var_to_str(trace) + "\n")
	f.close()
	return true
