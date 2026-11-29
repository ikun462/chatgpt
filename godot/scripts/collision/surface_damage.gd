extends RefCounted
# Persistent local radial cavity + raised rim. Only rocky/icy survivors use this module.
const MAX_IMPACTS := 24
var impacts: Array[Dictionary] = []
var source: Mesh
var last_max_displacement := 0.0

func apply(node: MeshInstance3D, direction: Vector3, angular_radius: float, relative_depth: float) -> void:
	if source == null: source = node.mesh
	impacts.append({"direction": direction.normalized(), "angle": clampf(angular_radius,0.002,0.4), "depth": relative_depth})
	if impacts.size() > MAX_IMPACTS: impacts.pop_front()
	var arrays := source.surface_get_arrays(0)
	var vertices: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX].duplicate()
	var colors := PackedColorArray()
	colors.resize(vertices.size())
	last_max_displacement = 0.0
	for i in range(vertices.size()):
		var vertex := vertices[i]
		var n := vertex.normalized()
		var displacement := 0.0
		var darkening := 1.0
		for impact in impacts:
			var distance: float = acos(clampf(n.dot(impact.direction),-1.0,1.0))/impact.angle
			if distance < 1.3:
				var cavity: float = -pow(maxf(0.0,1.0-distance*distance),2.0)
				var rim: float = 0.22*exp(-pow((distance-1.0)/0.12,2.0))
				displacement += impact.depth*(cavity+rim)
				darkening = minf(darkening,0.38+0.62*minf(distance,1.0))
		vertices[i] = vertex*(1.0+displacement)
		last_max_displacement = maxf(last_max_displacement,vertex.length()*absf(displacement))
		colors[i] = Color(darkening,darkening,darkening,1.0)
	arrays[Mesh.ARRAY_VERTEX] = vertices
	arrays[Mesh.ARRAY_COLOR] = colors
	var deformed := ArrayMesh.new()
	deformed.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES,arrays)
	var tool := SurfaceTool.new()
	tool.create_from(deformed,0)
	tool.generate_normals()
	node.mesh = tool.commit()
