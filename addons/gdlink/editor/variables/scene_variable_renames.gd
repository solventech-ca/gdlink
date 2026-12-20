@tool
extends RefCounted

## Saved variable references in scene metadata. The command owns the live graph and picker refresh.
const PersistenceManager = preload("res://addons/gdlink/editor/graph/persistence_manager.gd")

func rename_metadata(target_node: Node, scope: String, old_name: String,
		new_name: String) -> int:
	if not target_node or not is_instance_valid(target_node) or not target_node.has_meta("logic_bricks_data"):
		return 0
	if old_name.strip_edges() == "" or new_name.strip_edges() == "" or old_name == new_name:
		return 0
	var data: Dictionary = PersistenceManager.read_graph(target_node)
	var bricks: Array = data.get("bricks", [])
	var records := []
	for brick_data in bricks:
		if brick_data is Dictionary:
			records.append({"category": str(brick_data.get("category", "")),
				"brick_type": str(brick_data.get("brick_type", "")),
				"properties": brick_data.get("properties", {})})
		else:
			records.append({})
	var result: Dictionary = GDLinkEditorGraph.rename_variable_references(records, scope, old_name, new_name)
	for change in result.changed:
		bricks[int(change.index)]["properties"] = change.properties
	if int(result.count) > 0:
		data["bricks"] = bricks
		PersistenceManager.write_graph(target_node, data)
	return int(result.count)

## The active graph is updated separately from its saved metadata.
func rename_in_tree(root: Node, old_name: String, new_name: String, skip: Node = null) -> int:
	if not root or old_name.strip_edges() == "" or new_name.strip_edges() == "" or old_name == new_name:
		return 0
	var updated_bricks := 0
	var nodes_to_visit: Array = [root]
	var safety := 0

	while nodes_to_visit.size() > 0 and safety < 5000:
		safety += 1
		var node: Node = nodes_to_visit.pop_front()
		if node != skip:
			updated_bricks += rename_metadata(node, "Global", old_name, new_name)
		for child in node.get_children():
			nodes_to_visit.append(child)

	return updated_bricks

func _collect_scene_paths_recursive(dir_path: String, scene_paths: Array) -> void:
	var dir := DirAccess.open(dir_path)
	if dir == null:
		return

	dir.list_dir_begin()
	var entry := dir.get_next()
	while entry != "":
		if entry == "." or entry == "..":
			entry = dir.get_next()
			continue

		var child_path := dir_path.path_join(entry)
		if dir.current_is_dir():
			_collect_scene_paths_recursive(child_path, scene_paths)
		elif entry.get_extension().to_lower() == "tscn":
			scene_paths.append(child_path)
		entry = dir.get_next()
	dir.list_dir_end()

func rewrite_scene_file(scene_path: String, old_name: String, new_name: String) -> int:
	if scene_path.strip_edges() == "":
		return 0

	var scene_res = ResourceLoader.load(scene_path)
	var packed_scene := scene_res as PackedScene
	if packed_scene == null:
		return 0

	var root: Node = packed_scene.instantiate()
	if root == null:
		return 0

	var updated_bricks := rename_in_tree(root, old_name, new_name)
	if updated_bricks > 0:
		var packed := PackedScene.new()
		var pack_result := packed.pack(root)
		if pack_result != OK:
			push_warning("Failed to repack scene after global variable rename: %s (error %d)" % [scene_path, pack_result])
			root.free()
			return 0

		var save_result := ResourceSaver.save(packed, scene_path)
		if save_result != OK:
			push_warning("Failed to save scene after global variable rename: %s (error %d)" % [scene_path, save_result])
			root.free()
			return 0

	root.free()
	return updated_bricks

func rename_in_project(current_scene_path: String, old_name: String, new_name: String) -> Dictionary:
	if old_name.strip_edges() == "" or new_name.strip_edges() == "" or old_name == new_name:
		return {"scenes": 0, "bricks": 0}

	var scene_paths: Array = []
	_collect_scene_paths_recursive("res://", scene_paths)

	var updated_scene_count := 0
	var updated_brick_count := 0
	for scene_path in scene_paths:
		if str(scene_path) == current_scene_path:
			continue
		var scene_brick_updates := rewrite_scene_file(str(scene_path), old_name, new_name)
		if scene_brick_updates > 0:
			updated_scene_count += 1
			updated_brick_count += scene_brick_updates

	return {"scenes": updated_scene_count, "bricks": updated_brick_count}
