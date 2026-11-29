extends SceneTree
var failures := 0
func check(ok: bool, message: String) -> void:
	if not ok:
		push_error(message)
		failures += 1
func _initialize() -> void:
	call_deferred("_run")
func _run() -> void:
	var damage = load("res://scripts/collision/surface_damage.gd").new()
	var node := MeshInstance3D.new()
	var sphere := SphereMesh.new()
	sphere.radial_segments = 128
	sphere.rings = 64
	node.mesh = sphere
	damage.apply(node,Vector3.RIGHT,0.15,0.02)
	check(damage.last_max_displacement>0.001,"actual vertex displacement")
	check(node.mesh is ArrayMesh,"persistent deformed mesh")
	node.free()
	for index in [4,5,6]:
		var sim = ClassDB.instantiate("SolarSimulation")
		sim.load_scenario(index,15000.0 if index==5 else 8000.0,100)
		sim.set_fixed_step(0.1)
		for i in range(4000):
			sim.advance(0.1,1.0,8.0)
			if not sim.get_collision_events().is_empty(): break
		check(not sim.get_collision_events().is_empty(),"actual physics event")
		if sim.get_collision_events().is_empty(): continue
		var e: Dictionary = sim.get_collision_events()[0]
		check(e.normal is PackedFloat64Array,"double contact normal")
		check(e.crater_depth_m>0.0,"physics-linked damage size")
		check(e.has("unresolved_internal"),"energy ledger exposed")
	var scene = load("res://scenes/stage2.tscn").instantiate()
	root.add_child(scene)
	await process_frame
	scene.speed_input.value = 8000
	scene._load_experiment(4)
	for i in range(4000):
		scene.sim.advance(0.1,1.0,8.0)
		if not scene.sim.get_collision_events().is_empty(): break
	scene._physics_process(0.0)
	check(scene.damage.has(1),"Earth survivor receives event")
	if scene.damage.has(1): check(scene.damage[1].last_max_displacement>0.0,"Earth mesh actually deformed")
	check(scene.earth.mesh is ArrayMesh,"Earth mesh persists")
	scene._load_experiment(4)
	check(scene.damage.is_empty(),"reset clears damage")
	scene.queue_free()
	await process_frame
	print("M1_GODOT_TESTS failures=",failures)
	quit(0 if failures==0 else 1)
