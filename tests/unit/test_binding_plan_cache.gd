extends GutTest

## Variable bindings are resolved from a plan kept per brick until its saved properties change (2026-12-13, tick
## performance). The values still come from the variables on every run, and an edit to the binding itself (another
## variable name, binding off) takes effect on the next run.

func _graph(sprite_props: Dictionary) -> Dictionary:
	var b := func(id, type, props := {}): return {"id": id, "type": type, "enabled": true, "state_mask": 1, "props": props}
	return {"format": "gdlink.graph", "version": 2,
		"bricks": [b.call("on", "always"), b.call("g", "and"), b.call("face", "sprite", sprite_props)],
		"connections": [{"from": "on", "to": "g", "to_port": 0}, {"from": "g", "to": "face", "to_port": 0}],
		"states": {"names": {}}}

func _sprite_host(props: Dictionary, locals: Dictionary) -> Array:
	var host := Sprite2D.new()
	host.set_meta("logic_bricks_data", _graph(props))
	host.set_meta("local_variables", locals)
	add_child_autofree(host)
	var rt = ClassDB.instantiate("GDLinkRuntime")
	host.add_child(rt)
	return [host, rt]

func _set_local(host: Node, name: String, value) -> void:
	var locals: Dictionary = host.get_meta("local_variables")
	locals[name] = value
	host.set_meta("local_variables", locals)

func test_bound_value_follows_the_variable_every_run() -> void:
	var made := _sprite_host({"action": "Play Animation", "flip_h": false, "flip_h_var_mode": true,
		"flip_h_var_name": "left", "flip_h_var_scope": false}, {"left": true, "other": false})
	var host: Sprite2D = made[0]
	var rt = made[1]
	rt._execute_bricks()
	assert_true(host.flip_h, "Flip H takes the variable's value")
	_set_local(host, "left", false)
	rt._execute_bricks()
	assert_false(host.flip_h, "the next run reads the variable again")
	_set_local(host, "left", true)
	rt._execute_bricks()
	assert_true(host.flip_h)

func test_editing_the_binding_takes_effect_on_the_next_run() -> void:
	var made := _sprite_host({"action": "Play Animation", "flip_h": false, "flip_h_var_mode": true,
		"flip_h_var_name": "left", "flip_h_var_scope": false}, {"left": true, "other": false})
	var host: Sprite2D = made[0]
	var rt = made[1]
	rt._execute_bricks()
	assert_true(host.flip_h)
	var face = rt.cpp_bricks_map["face"]
	face.set_property("flip_h_var_name", "other")
	rt._execute_bricks()
	assert_false(host.flip_h, "bound to the other variable now")
	face.set_property("flip_h_var_mode", false)
	face.set_property("flip_h", true)
	rt._execute_bricks()
	assert_true(host.flip_h, "binding off: the brick's own Flip H")
