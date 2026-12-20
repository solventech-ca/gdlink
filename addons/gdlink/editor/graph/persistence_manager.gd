@tool
extends RefCounted

## PersistenceManager - saves and loads a node's logic (scene metadata "logic_bricks_data").
## The stored value is a graph 2.0 dictionary (GDLinkGraph); the editor works on records (bricks, connections and
## state settings), and read_graph / write_graph convert between the two.
##
## Save safety:
## - State hash: CRC32 fingerprint of the in-memory graph, compared before and after a save
## - Race guard: validate_before_save() refuses to write an empty graph over existing logic
## - Integrity: verify_save_integrity() confirms the metadata matches what was written

const META_KEY: String = "logic_bricks_data"

var editor_plugin: EditorPlugin = null
static var _native_validator = null

static func _get_native_validator():
	if _native_validator != null:
		return _native_validator
	if ClassDB.class_exists("GDLinkPersistenceValidator"):
		_native_validator = ClassDB.instantiate("GDLinkPersistenceValidator")
	return _native_validator

# State Hash — Deterministic CRC32 fingerprint of the brick graph

## Generate a deterministic hash from the serialized brick graph.
## Used to detect whether in-memory state matches persisted metadata.
## Returns 0 for empty graphs.
static func compute_state_hash(bricks: Array, connections: Array) -> int:
	return int(_get_native_validator().compute_state_hash(bricks, connections))

# Pre-Save Validation — Race Condition Guard

# Graph storage (GDLink 2.0): scenes store graph 2.0; the editor works on records
# The stored form is the native graph 2.0 dictionary (registry ids, only changed values, editor layout apart). In
# memory the editor keeps the records it always used: {"bricks", "connections", "state_view_mode", "state_names",
# "state_colors", "active_state_color", ...}. read_graph() / write_graph() convert at the edge.

const _STATE_KEYS := ["state_view_mode", "state_names", "state_colors", "active_state_color"]

## The node's stored logic as editor records ({} when it has none or it cannot be read).
static func read_graph(node: Object) -> Dictionary:
	if not node or not node.has_meta(META_KEY):
		return {}
	var raw = node.get_meta(META_KEY)
	if not raw is Dictionary:
		return {}
	return records_from_stored(raw, str(node.name))

static func records_from_stored(raw: Dictionary, owner_name: String = "") -> Dictionary:
	if str(raw.get("format", "")) != "gdlink.graph":
		push_error("GDLink: the logic on '%s' is not in the GDLink 2.0 format; it will not load." % owner_name)
		return {}
	var loaded: Dictionary = GDLinkGraph.load(raw, {})
	if loaded.status == "reject":
		push_error("GDLink: the logic on '%s' could not be loaded: %s" % [owner_name, loaded.diagnostics])
		return {}
	var records: Dictionary = GDLinkGraph.to_records(loaded.graph)
	var data: Dictionary = {"bricks": records.bricks, "connections": records.connections}
	var states: Dictionary = records.get("states", {})
	for key in states:
		data[key] = states[key]
	return data

## Editor records -> the graph 2.0 dictionary to store (values normalised, defaults left out).
static func stored_from_records(data: Dictionary) -> Dictionary:
	var states := {}
	for key in data:
		if not key in ["bricks", "connections", "version"]:
			states[key] = data[key]
	var built: Dictionary = GDLinkGraph.from_records(data.get("bricks", []), data.get("connections", []), states)
	var loaded: Dictionary = GDLinkGraph.load(built.graph, {})
	return GDLinkGraph.compact(loaded.graph)

## Store editor records on the node as graph 2.0. Returns true when the stored value changed (set_meta marks
## the scene dirty, so it is only called on a real change).
static func write_graph(node: Object, data: Dictionary) -> bool:
	if not node:
		return false
	var existing = node.get_meta(META_KEY) if node.has_meta(META_KEY) else null  # get_meta(key, null) errors when absent
	var stored := keep_unloaded_bricks(existing, stored_from_records(data))
	if existing is Dictionary and var_to_str(existing) == var_to_str(stored):
		return false
	node.set_meta(META_KEY, stored)
	return true

## The editor only shows the bricks this build can load. Bricks it skipped (a type this build does not have, such as
## an internal-only brick opened in the public build, or one that cannot run on this host) are carried over from the
## node's stored graph with their connections, so editing and saving never deletes them. Returns p_stored with them.
static func keep_unloaded_bricks(existing, stored: Dictionary) -> Dictionary:
	if not existing is Dictionary or str(existing.get("format", "")) != "gdlink.graph":
		return stored
	var existing_bricks = existing.get("bricks", [])
	if not existing_bricks is Array or existing_bricks.is_empty():
		return stored
	var loaded: Dictionary = GDLinkGraph.load(existing, {})
	if loaded.status != "partial":
		return stored
	var loaded_ids := {}
	for b in loaded.graph.get("bricks", []):
		loaded_ids[str(b.get("id", ""))] = true
	var stored_ids := {}
	for b in stored.get("bricks", []):
		stored_ids[str(b.get("id", ""))] = true
	var kept: Array = []
	var kept_ids := {}
	for b in existing_bricks:
		if not b is Dictionary:
			continue
		var id := str(b.get("id", ""))
		if id.is_empty() or loaded_ids.has(id) or kept_ids.has(id):
			continue  # loaded (the editor owns it now), or broken beyond keeping (no id, duplicate)
		if stored_ids.has(id):
			push_warning("GDLink: a brick that this build cannot load ('%s') was replaced by a new brick with the same id" % id)
			continue
		kept.append(b.duplicate(true))
		kept_ids[id] = true
	if kept.is_empty():
		return stored
	var out := stored.duplicate(true)
	var bricks: Array = out.get("bricks", [])
	bricks.append_array(kept)
	out["bricks"] = bricks
	var connections: Array = out.get("connections", [])
	var existing_connections = existing.get("connections", [])
	if existing_connections is Array:
		for e in existing_connections:
			if not e is Dictionary:
				continue
			var from_id := str(e.get("from", ""))
			var to_id := str(e.get("to", ""))
			if not (kept_ids.has(from_id) or kept_ids.has(to_id)):
				continue
			if (kept_ids.has(from_id) or stored_ids.has(from_id)) and (kept_ids.has(to_id) or stored_ids.has(to_id)):
				connections.append(e.duplicate(true))
	out["connections"] = connections
	return out

## Bricks in the node's stored graph that this build cannot load (a type it does not have, such as an internal-only
## brick opened in the public build): [{"id", "type"}]. The editor does not show them; keep_unloaded_bricks keeps them
## and their connections when the graph is saved.
static func unloaded_bricks(node: Object) -> Array:
	if not node or not node.has_meta(META_KEY):
		return []
	var raw = node.get_meta(META_KEY)
	if not raw is Dictionary or str(raw.get("format", "")) != "gdlink.graph":
		return []
	var loaded: Dictionary = GDLinkGraph.load(raw, {})
	if loaded.status != "partial":
		return []
	var loaded_ids := {}
	for b in loaded.graph.get("bricks", []):
		loaded_ids[str(b.get("id", ""))] = true
	var out := []
	var raw_bricks = raw.get("bricks", [])
	if raw_bricks is Array:
		for b in raw_bricks:
			if b is Dictionary and not str(b.get("id", "")).is_empty() and not loaded_ids.has(str(b.get("id", ""))):
				out.append({"id": str(b.get("id", "")), "type": str(b.get("type", ""))})
	return out

## Validate that a save operation is safe. Returns {ok: bool, reason: String}.
## Catches: empty-over-existing race, null targets, stale connections.
func validate_before_save(target_node: Node, bricks: Array, connections: Array) -> Dictionary:
	if not target_node:
		return {"ok": false, "reason": "Target node is null"}
	if not is_instance_valid(target_node):
		return {"ok": false, "reason": "Target node is no longer valid"}

	# RACE GUARD: Prevent saving empty graph over existing data
	var existing_data: Dictionary = target_node.get_meta(META_KEY, {})
	var existing_brick_count: int = existing_data.get("bricks", []).size()

	if bricks.is_empty() and existing_brick_count > 0:
		return {
			"ok": false,
			"reason": "Race condition: attempted to save 0 bricks over %d existing bricks on '%s'" % [
				existing_brick_count, target_node.name
			]
		}

	var sanitized: Dictionary = _sanitize_connections(bricks, connections)
	var stale_count: int = int(sanitized.get("stale_stripped", 0))
	var invalid_count: int = int(sanitized.get("invalid_stripped", 0))
	var clean_connections: Array = sanitized.get("clean_connections", [])

	if stale_count > 0:
		push_warning("PersistenceManager: Stripped %d stale connections from save data on '%s'" % [
			stale_count, target_node.name
		])
	if invalid_count > 0:
		push_warning("PersistenceManager: Stripped %d invalid category connections from save data on '%s'" % [
			invalid_count, target_node.name
		])

	return {
		"ok": true,
		"reason": "",
		"clean_connections": clean_connections,
		"stale_stripped": stale_count,
		"invalid_stripped": invalid_count
	}

static func _sanitize_connections(bricks: Array, connections: Array) -> Dictionary:
	return _get_native_validator().sanitize_connections(bricks, connections)

## Save brick data to node metadata. False when nothing was saved (no node, or the pre-save guard aborted).
func save_bricks(target_node: Node, bricks: Array, connections: Array, state_view_mode: String = "in_place",
		state_names: Dictionary = {}, active_state_color: String = "#FF4C4C", state_colors: Dictionary = {}) -> bool:
	if not target_node:
		return false

	# PRE-SAVE VALIDATION
	var validation: Dictionary = validate_before_save(target_node, bricks, connections)
	if not validation.ok:
		# The race guard refusing a save is expected (e.g. undoing a paste into an empty host), so it stays silent.
		return false

	# Use cleaned connections (stale ones stripped)
	var safe_connections: Array = validation.get("clean_connections", connections)

	var data: Dictionary = {
		"bricks": bricks,
		"connections": safe_connections,
		"state_view_mode": state_view_mode,
		"state_names": state_names,
		"state_colors": state_colors,
		"active_state_color": active_state_color,
	}

	# Only mark scene as unsaved if data actually changed
	# Stored as graph 2.0; write_graph only touches the node (and dirties the scene) when the stored value changed.
	var data_changed: bool = write_graph(target_node, data)
	if data_changed:
		# POST-SAVE INTEGRITY CHECK
		var integrity: Dictionary = verify_save_integrity(target_node, bricks.size(), safe_connections.size())
		if not integrity.ok:
			push_error("GDLink: the saved graph on '%s' failed its integrity check: %s" % [
				target_node.name, integrity.reason
			])

		# Mark scene as modified
		if Engine.is_editor_hint() and editor_plugin:
			var editor_interface: EditorInterface = editor_plugin.get_editor_interface()
			if editor_interface:
				editor_interface.mark_scene_as_unsaved()
	return true

# Post-Save Integrity — Verify metadata was written correctly

## Read back saved metadata and verify it matches what was written.
func verify_save_integrity(target_node: Node, expected_bricks: int, expected_connections: int) -> Dictionary:
	if not target_node or not target_node.has_meta(META_KEY):
		return {"ok": false, "reason": "Metadata key not found after save"}

	var saved: Dictionary = read_graph(target_node)
	var saved_bricks: int = saved.get("bricks", []).size()
	var saved_conns: int = saved.get("connections", []).size()

	if saved_bricks != expected_bricks:
		return {"ok": false, "reason": "Brick count mismatch: expected %d, got %d" % [expected_bricks, saved_bricks]}
	if saved_conns != expected_connections:
		return {"ok": false, "reason": "Connection count mismatch: expected %d, got %d" % [expected_connections, saved_conns]}

	return {"ok": true, "reason": ""}


## Load brick data from node metadata
func load_bricks(target_node: Node) -> Dictionary:
	if not target_node or not target_node.has_meta(META_KEY):
		return {"bricks": [], "connections": []}

	var data = read_graph(target_node)
	if not data.is_empty():
		return data

	return {"bricks": [], "connections": []}

## Clear all brick data from node
func clear_bricks(target_node: Node):
	if not target_node:
		return

	if target_node.has_meta(META_KEY):
		target_node.remove_meta(META_KEY)


## Import brick data from JSON
func import_bricks(target_node: Node, json_string: String) -> bool:
	var json = JSON.new()
	var error = json.parse(json_string)

	if error != OK:
		push_error("Failed to parse JSON: " + json.get_error_message())
		return false

	var data = json.data
	if not data is Dictionary:
		push_error("Invalid JSON format")
		return false
	# Imported data may be a stored graph or editor records.
	var records: Dictionary = records_from_stored(data,
			str(target_node.name)) if (data.has("format") or data.has("version")) else data
	if records.is_empty():
		return false
	write_graph(target_node, records)
	return true
