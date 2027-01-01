# SPDX-License-Identifier: LGPL-2.1-or-later
# Pictures on the planes of sketches, to draw over a photo or a plan. The document keeps them.
extends RefCounted

const U := preload("util.gd")
const TYPES := ["jpg", "jpeg", "png", "webp"]
const MOST := 2048        # Pixels of the longer side. A larger picture needs too much memory in the headset.
const START := 100.0      # Length of the longer side of a new picture, in mm
const ABOVE := 0.02       # The distance from the plane in mm. Without it, a face on the same plane hides the picture.

var ui: Node
var _shown := {}          # Sketch id -> {node, stamp}

## The image of a file, or null. direction: how the camera stored the picture, 1 to 8
static func load_turned(path: String, direction: int) -> Image:
	var i := Image.new()
	if i.load(path) != OK or i.is_empty():
		return null
	match direction:   # A telephone stores the pixels on their side, and a mark in the file tells how.
		2: i.flip_x()
		3: i.rotate_180()
		4: i.flip_y()
		5:
			i.rotate_90(CLOCKWISE)
			i.flip_x()
		6: i.rotate_90(CLOCKWISE)
		7:
			i.rotate_90(CLOCKWISE)
			i.flip_y()
		8: i.rotate_90(COUNTERCLOCKWISE)
	return i

## Gives {data, width, height} of a picture file, or {} if the app cannot read it. The size is in pixels. direction: how the camera stored the picture, 1 to 8
static func read(path: String, direction: int = 1) -> Dictionary:
	var i := load_turned(path, direction)
	if i == null:
		return {}
	var k := float(MOST) / maxi(i.get_width(), i.get_height())
	if k < 1.0:
		i.resize(maxi(1, roundi(i.get_width() * k)), maxi(1, roundi(i.get_height() * k)), Image.INTERPOLATE_LANCZOS)
	return pack(i)

## The data of an image for the document
static func pack(i: Image) -> Dictionary:
	var bytes := i.save_webp_to_buffer(true, 0.85) if i.detect_alpha() != Image.ALPHA_NONE else i.save_jpg_to_buffer(0.85)
	return {"data": Marshalls.raw_to_base64(bytes), "width": i.get_width(), "height": i.get_height()} if not bytes.is_empty() else {}

## The image from the text in the document, or null.
static func image_of(data: String) -> Image:
	var bytes := Marshalls.base64_to_raw(data)
	var i := Image.new()
	if bytes.size() < 12 or (i.load_webp_from_buffer(bytes) if bytes.slice(0, 4).get_string_from_ascii() == "RIFF" else i.load_jpg_from_buffer(bytes)) != OK:
		return null
	i.generate_mipmaps()   # Without them, the picture flickers when the head moves.
	return i

## The picture of this sketch, or {}.
func of(sketch: int) -> Dictionary:
	for p: Dictionary in ui.state.get("pictures", []):
		if int(p["sketch"]) == sketch:
			return p
	return {}

## The box around a visible picture on the sketch plane. Without one, its size is 0.
static func box(p: Dictionary) -> Rect2:
	if p.is_empty() or p["hidden"]:
		return Rect2()
	var half := Vector2(p["width"], p["height"]) * 0.5
	return Transform2D(deg_to_rad(p["angle"]), Vector2(p["x"], p["y"])) * Rect2(-half, half * 2.0)

## The command that puts the picture of a file on the sketch. A picture that replaces a different one keeps the place and the width.
static func command(sketch: int, file: Dictionary, old: Dictionary) -> Dictionary:
	var ratio := float(file["height"]) / float(file["width"])
	var w: float = old["width"] if not old.is_empty() else START / maxf(1.0, ratio)
	return {"cmd": "picture.set", "sketch": sketch, "data": file["data"], "width": w, "height": w * ratio, "hidden": false}

## Shows the pictures of the document. A picture is visible when its sketch is visible.
func load_state(st: Dictionary) -> void:
	var left := _shown.keys()
	for p: Dictionary in st.get("pictures", []):
		var id := int(p["sketch"])
		if not ui.part.sketches.has(id):
			continue
		var view: Node3D = ui.part.sketches[id]
		if not _shown.has(id) or not is_instance_valid(_shown[id]["node"]) or _shown[id]["node"].get_parent() != view:
			var m := MeshInstance3D.new()
			m.name = "Picture"
			m.mesh = QuadMesh.new()
			m.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
			m.material_override = U.flat_material(false, -4)   # Below the grid and the lines
			m.material_override.vertex_color_use_as_albedo = false
			view.add_child(m)
			_shown[id] = {"node": m, "stamp": -1}
		left.erase(id)
		var node: MeshInstance3D = _shown[id]["node"]
		var look: StandardMaterial3D = node.material_override
		if _shown[id]["stamp"] != int(p["stamp"]):
			_shown[id]["stamp"] = int(p["stamp"])
			var i := image_of(ui.cad.exec({"cmd": "picture.get", "sketch": id}).get("data", ""))
			look.albedo_texture = ImageTexture.create_from_image(i) if i != null else null
		(node.mesh as QuadMesh).size = Vector2(p["width"], p["height"])
		node.transform = Transform3D(Basis(Vector3.BACK, deg_to_rad(p["angle"])), Vector3(p["x"], p["y"], ABOVE))
		look.albedo_color = Color(1, 1, 1, p["strength"])
		node.visible = not p["hidden"] and look.albedo_texture != null
	for id: int in left:
		if is_instance_valid(_shown[id]["node"]):
			_shown[id]["node"].queue_free()
		_shown.erase(id)
