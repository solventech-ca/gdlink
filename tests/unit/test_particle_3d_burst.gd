extends GutTest

# N13 (3D particles + Burst) found while building a 3D creature game: landing dust needed a 3D burst at the feet.
# Spec: docs/specifications/executors/particle_executor.md "3D particles and Burst".

const RuntimeCompat = preload("res://tests/unit/helpers/runtime_compat.gd")

func _make_runtime(parent: Node) -> GDLinkRuntimeCompat:
	var runtime: GDLinkRuntimeCompat = RuntimeCompat.new()
	parent.add_child(runtime)
	return runtime

func _particle(runtime: GDLinkRuntimeCompat, props: Dictionary, brick_name := "particle_test") -> void:
	runtime.execute_executor({"name": brick_name, "category": "Executor", "brick_type": "Particle", "properties": props})

func _emitter_3d(lifetime := 0.3) -> GPUParticles3D:
	var p := GPUParticles3D.new()
	p.name = "Dust"
	p.amount = 8
	p.lifetime = lifetime
	p.emitting = false
	return p

func _bursts(parent: Node) -> Array:
	var out := []
	for c in parent.get_children():
		if c is GPUParticles3D and c.name.begins_with("Dust") and c.one_shot:
			out.append(c)
	return out

func test_one_shot_on_3d_emitter():
	var host := Node3D.new()
	add_child_autofree(host)
	var emitter := _emitter_3d()
	host.add_child(emitter)
	var runtime := _make_runtime(host)
	_particle(runtime, {"action": "One-Shot"})
	assert_true(emitter.one_shot, "One-Shot resolves the GPUParticles3D child")
	assert_true(emitter.emitting)
	_particle(runtime, {"action": "Stop"}, "stop")
	assert_false(emitter.emitting, "Stop works on 3D emitters")

func test_burst_at_position_aligned_and_freed():
	var scene_root := Node3D.new()
	add_child_autofree(scene_root)
	var host := Node3D.new()
	host.position = Vector3(5, 0, 0)
	scene_root.add_child(host)
	var emitter := _emitter_3d(0.2)
	host.add_child(emitter)
	var runtime := _make_runtime(host)
	_particle(runtime, {"action": "Burst", "target_node": "Dust", "burst_at": "Position", "burst_position": Vector3(1, 2, 3),
		"align_to_normal": true, "burst_normal": Vector3(0, 0, 1), "parent_to": "Host", "amount": 5})
	var made := _bursts(host)
	assert_eq(made.size(), 1, "one burst instance")
	var b: GPUParticles3D = made[0]
	assert_almost_eq(b.global_position.distance_to(Vector3(1, 2, 3)), 0.0, 0.0001, "at the bound position")
	assert_almost_eq(b.global_transform.basis.y.normalized().dot(Vector3(0, 0, 1)), 1.0, 0.0001, "+Y aligned to the normal")
	assert_eq(b.amount, 5)
	assert_true(b.one_shot and b.emitting)
	assert_false(emitter.emitting, "the source emitter itself is left alone")
	await wait_seconds(0.6)
	assert_eq(_bursts(host).size(), 0, "the burst frees itself after its lifetime")

func test_burst_at_host_from_scene_file():
	var host := Node3D.new()
	add_child_autofree(host)
	host.position = Vector3(0, 1, 0)
	var packed := PackedScene.new()
	var fx := _emitter_3d(0.2)
	packed.pack(fx)
	fx.free()
	var path := "res://tests/unit/fixtures/_generated_particle_burst_fx.tscn"  # bricks load project files only
	ResourceSaver.save(packed, path)
	var runtime := _make_runtime(host)
	_particle(runtime, {"action": "Burst", "particle_scene": path, "parent_to": "Host"})
	var made := _bursts(host)
	assert_eq(made.size(), 1, "a burst from the Effect scene")
	assert_almost_eq(made[0].global_position.distance_to(Vector3(0, 1, 0)), 0.0, 0.0001, "at the host")
	DirAccess.remove_absolute(ProjectSettings.globalize_path(path))

func test_max_alive_recycles_oldest():
	var host := Node3D.new()
	add_child_autofree(host)
	host.add_child(_emitter_3d(5.0))
	var runtime := _make_runtime(host)
	var props := {"action": "Burst", "target_node": "Dust", "parent_to": "Host", "max_alive": 3}
	_particle(runtime, props)          # one brick ...
	runtime._adapter.run_ticks(5)       # ... firing five more times
	await get_tree().process_frame
	assert_eq(_bursts(host).size(), 3, "never more than max_alive bursts from one brick")
