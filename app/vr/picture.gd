# SPDX-License-Identifier: LGPL-2.1-or-later
# Makes a small picture of the solids for the Files panel. It uses its own space, so the panels and the hands are not in the picture.
extends SubViewport

const Shaders := preload("shaders.gd")
const SIZE := 128

func _init() -> void:
	size = Vector2i(SIZE, SIZE)
	own_world_3d = true
	transparent_bg = true
	render_target_update_mode = SubViewport.UPDATE_DISABLED

## The first picture is slow, because it uses other shaders than the headset. Thus the app takes one of a small mesh at the start.
func prepare() -> void:
	take([Shaders.small_mesh(Mesh.PRIMITIVE_TRIANGLES)], [Color.WHITE], "", Callable())

## meshes: the meshes of the solids. colors: a color for each mesh. path: a PNG file. done: a function that starts when the file is ready.
func take(meshes: Array, colors: Array, path: String, done: Callable) -> void:
	for c in get_children():
		c.queue_free()
	var box := AABB()
	for j in meshes.size():
		var m: Mesh = meshes[j]
		var n := MeshInstance3D.new()
		n.mesh = m
		var k := StandardMaterial3D.new()
		k.albedo_color = colors[j]
		n.material_override = k
		add_child(n)
		box = m.get_aabb() if box.size == Vector3.ZERO else box.merge(m.get_aabb())
	if meshes.is_empty() or DisplayServer.get_name() == "headless":
		if path != "":
			DirAccess.remove_absolute(path)   # A picture of an earlier state is not correct.
		return
	var from := Vector3(1.0, -1.6, 1.1).normalized()   # The Z axis of the part points up.
	var far := maxf(box.size.length(), 0.01)
	var cam := Camera3D.new()
	cam.projection = Camera3D.PROJECTION_ORTHOGONAL
	cam.size = far * 1.02
	cam.near = far * 0.1
	cam.far = far * 4.0
	add_child(cam)
	cam.look_at_from_position(box.get_center() + from * far * 2.0, box.get_center(), Vector3.BACK)
	var light := DirectionalLight3D.new()
	add_child(light)
	light.look_at_from_position(Vector3(0.3, -1.0, 2.0), Vector3.ZERO, Vector3.BACK)
	var env := WorldEnvironment.new()
	env.environment = Environment.new()
	env.environment.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.environment.ambient_light_color = Color(0.72, 0.8, 0.92)
	env.environment.ambient_light_energy = 0.5
	add_child(env)
	cam.make_current()
	render_target_update_mode = SubViewport.UPDATE_ONCE
	await RenderingServer.frame_post_draw
	await RenderingServer.frame_post_draw
	var i := get_texture().get_image()
	if path != "" and i != null and not i.is_empty():
		DirAccess.make_dir_recursive_absolute(path.get_base_dir())
		i.save_png(path)
		done.call()
