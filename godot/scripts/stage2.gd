extends "res://scripts/main.gd"

var damage: Dictionary = {}
var original_moon_material: Material
var original_surfaces: Dictionary = {}
var registry: Dictionary = {}
var experiments: OptionButton
var selector: OptionButton
const RATES := [1.0,10.0,100.0,1000.0,3600.0,86400.0]
var rates: OptionButton
var inspect_button: Button
var lighting_direction := Vector3(0.58,0.24,0.78).normalized()
var scar_id := 0
var scar_direction := Vector3.ZERO
var glow_materials: Dictionary = {}
var scar_width_m := 0.0
var molten := MeshInstance3D.new()
var mesh_time := -1.0
var mesh_origin := -1
var events_label: Label
var speed_input: SpinBox
var fragments_input: OptionButton
var scenario := 0
var units := 1000.0
var selected_id := 11
var event_count := 0

func _ready() -> void:
	super._ready()
	add_child(molten)
	# Single distant sun with an oblique incidence across the impact site.
	for light in get_children():
		if light is DirectionalLight3D: light.look_at(-lighting_direction,Vector3.UP)
	earth_material.set_shader_parameter("sun_direction",lighting_direction)
	atmosphere.material_override.set_shader_parameter("sun_direction",lighting_direction)
	var melt_material := ShaderMaterial.new()
	melt_material.shader = preload("res://shaders/molten_surface.gdshader")
	molten.material_override = melt_material
	_load_experiment(0)
	for argument in OS.get_cmdline_user_args():
		if argument.begins_with("--m1-scene="):
			var demo_index := int(argument.get_slice("=",1))
			fragments_input.select(1)
			speed_input.value = 15000.0 if demo_index == 5 else 8000.0
			_load_experiment(demo_index)
			for i in range(4000):
				sim.advance(0.1,1.0,8.0)
				if not sim.get_collision_events().is_empty(): break
			_physics_process(0.0)
			_process(0.0)
			paused = true
			# Inspection view: clouds hidden, supplemental white lamp exposes cavity geometry.
			clouds.visible = false
			var lamp := DirectionalLight3D.new()
			lamp.light_energy = 1.2
			add_child(lamp)
			lamp.look_at(Vector3(-1,-0.3,-0.4),Vector3.UP)
			camera.yaw = PI/2.0
			camera.pitch = 0.1
			var point := Vector3.ZERO
			if demo_index != 5:
				var e: Dictionary = sim.get_collision_events()[0]
				var n: PackedFloat64Array = e.normal
				point = Vector3(n[0],n[1],n[2]) * (6.371 if demo_index==4 else 1.7374)
			camera.focus_point(point,2.4 if demo_index==4 else 2.0 if demo_index==6 else 12.0,0.01)
	if "--stage2-smoke" in OS.get_cmdline_user_args():
		for i in range(120): sim.advance(0.1,1.0,8.0)
		_physics_process(0.0)
		paused = true
		camera.focus_point(Vector3.ZERO,40.0,0.1)

func _build_ui() -> void:
	var layer := CanvasLayer.new()
	add_child(layer)
	var root := Control.new()
	root.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	root.mouse_filter = Control.MOUSE_FILTER_IGNORE
	layer.add_child(root)
	var theme := Theme.new()
	theme.default_font = load("res://assets/NotoSansSC.otf")
	theme.default_font_size = 18
	root.theme = theme
	var box := _panel(root, 20, 20, 345)
	box.add_theme_constant_override("separation",5)
	box.add_child(_label("天体撞击实验", 25))
	experiments = OptionButton.new()
	box.add_child(experiments)
	for entry in [["两颗小行星碰撞",0],["小行星撞击月球",1],["月球撞击地球",2],["恢复标准太阳系（近似）",3],["M1 A · 小行星撞地球",4],["M1 B · 相近质量碰撞",5],["M1 C · 斜撞月球",6],["D · 分层行星撞击",7],["E · 跟踪地幔抛射物冷却",8],["F · 岩块重新吸积",9]]:
		experiments.add_item(entry[0],entry[1])
	experiments.item_selected.connect(func(i: int): _load_experiment(experiments.get_item_id(i)))
	box.add_child(_label("初始撞击速度 m/s（重新加载生效）",15))
	speed_input = SpinBox.new()
	speed_input.min_value = 0.1
	speed_input.max_value = 100000
	speed_input.value = 1000
	box.add_child(speed_input)
	fragments_input = OptionButton.new()
	for text in ["100 碎片","500 碎片","1000 碎片（实验）"]:
		fragments_input.add_item(text)
	box.add_child(fragments_input)
	box.add_child(_button("应用参数 / 重置当前实验", func(): _load_experiment(scenario)))
	selector = OptionButton.new()
	selector.item_selected.connect(func(index: int):
		selected_id = selector.get_item_id(index)
		_focus(index))
	box.add_child(selector)
	pause_button = _button("暂停", _toggle_pause)
	box.add_child(pause_button)
	rates = OptionButton.new()
	for rate in RATES:
		rates.add_item("×%d" % int(rate))
	rates.item_selected.connect(func(index: int): time_scale = RATES[index])
	box.add_child(rates)
	inspect_button = _button("查看撞击点", _view_impact)
	box.add_child(inspect_button)
	box.add_child(_button("返回第一阶段地月实验室", func(): get_tree().change_scene_to_file("res://scenes/main.tscn")))
	info_label = _label("",16)
	box.add_child(info_label)
	stats_label = _label("",16,ACCENT)
	box.add_child(stats_label)
	events_label = _label("",15)
	events_label.position = Vector2(390,30)
	root.add_child(events_label)
	status_label = _label("宏观碰撞近似 · 独立物理碎片 · 表面损伤为视觉几何模型",17)
	status_label.position = Vector2(390,1000)
	root.add_child(status_label)

func _load_experiment(index: int) -> void:
	if index != scenario and index != 3:
		speed_input.value = [1000.0,8000.0,25000.0,0.0,8000.0,15000.0,8000.0,15000.0,15000.0,6.0][index]
	scenario = index
	experiments.select(experiments.get_item_index(index))
	units = 1000.0 if index in [0,9] else METERS_PER_UNIT
	var speed: float = speed_input.value
	for id in original_surfaces:
		if registry.has(id):
			var surface: MeshInstance3D = earth if id == 1 else registry[id]
			surface.mesh = original_surfaces[id]
	for id in glow_materials:
		glow_materials[id].mat.set_shader_parameter("impact_heat",0.0)
	glow_materials.clear()
	if original_moon_material != null: moon.material_override = original_moon_material
	events_label.text = ""
	molten.mesh=null
	mesh_time=-1.0
	for id in registry.keys():
		if id not in [1,2]:
			registry[id].queue_free()
			registry.erase(id)
	damage.clear()
	original_surfaces.clear()
	scar_id = 0
	inspect_button.disabled = true
	sim.load_scenario(index,speed,[100,500,1000][fragments_input.selected])
	sim.set_fixed_step(60.0 if index == 3 else 0.1)
	time_scale = 3600.0 if index == 3 else 1.0 if index == 0 else 100.0
	rates.select(RATES.find(time_scale))
	paused = false
	event_count = 0
	pause_button.text = "暂停"
	bodies = sim.get_bodies()
	diagnostic = sim.get_diagnostics()
	selected_id = bodies[0].id
	selected = 0
	_sync_registry()
	_focus(0)

func _sync_registry() -> void:
	var alive: Dictionary = {}
	for b in bodies:
		alive[b.id] = true
		if not registry.has(b.id):
			var node: Node3D
			if b.id == 1:
				node = earth_axis
			elif b.id == 2:
				node = moon
			else:
				var material := StandardMaterial3D.new()
				material.albedo_color = Color("e2a870") if b.fragment else Color("8799ae")
				if b.id == 10:
					material.emission_enabled = true
					material.emission = Color("ffcf77")
				var mesh := SphereMesh.new()
				mesh.radius = 1.0
				mesh.height = 2.0
				mesh.radial_segments = 12 if b.fragment else 128
				mesh.rings = 6 if b.fragment else 64
				node = MeshInstance3D.new()
				node.mesh = mesh
				node.material_override = material
				if b.fragment:
					var ejecta := ShaderMaterial.new()
					ejecta.shader = preload("res://shaders/ejecta.gdshader")
					ejecta.set_shader_parameter("shape_seed",fmod(float(b.id)*2.39996,TAU))
					node.material_override = ejecta
				add_child(node)
			registry[b.id] = node
	for id in registry.keys():
		if not alive.has(id):
			var node: Node3D = registry[id]
			if node != earth_axis and node != moon:
				node.queue_free()
			registry.erase(id)
	earth_axis.visible = alive.has(1)
	moon.visible = alive.has(2)
	if not alive.has(scar_id): inspect_button.disabled = true
	if not alive.has(selected_id):
		selected_id = bodies[0].id
	selector.clear()
	for i in range(bodies.size()):
		var b: Dictionary = bodies[i]
		selector.add_item("%s #%d" % [b.name,b.id],b.id)
		if b.id == selected_id:
			selected = i
			selector.select(i)

func _physics_process(delta: float) -> void:
	if sim == null: return
	if not paused: sim.advance(delta,time_scale,physics_budget)
	bodies = sim.get_bodies()
	diagnostic = sim.get_diagnostics()
	if not str(diagnostic.error).is_empty():
		paused = true
		status_label.text = str(diagnostic.error)
	var events: Array = sim.get_collision_events()
	if events.size() != event_count or selector.item_count != bodies.size():
		_sync_registry()
		for e in events.slice(event_count): _apply_damage(e)
		if scar_id and registry.has(scar_id) and events.size() > event_count:
			_view_impact()
		elif events.size() > event_count:
			camera.focus_point(Vector3.ZERO,40.0 if scenario == 0 else camera.distance,0.1)
		if scenario==8 and event_count==0 and events.size()>0:
			for i in range(bodies.size()-1,-1,-1):
				var parcel: Dictionary = bodies[i]
				if not parcel.fragment: continue
				var mantle := false
				for c in parcel.composition:
					if c.layer==1 and c.source==1: mantle=true
				if mantle and parcel.radius<0.1:
					units=1.0
					_focus(i)
					selector.select(i)
					camera.focus_point(Vector3.ZERO,parcel.radius/units*8.0,parcel.radius/units*1.2)
					break
		event_count = events.size()
	if not events.is_empty():
		var e: Dictionary = events.back()
		events_label.text = "碰撞事件 %d  |  %.3f s\n相对速度 %.2f m/s  |  质心系撞击能量 %s J\n生成碎片 %d · 碰撞后继续积分" % [events.size(),e.time,e.speed,_scientific(e.energy),e.fragments]

func _process(delta: float) -> void:
	if sim == null or bodies.is_empty(): return
	var positions: PackedVector3Array = sim.get_render_positions(selected,units)
	for i in range(bodies.size()):
		var b: Dictionary = bodies[i]
		if not registry.has(b.id): continue
		var node: Node3D = registry[b.id]
		node.position = positions[i]
		if b.fragment and node is MeshInstance3D and node.material_override is ShaderMaterial:
			var ejecta: ShaderMaterial = node.material_override
			var desired_shader: Shader = preload("res://shaders/vapor.gdshader") if b.surface_vapor>0.82 else preload("res://shaders/ejecta.gdshader")
			if ejecta.shader!=desired_shader: ejecta.shader=desired_shader
			node.visible = b.radius<0.1 or b.surface_liquid<0.18 or not event_count
			ejecta.set_shader_parameter("kelvin",b.surface_K)
			ejecta.set_shader_parameter("liquid",b.surface_liquid)
			ejecta.set_shader_parameter("vapor",b.surface_vapor)
		if glow_materials.has(b.id):
			var clock: float = diagnostic.time
			var elapsed: float = clock-glow_materials[b.id].last_relax
			if elapsed>5.0 and b.surface_liquid>0.01:
				var dynamical := sqrt(pow(float(b.radius),3)/(6.6743e-11*float(b.mass)))
				var factor := exp(-elapsed*float(b.surface_liquid)/(4*dynamical))
				damage[b.id].relax(earth if b.id==1 else registry[b.id],factor)
				glow_materials[b.id].last_relax=clock
			glow_materials[b.id].mat.set_shader_parameter("impact_heat",clampf((b.surface_K-750.0)/650.0,0,4))
		var base := RADII[0] if b.id == 1 else RADII[1] if b.id == 2 else 1.0
		node.scale = Vector3.ONE * (b.radius / units / base)
	if event_count>0 and (diagnostic.time!=mesh_time or mesh_origin!=selected):
		mesh_time=diagnostic.time
		mesh_origin=selected
		var triangles: Array=sim.get_melt_surface(selected,units)
		molten.mesh=null
		if triangles.size()==2 and triangles[0].size()>0:
			var arrays := []
			arrays.resize(Mesh.ARRAY_MAX)
			arrays[Mesh.ARRAY_VERTEX]=triangles[0]
			arrays[Mesh.ARRAY_COLOR]=triangles[1]
			var mesh := ArrayMesh.new()
			mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES,arrays)
			molten.mesh=mesh
	orbit_root.visible = false
	history_root.visible = false
	ui_elapsed += delta
	if ui_elapsed > 0.25:
		ui_elapsed = 0
		_update_stats()
	if "--stage2-smoke" in OS.get_cmdline_user_args() or str(OS.get_cmdline_user_args()).contains("--m1-scene="):
		smoke_frames += 1
		if smoke_frames == 30:
			get_viewport().get_texture().get_image().save_png("user://stage2-smoke.png")
			print("STAGE2_RENDER_OK")
			get_tree().quit()

func _focus(index: int) -> void:
	if bodies.is_empty(): return
	selected = clampi(index,0,bodies.size()-1)
	selected_id = bodies[selected].id
	if scenario==8: units=1.0 if bodies[selected].radius<0.1 else METERS_PER_UNIT
	var radius: float = bodies[selected].radius / units
	camera.focus_point(Vector3.ZERO,maxf(radius*8,15.0 if scenario==0 else 20.0),maxf(radius*1.1,0.01))
	if scenario in [7,8] and selected_id==1 and event_count==0:
		camera.yaw=2.52
		camera.pitch=0.22
		camera.focus_point(Vector3(radius*0.65,0,0),radius*3.2,radius*0.12)
	if scenario == 5: camera.focus_point(Vector3.ZERO,1.9,0.01)
	camera.far = 12000.0

func _refresh_prediction() -> void:
	pass

func _update_stats() -> void:
	if bodies.is_empty() or stats_label == null: return
	var b: Dictionary = bodies[selected]
	info_label.text = "%s #%d\n质量 %s kg\n半径 %.3f km\n密度 %.1f kg/m³" % [b.name,b.id,_scientific(b.mass),b.radius/1000.0,b.density]
	stats_label.text = "%d 个独立物理对象\n%d FPS · %.3f ms / 物理回调\n模拟时间 %.2f s\n动量残差 %s kg·m/s" % [bodies.size(),Engine.get_frames_per_second(),diagnostic.physics_ms,diagnostic.time,_scientific(diagnostic.momentum_residual)]

	if b.fragment and not b.composition.is_empty():
		var parcel: Dictionary = b.composition[0]
		for component in b.composition:
			if component.kg>parcel.kg: parcel=component
		info_label.text+="\n来源 #%d · %s\n内部 %.0f K · 累计辐射 %s J"%[parcel.source,["地壳","地幔","外核","内核"][parcel.layer],parcel.interior_K,_scientific(parcel.radiated_J)]
	stats_label.text += "\n实测 ×%.1f · 表面 %.0f K\n表层液相 %.2f · 净辐射 %s J" % [diagnostic.actual_rate,b.surface_K,b.surface_liquid,_scientific(diagnostic.radiated_J)]

func _apply_damage(event: Dictionary) -> void:
	var id: int = event.survivor
	if not event.rocky or id == 0 or not registry.has(id) or event.crater_depth_m <= 0: return
	var surface: MeshInstance3D = earth if id == 1 else registry[id]
	if not original_surfaces.has(id): original_surfaces[id] = surface.mesh
	if not damage.has(id): damage[id] = load("res://scripts/collision/surface_damage.gd").new()
	var radius := 1.0
	for body in bodies:
		if body.id == id: radius = body.radius
	var normal_data: PackedFloat64Array = event.normal
	var world_direction := Vector3(normal_data[0],normal_data[1],normal_data[2])
	var local_direction := surface.global_basis.inverse()*world_direction
	scar_id = id
	scar_direction = local_direction.normalized()
	scar_width_m = event.crater_radius_m
	inspect_button.disabled = false
	damage[id].apply(surface,local_direction,event.crater_radius_m/radius,event.crater_depth_m/radius)
	print("DAMAGE id=",id," direction=",local_direction," displacement=",damage[id].last_max_displacement)
	var mat := surface.material_override as ShaderMaterial
	if id == 2 and mat == null:
		var rock := surface.material_override as StandardMaterial3D
		original_moon_material = rock
		mat = ShaderMaterial.new()
		mat.shader = preload("res://shaders/impacted_rock.gdshader")
		mat.set_shader_parameter("albedo_map",rock.albedo_texture)
		surface.material_override = mat
	if mat != null and id in [1,2]:
		mat.set_shader_parameter("scar_axis",scar_direction)
		mat.set_shader_parameter("scar_cosine",cos(event.crater_radius_m/radius))
		glow_materials[id] = {"mat":mat,"last_relax":event.time}

func _view_impact() -> void:
	if not registry.has(scar_id): return
	for i in range(bodies.size()):
		if bodies[i].id != scar_id: continue
		_focus(i)
		selector.select(i)
		var surface: MeshInstance3D = earth if scar_id == 1 else registry[scar_id]
		var normal := (surface.global_basis*scar_direction).normalized()
		var radius: float = bodies[i].radius/units
		camera.yaw = atan2(normal.x,normal.z)+0.23
		camera.pitch = clampf(asin(normal.y)+0.12,-1.48,1.48)
		if scenario in [7,8]:
			# Side view keeps the residual planet and the outward material stream in frame.
			camera.yaw += 1.04
			camera.pitch*=0.55
			camera.focus_point(normal*radius*0.7,radius*3.15,0.01)
		else:
			camera.focus_point(normal*radius,maxf(scar_width_m/units*4.5,0.1*radius),0.01)
		break
