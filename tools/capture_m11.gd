extends SceneTree
# Capture the ordinary scene at deterministic physical intervals. Run with M11_FRAMES set.
func _initialize() -> void:
	call_deferred("run")

func run() -> void:
	var s = load("res://scenes/stage2.tscn").instantiate()
	root.add_child(s)
	await process_frame
	s.set_physics_process(false)
	var folder := OS.get_environment("M11_FRAMES")
	for idx in [4,5,6]:
		s.speed_input.value = 15000 if idx==5 else 8000
		s.fragments_input.select(1)
		s._load_experiment(idx)
		while s.sim.get_collision_events().is_empty(): s.sim.advance(0.1,1.0,8)
		s._physics_process(0)
		s._process(0)
		var center: Vector3 = s.camera.center
		var yaw: float = s.camera.yaw
		var pitch: float = s.camera.pitch
		var distance: float = s.camera.distance
		var impact: float = s.sim.get_collision_events()[0].time
		s._load_experiment(idx)
		s._process(0.26)
		await RenderingServer.frame_post_draw
		root.get_texture().get_image().save_png(folder+"/%d-entry.png"%idx)
		if idx != 5:
			s.camera.yaw = yaw
			s.camera.pitch = pitch
			s.camera.focus_point(center,distance,0.01)
		else:
			s.camera.yaw = 0.3
			s.camera.pitch = 0.15
			s.camera.focus_point(Vector3(0.2,0,0),1.9,0.01)
		while s.sim.get_diagnostics().time < impact-6: s.sim.advance(0.1,1.0,8)
		for frame in range(25):
			for k in range(5): s.sim.advance(0.1,1,8)
			s._physics_process(0)
			s._process(0.26)
			if idx==5 and s.event_count:
				var origin: PackedFloat64Array = s.bodies[s.selected].position_m
				s.camera.focus_point(-Vector3(origin[0],origin[1],origin[2])/s.units,1.9,0.01)
			await RenderingServer.frame_post_draw
			root.get_texture().get_image().save_png(folder+"/%d-%03d.png"%[idx,frame])
			print("capture ",idx," ",frame," t=",s.diagnostic.time," events=",s.event_count)
	quit()
