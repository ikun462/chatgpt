extends RefCounted
# Saturating target layer (16% of local radius). Accumulate on the original mesh.
const LAYER := 0.16
var source: Mesh
var strain := PackedFloat64Array()
var gradient := PackedVector3Array()
var colors := PackedColorArray()
var last_max_displacement := 0.0

func apply(node: MeshInstance3D, direction: Vector3, angular_radius: float, relative_depth: float) -> void:
	if source == null:
		source = node.mesh
	var arrays := source.surface_get_arrays(0)
	var vertices: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX].duplicate()
	var normals := PackedVector3Array()
	normals.resize(vertices.size())
	if strain.is_empty():
		strain.resize(vertices.size())
		gradient.resize(vertices.size())
		colors.resize(vertices.size())
		colors.fill(Color.WHITE)
	var axis := direction.normalized()
	var width := clampf(angular_radius,0.002,0.4)
	last_max_displacement = 0.0
	for i in range(vertices.size()):
		var n := vertices[i].normalized()
		var cosine := clampf(n.dot(axis),-1.0,1.0)
		var x := acos(cosine)/width
		if x < 1.3:
			var bowl := maxf(0.0,1.0-x*x)
			var rim := 0.22*exp(-pow((x-1.0)/0.12,2.0))
			strain[i] += relative_depth*(-bowl*bowl+rim)
			var tangent := n*cosine-axis
			if tangent.length_squared() > 1e-12:
				gradient[i] += tangent.normalized()*(relative_depth/width)*(4*x*bowl-2*(x-1)*rim/0.0144)
			var shade := clampf(relative_depth/width*5.0,0,1)*bowl
			colors[i] = colors[i].darkened(shade*0.75)
		var saturation := tanh(strain[i]/LAYER)
		var displacement := LAYER*saturation
		last_max_displacement = maxf(last_max_displacement,vertices[i].length()*absf(displacement))
		vertices[i] *= 1.0+displacement
		normals[i] = (n-gradient[i]*((1.0-saturation*saturation)/(1.0+displacement))).normalized()
	arrays[Mesh.ARRAY_VERTEX] = vertices
	arrays[Mesh.ARRAY_NORMAL] = normals
	arrays[Mesh.ARRAY_COLOR] = colors
	var deformed := ArrayMesh.new()
	deformed.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES,arrays)
	node.mesh = deformed

# Resolve gravitational relaxation of the flowing fraction on the same mesh.
func relax(node: MeshInstance3D, factor: float) -> void:
	for i in range(strain.size()):
		strain[i]*=factor
		gradient[i]*=factor
	apply(node,Vector3.UP,0.002,0.0)
