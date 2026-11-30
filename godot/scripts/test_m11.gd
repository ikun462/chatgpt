extends SceneTree
var errors := 0
func check(ok: bool, message: String) -> void:
	if not ok:
		errors += 1
		push_error(message)

func _initialize() -> void:
	call_deferred("run")

func run() -> void:
	var node := MeshInstance3D.new()
	var sphere := SphereMesh.new()
	sphere.radial_segments = 64
	sphere.rings = 32
	node.mesh = sphere
	var original := sphere.surface_get_arrays(0)
	var damage = preload("res://scripts/collision/surface_damage.gd").new()
	for k in range(25):
		var dir := Vector3.RIGHT if k < 20 else Vector3(cos(k),0.3,sin(k))
		damage.apply(node,dir,0.4,0.08)
		if k in [0,4,19,24]:
			var a := node.mesh.surface_get_arrays(0)
			var v: PackedVector3Array = a[Mesh.ARRAY_VERTEX]
			var n: PackedVector3Array = a[Mesh.ARRAY_NORMAL]
			var idx: PackedInt32Array = a[Mesh.ARRAY_INDEX]
			check(idx == original[Mesh.ARRAY_INDEX],"topology")
			var smallest := 1.0
			var valid := true
			for i in range(v.size()):
				var p: Vector3 = original[Mesh.ARRAY_VERTEX][i]
				smallest = minf(smallest,v[i].dot(p)/p.length_squared())
				valid = valid and v[i].is_finite() and n[i].is_finite() and v[i].dot(n[i])>0
			for t in range(0,idx.size(),3):
				var p := v[idx[t]]
				var face := (v[idx[t+1]]-p).cross(v[idx[t+2]]-p)
				var base: Vector3 = original[Mesh.ARRAY_VERTEX][idx[t]]
				var initial: Vector3 = (original[Mesh.ARRAY_VERTEX][idx[t+1]]-base).cross(original[Mesh.ARRAY_VERTEX][idx[t+2]]-base)
				if absf(initial.dot(base))>1e-10:
					valid = valid and face.dot(p)*initial.dot(base)>0
			print("hits=",k+1," min radius ratio=",smallest)
			check(valid and smallest>=0.83999 and smallest<0.99,"finite outward radial graph")
	node.free()
	var s = preload("res://scenes/stage2.tscn").instantiate()
	root.add_child(s)
	await process_frame
	s.set_physics_process(false)
	for scene in [3,4,6]:
		s.speed_input.value = 8000
		s._load_experiment(scene)
		check(s.RATES[s.rates.selected]==s.time_scale,"loaded rate")
		s.rates.select(1)
		s.rates.item_selected.emit(1)
		var t: float = s.sim.get_diagnostics().time
		if scene != 3:
			s._physics_process(0.01)
			check(absf(s.sim.get_diagnostics().time-t-0.1)<1e-8,"physical time vs menu")
		s._load_experiment(scene)
		check(s.RATES[s.rates.selected]==s.time_scale,"reset rate")
		if scene==3: continue
		for i in range(4000):
			s.sim.advance(0.1,1,8)
			if not s.sim.get_collision_events().is_empty(): break
		s._physics_process(0)
		s._process(0)
		check(not s.inspect_button.disabled,"player action")
		s.inspect_button.pressed.emit()
		var center: Vector3 = s.camera.center
		var screen: Vector2 = s.camera.unproject_position(center)
		check(s.scar_id==s.selected_id and center.length()>1.0 and s.clouds.visible,"impact focus, normal clouds")
		check(screen.distance_to(s.get_viewport().get_visible_rect().get_center())<2,"focus projected to center")
		print("scene=",scene," focus=",center," rate=",s.time_scale)
	s.queue_free()
	await process_frame
	print("M11_GODOT errors=",errors)
	quit(int(errors>0))
