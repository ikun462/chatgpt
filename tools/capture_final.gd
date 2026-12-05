extends SceneTree
# Capture live solver output at specified physical times. No cached trajectories.
func _initialize() -> void:
	call_deferred("run")

func run() -> void:
	var scene = load("res://scenes/stage2.tscn").instantiate()
	root.add_child(scene)
	await process_frame
	scene.set_physics_process(false)
	var folder := OS.get_environment("IMPACT_FRAMES")
	for index in [4,5,6,7,8,9]:
		scene._load_experiment(index)
		var contact: float = [290.47,39.999,196.796,126.596,126.596,228.42][index-4]
		for frame in range(32):
			var t := contact-30+frame*2.0 if frame<16 else contact+(frame-15)*(20.0 if index==8 else 45.0 if index==7 else 3.0)
			while float(scene.sim.get_diagnostics().time)<t:
				scene.sim.advance(0.1,1.0,8)
				if not str(scene.sim.get_diagnostics().error).is_empty():
					push_error(str(scene.sim.get_diagnostics().error))
					quit(1)
					return
			scene._physics_process(0)
			scene._process(0.26)
			await RenderingServer.frame_post_draw
			root.get_texture().get_image().save_jpg(folder+"/%d-%03d.jpg"%[index,frame],0.92)
			print("scene=",index," frame=",frame," sim_s=",scene.diagnostic.time," bodies=",scene.bodies.size()," selected=",scene.selected_id)
	quit()
