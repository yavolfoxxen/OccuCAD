# SPDX-License-Identifier: LGPL-2.1-or-later
# Measures in the pictures of sketches: the scale from a ruler, the perspective from a sheet of a known size, the edges, and a second plane.
# It also gives the table of "Picture". The node VrPhoto (photo/gdext) does the calculations. Without this library, the table has only the functions of the core.
# Three systems of positions: pixels of the picture (Y points down), and millimetres on the plane of the sketch (Y points up). map() connects them.
extends RefCounted

const U := preload("res://vr/util.gd")
const SketchPicture := preload("res://vr/sketch_picture.gd")
const PhotoSizes := preload("photo_sizes.gd")
const Dims := preload("photo_dims.gd")
const PhotoPart := preload("photo_part.gd")
const SHEETS := [["A4 paper", 297.0, 210.0], ["Letter paper", 279.4, 215.9], ["Bank card", 85.6, 53.98]]
const C_EDGE := Color(1.0, 0.62, 0.15)
const C_MARK := Color(0.2, 0.95, 0.35)
const GOOD := Color("20734a")
const SURE := 0.5          # Above this, the app proposes the unit of the ruler.
const MOST_COPIES := 150   # More curves make the solver slow.
const DETAILS := [0.2, 0.5, 0.8]
const NO_RULER := "Use two points with a known distance. For the next photo, hold the camera straight above the ruler, with sharp marks and no reflections."

var ui: Node:
	set(v):
		ui = v
		sizes.ui = v
		sizes.photo = self
		part.ui = v
		part.photo = self
var sizes := PhotoSizes.new()
var part := PhotoPart.new()
var page := ""             # Of the table: "" or "sizes"
var node: Object           # VrPhoto
var edges_on := false      # Shows the edges of the picture of the open sketch.
var detail := 1            # Of DETAILS
var _stamp := -1           # The picture that the node has
var _size := Vector2i.ZERO # Its size in pixels
var _asked := ""           # The stamp and the detail of the last "edges"
var dims := 0             # The dimensions that the last copy got from the real sizes
var _scaled := -1          # The picture that got its correct size. The table then shows the next step.
var _sheet := Vector2.ZERO # The size of the sheet that the user selected: longer side, shorter side
var _done := {}            # Command -> the function for its result
var _mark: Array[PackedVector2Array] = []   # Lines in pixels that the app shows for a question
var _mesh: MeshInstance3D
var _key := ""             # What _mesh shows

func setup() -> bool:
	if node == null and ClassDB.class_exists("VrPhoto"):
		node = ClassDB.instantiate("VrPhoto")
	return node != null

# --- The picture of the open sketch ---

func picture() -> Dictionary:
	return ui.pictures.of(ui.active) if ui.active != 0 else {}

## From the pixels of the picture to the plane of the sketch
func map(p: Dictionary) -> Transform2D:
	var s := Vector2(float(p["width"]) / _size.x, -float(p["height"]) / _size.y)
	return Transform2D(deg_to_rad(p["angle"]), Vector2(p["x"], p["y"])) * Transform2D(Vector2(s.x, 0), Vector2(0, s.y), Vector2(-p["width"], p["height"]) * 0.5)

## Gives the picture to the library, if it does not have it. False: there is no picture, or no library.
func _open() -> bool:
	var p := picture()
	if p.is_empty() or not setup():
		return false
	if int(p["stamp"]) != _stamp:
		var i := SketchPicture.image_of(ui.cad.exec({"cmd": "picture.get", "sketch": ui.active}).get("data", ""))
		if i == null:
			return false
		_stamp = int(p["stamp"])
		_size = i.get_size()
		_asked = ""
		_done.clear()
		clear()
		node.exec({"cmd": "open", "image": i})
	return true

func _start(cmd: Dictionary, text: String, done: Callable) -> void:
	if not _open():
		ui.toast("The app cannot measure in this picture.", true)
		return
	ui.table.visible = false
	clear()
	_done[cmd["cmd"]] = done
	var r: Dictionary = node.exec(cmd)
	if not r["ok"]:
		_done.erase(cmd["cmd"])
		ui.toast(r["error"], true)
	elif text != "":
		ui.toast(text)

## Removes the lines of a question.
func clear() -> void:
	_mark.clear()

## Each frame. width: of a line on the plane, in mm
func update(width: float) -> void:
	sizes.update(ui.active != 0 and ui.sketch.tool == "picture_sizes")
	if node == null and not edges_on:
		return
	var p := picture()
	if p.is_empty():
		clear()
		_show({}, width)
		if node != null and _stamp != -1:   # The sketch is complete. The photo needs much memory.
			_stamp = -1
			_done.clear()
			node.exec({"cmd": "close"})
		return
	if edges_on and _open():
		var k := "%d %d" % [_stamp, detail]
		if k != _asked:
			_asked = k
			node.exec({"cmd": "edges", "detail": DETAILS[detail]})
	if node != null:
		for r: Array in node.poll():
			if r[0] == "edges":
				_key = ""
				if not r[1]["ok"]:
					ui.toast(r[1]["error"], true)
				elif r[1]["count"] == 0:
					ui.toast("There are no clear edges in this picture. Select \"More\" in the table of \"Picture\".", true)
			if _done.has(r[0]):
				var f: Callable = _done[r[0]]
				_done.erase(r[0])
				if r[1]["ok"]:
					f.call(r[1])
				else:
					ui.toast(r[1]["error"], true)
	_show(p, width)

func _show(p: Dictionary, width: float) -> void:
	var on: bool = not p.is_empty() and _stamp == int(p["stamp"]) and not p["hidden"]
	var n: int = node.count() if on and edges_on and node != null else 0
	if n == 0 and (not on or _mark.is_empty()):
		if is_instance_valid(_mesh):
			_mesh.visible = false
		return
	var view: Node3D = ui.sketch.view
	if not is_instance_valid(_mesh) or _mesh.get_parent() != view:
		if is_instance_valid(_mesh):
			_mesh.queue_free()
		_mesh = MeshInstance3D.new()
		_mesh.name = "PictureEdges"
		_mesh.mesh = ArrayMesh.new()
		_mesh.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		_mesh.material_override = U.flat_material(false, -3)   # Above the picture, below the lines of the sketch
		view.add_child(_mesh)
		_key = ""
	_mesh.visible = true
	# The width follows the distance of the eyes in large steps, so the app does not make this mesh in each frame.
	var w := pow(1.5, roundf(log(maxf(width, 1e-6)) / log(1.5)))
	var m := map(p)
	var k := str([n, w, m, _mark.size(), _asked])
	if k == _key:
		return
	_key = k
	var r := U.Ribbons.new()
	for i in n:
		r.path(line(i, m), w * 0.7, C_EDGE, ABOVE)
	for l in _mark:
		r.path(m * l, w * 1.8, C_MARK, ABOVE * 1.5)
	r.commit(_mesh.mesh)

const ABOVE := 0.04        # Above the picture, in mm

## The points of an edge, on the plane
func line(i: int, m: Transform2D) -> PackedVector2Array:
	var c: Dictionary = node.curve(i)
	if c.is_empty():
		return PackedVector2Array()
	if c["type"] == "line":
		return m * PackedVector2Array([c["a"], c["b"]])
	return m * U.arc_points(c["center"], c["radius"], (c["a"] - c["center"] as Vector2).angle(), c["sweep"])

# --- Snap to the edges, and copies of them ---

func has_edges() -> bool:
	var p := picture()
	return edges_on and node != null and not p.is_empty() and not p["hidden"] and _stamp == int(p["stamp"]) and node.count() > 0

## The places of the edges near a point of the plane: {p, kind, curve}. The best one is first. kind: 1 end, 2 middle, 4 center, 128 on the edge
func snaps(at: Vector2, radius: float) -> Array:
	if not has_edges():
		return []
	var p := picture()
	var m := map(p)
	var out: Array = node.snaps(m.affine_inverse() * at, radius * _size.x / float(p["width"]))
	for h: Dictionary in out:
		h["p"] = m * (h["p"] as Vector2)
	return out

## The number of the edge at this point, or -1
func edge_at(at: Vector2, radius: float) -> int:
	for h: Dictionary in snaps(at, radius):
		if h["kind"] == 128:
			return h["curve"]
	return -1

func outline(i: int) -> PackedInt32Array:
	return node.outline(i) if has_edges() else PackedInt32Array()

func lines(list: PackedInt32Array) -> Array:
	var m := map(picture())
	return Array(list).map(func(i: int) -> PackedVector2Array: return line(i, m))

## Makes curves of the sketch from these edges, and connects their ends. Gives the ids.
func copy(list: PackedInt32Array) -> Array:
	if list.size() > MOST_COPIES:
		ui.toast("This outline has %d parts. The limit is %d. Copy single edges." % [list.size(), MOST_COPIES], true)
		return []
	return copy_curves(Array(list).map(func(i: int) -> Dictionary: return node.curve(i)), "Picture edges")

## The same for a list of curves, as VrPhoto.curve() gives them. name_: of the undo step. then: gets the ids, and continues this step
func copy_curves(list: Array, name_: String, then := Callable()) -> Array:
	var m := map(picture())
	var ids: Array = []
	var ends: Array = []   # [point on the plane, geo, pos]
	ui.exec({"cmd": "group.begin", "name": name_}, true)
	for c: Dictionary in list:
		var a: Vector2 = m * (c["a"] as Vector2)
		var b: Vector2 = m * (c["b"] as Vector2)
		var cmd := {"cmd": "sketch.add", "kind": "line", "points": [U.arr(a), U.arr(b)]}
		if c["type"] != "line":
			var o: Vector2 = m * (c["center"] as Vector2)
			cmd["kind"] = "circle" if c["type"] == "circle" else "arc_center"
			# The core draws counterclockwise. In the picture Y points down, so the direction is different.
			cmd["points"] = [U.arr(o), U.arr(a)] if c["type"] == "circle" else [U.arr(o), U.arr(b), U.arr(a)]
		var r: Dictionary = ui.exec(cmd)
		if not r.get("ok", false) or r.get("ids", []).is_empty():
			break
		var g := int(r["ids"][0])
		ids.append(g)
		if c["type"] == "circle":
			continue
		var arc: bool = c["type"] == "arc"
		for e: Array in [[b if arc else a, 1], [a if arc else b, 2]]:
			for k: Array in ends:   # The library gives two connected edges exactly the same end.
				if (k[0] as Vector2).distance_to(e[0]) < 1e-3:
					ui.exec({"cmd": "sketch.constrain", "type": "coincident", "a": {"geo": k[1], "pos": k[2]}, "b": {"geo": g, "pos": e[1]}}, true)
					break
			ends.append([e[0], g, e[1]])
	dims = 0
	if ids.size() == list.size():
		if then.is_valid():
			then.call(ids)
		dims = Dims.apply(ids, list, sizes.list(), m, ui)
	ui.exec({"cmd": "group.end"}, true)
	ui.sync()
	return ids

# --- The scale from a ruler ---

func find_ruler() -> void:
	_start({"cmd": "ruler", "focal": _focal()}, "The app looks for a ruler.", _ruler)

func _ruler(r: Dictionary) -> void:
	var l: Array = r["rulers"].filter(func(q: Dictionary) -> bool: return q["step"] > 0.0 and q["sure"] > 0.15)
	if l.is_empty():
		ui.message("The app did not find a ruler", NO_RULER, [["Two points", press.bind("size"), GOOD], ["Close", ui.table.hide]])
		return
	# The frame between the two rows of marks tells the angle of the camera.
	var f: Dictionary = r["frame"]
	_ask_ruler(l, 0, f if not f.is_empty() and f["tilt"] > 0.03 else {})

func _ask_ruler(l: Array, i: int, frame: Dictionary) -> void:
	var q: Dictionary = l[i]
	clear()
	_mark.append(PackedVector2Array([q["a"], q["b"]]))
	var side: Vector2 = ((q["b"] - q["a"]) as Vector2).orthogonal().normalized() * _size.x * 0.02
	for e: Vector2 in [q["a"], q["b"]]:
		_mark.append(PackedVector2Array([e - side, e + side]))
	var n := int(q["count"])
	var text := "The green line goes along %d spaces between the marks. " % n
	text += "One space is probably %s, so the line is %s long." % [_step(q["step"]), U.length(n * float(q["step"]), 1)] if q["sure"] >= SURE else "The app is not sure about the unit. Select the distance between two marks."
	if i == 0 and not frame.is_empty() and q["sure"] >= SURE:
		text += " The camera was tilted by %d\u00b0. The two rows of marks show this, so the app can correct the photo." % roundi(rad_to_deg(frame["tilt"]))
	elif q["stretch"] > 1.04:
		text += " The photo is from an angle: the size is not correct everywhere. \"Photo from an angle\" can correct it."
	var b: Array = []
	var steps := [1.0, 25.4 / 16.0, 5.0, 25.4 / 8.0, 0.5] if q["sure"] < SURE else []
	var tilted: bool = i == 0 and not frame.is_empty() and q["sure"] >= SURE
	if tilted:
		b.append(["Use %s, and correct the angle" % _step(q["step"]), _level.bind(frame), GOOD])
	if q["sure"] >= SURE:
		b.append(["Use %s" % _step(q["step"]), _scale.bind(q, q["step"]), U.C_KEY if tilted else GOOD])
	for s: float in steps:
		b.append([_step(s), _scale.bind(q, s), GOOD if is_equal_approx(s, q["step"]) else U.C_KEY])
	b.append(["Type the distance", _type_ruler.bind(q)])
	if l.size() > 1:
		b.append(["Other ruler", _ask_ruler.bind(l, (i + 1) % l.size(), frame)])
	b.append(["Cancel", clear])
	ui.message("Ruler in the picture", text, b)

func _step(mm: float) -> String:
	for n: int in [8, 16, 32]:
		if absf(mm * n - 25.4) < 1e-3:
			return "1/%d inch" % n
	return "%s mm" % U.num(mm)

## The rectangle between the rows of marks gives the view from above.
func _level(frame: Dictionary) -> void:
	_sheet = frame["size"]
	_flatten(frame["corners"], 0.0)

func _scale(q: Dictionary, step: float) -> void:
	_fit(q, U.num(float(q["count"]) * step, 5))

func _type_ruler(q: Dictionary) -> void:
	ui.ask("Length of the green line", U.expr(float(q["count"]) * maxf(float(q["step"]), 1.0)), func(e: String) -> void: _fit(q, e), "mm", clear)

func _fit(q: Dictionary, distance: String) -> void:
	clear()
	var p := picture()
	if p.is_empty() or int(p["stamp"]) != _stamp:   # The user changed the picture during the question.
		return
	var m := map(p)
	if ui.exec({"cmd": "picture.fit", "how": "size", "a": U.arr(m * (q["a"] as Vector2)), "b": U.arr(m * (q["b"] as Vector2)), "distance": distance}).get("ok", false):
		has_scale()
		ui.toast("The picture has the correct size, for surfaces at the height of the ruler.")

## False: nobody set the scale of this picture.
func scale_known() -> bool:
	var p := picture()
	return _scaled == int(p.get("stamp", -1)) or absf(maxf(p["width"], p["height"]) - sizes.START) > 1e-6 or sizes.list(p).any(func(s: Dictionary) -> bool: return s["use"])

## The picture has its correct size. The table opens again for the next step.
func has_scale() -> void:
	_scaled = int(picture().get("stamp", -1))
	ui.fit()   # The size on the display can be very different now.
	page = ""
	ui._show_table("picture")

# --- The perspective ---

func ask_sheet() -> void:
	clear()
	var b: Array = SHEETS.map(func(s: Array) -> Array: return [s[0], _find_sheet.bind(Vector2(s[1], s[2])), U.C_KEY])
	b.append(["Other rectangle", _type_sheet])
	b.append(["Cancel", ui.table.hide])
	ui.message("Photo from an angle", "The app can show the photo as from above. It needs a flat rectangle of a known size in the photo, on the same surface as the object. What is in the photo?", b)

func _type_sheet() -> void:
	ui.ask("Longer side of the rectangle", U.start_value("100", "mm"), func(a: String) -> void:
		ui.ask("Shorter side of the rectangle", U.start_value("50", "mm"), func(b: String) -> void:
			var x: float = ui.cad.exec({"cmd": "eval", "expr": a}).get("value", 0.0)
			var y: float = ui.cad.exec({"cmd": "eval", "expr": b}).get("value", 0.0)
			if x <= 0.0 or y <= 0.0:
				ui.toast("The size must be more than 0.", true)
			else:
				_find_sheet(Vector2(maxf(x, y), minf(x, y)))))

func _find_sheet(size: Vector2) -> void:
	_sheet = size
	_start({"cmd": "sheet"}, "The app looks for the rectangle.", func(r: Dictionary) -> void:
		if r["sheets"].is_empty():
			ui.message("The app did not find the rectangle", "Set its four corners. A position near the corner is sufficient. The app then finds the exact corner.", [["Set the corners", ui.action.bind("picture_corners"), GOOD], ["Cancel", clear]])
		else:
			_ask_frame(r["sheets"], 0))

func _ask_frame(l: Array, i: int) -> void:
	clear()
	var q: PackedVector2Array = l[i]
	_mark.append(q + PackedVector2Array([q[0]]))
	var b: Array = [["Yes", _flatten.bind(q, 0.0), GOOD]]
	if l.size() > 1:
		b.append(["Other frame", _ask_frame.bind(l, (i + 1) % l.size())])
	b.append(["Set the corners", ui.action.bind("picture_corners")])
	b.append(["Cancel", clear])
	ui.message("Is the green frame on the rectangle?", "The frame must be exactly on the edges of the rectangle (%s x %s)." % [U.length(_sheet.x, 2), U.length(_sheet.y, 2)], b)

## The user set the four corners, on the plane of the sketch.
func corners(l: Array) -> void:
	if not _open():
		return
	if _sheet == Vector2.ZERO:
		ask_sheet()
		return
	var back := map(picture()).affine_inverse()
	_flatten(PackedVector2Array(l.map(func(q: Vector2) -> Vector2: return back * q)), _size.x * 0.015)

## In pixels, or 0. The camera of a new photo comes from its file. It is then above the middle, and the distance gives the focal length.
func _focal() -> float:
	var c: Array = picture().get("camera", [0, 0, 0])
	return float(c[2]) * _size.x if c[0] == 0 and c[1] == 0 else 0.0

func _flatten(q: PackedVector2Array, exact: float) -> void:
	var p := picture()
	if p.is_empty():
		return
	_start({"cmd": "flatten", "corners": q, "long": _sheet.x, "short": _sheet.y, "focal": _focal(), "exact": exact, "most": SketchPicture.MOST}, "The app corrects the perspective.", _flat.bind(ui.active, _stamp))

func _flat(r: Dictionary, sketch: int, stamp: int) -> void:
	var p := picture()
	if p.is_empty() or ui.active != sketch or int(p["stamp"]) != stamp:
		return
	var file := SketchPicture.pack(r["image"])
	if file.is_empty():
		ui.toast("The app cannot keep this picture.", true)
		return
	var rect: Rect2 = r["rect"]
	# The middle of the sheet stays at its position on the plane.
	var k: PackedVector2Array = r["corners"]
	var old := map(p) * ((k[0] + k[1] + k[2] + k[3]) * 0.25)
	var mid := rect.get_center()
	var at := old + Vector2(mid.x - r["sheet"].x * 0.5, r["sheet"].y * 0.5 - mid.y).rotated(deg_to_rad(p["angle"]))
	var c: Vector3 = r["camera"]
	var eye := [(c.x - mid.x) / rect.size.x, (mid.y - c.y) / rect.size.x, c.z / rect.size.x] if c.z > 0.0 else [0, 0, 0]
	if ui.exec({"cmd": "picture.set", "data": file["data"], "x": at.x, "y": at.y, "width": rect.size.x, "height": rect.size.y, "camera": eye}).get("ok", false):
		has_scale()
		ui.toast("The picture shows the surface from above, in the correct size." + (" The camera was %s above it." % U.length(c.z, 0) if c.z > 0.0 else ""))

# --- A second plane ---

func ask_plane() -> void:
	var p := picture()
	if p.is_empty():
		return
	var sketch: int = ui.active
	var go := func() -> void:
		ui.ask("Distance of the new plane, to you", U.start_value("10", "mm"), func(e: String) -> void:
			ui.exec({"cmd": "group.begin", "name": "Picture on a second plane"}, true)
			var r: Dictionary = ui.exec({"cmd": "picture.copy", "sketch": sketch, "distance": e})
			if r.get("ok", false):
				ui.exec({"cmd": "sketch.close"})
				ui.exec({"cmd": "sketch.open", "sketch": int(r["sketch"])})
			ui.exec({"cmd": "group.end"}, true)
			ui.sync()
			if r.get("ok", false):
				ui.toast("This is a new sketch with the same picture. " + ("The size is correct for its height." if r["scaled"] else "The size is the same as before.")))
	if float(p.get("camera", [0, 0, 0])[2]) > 0.0:
		go.call()
		return
	ui.message("How far was the camera?", "A surface nearer to the camera looks larger in the photo. If you type the distance from the camera to this plane, the app corrects the size for the new plane.",
		[["Type the distance", ask_camera.bind(go), GOOD], ["Keep the size", go], ["Cancel", ui.table.hide]])

func ask_camera(then := Callable()) -> void:
	var p := picture()
	if p.is_empty():
		return
	var now := float(p.get("camera", [0, 0, 0])[2]) * float(p["width"])
	ui.ask("From the camera to this plane", U.expr(now) if now > 0.0 else U.start_value("400", "mm"), func(e: String) -> void:
		var v: float = ui.cad.exec({"cmd": "eval", "expr": e}).get("value", 0.0)
		var q := picture()
		if v <= 0.0 or q.is_empty():
			ui.toast("The distance must be more than 0.", true)
			return
		var c: Array = q.get("camera", [0, 0, 0])
		if ui.exec({"cmd": "picture.set", "camera": [c[0], c[1], v / float(q["width"])]}).get("ok", false) and then.is_valid():
			then.call())

## Moves the plane of the open sketch. The core also changes the scale of the picture.
func ask_offset() -> void:
	var f: Dictionary = ui._feature(ui.active)
	ui.ask("Distance of this plane from its base", str(f.get("offset", "0")), func(e: String) -> void:
		ui.exec({"cmd": "feature.edit", "feature": int(f["id"]), "offset": e}))

# --- The table ---

## The rows and the buttons of the table "Picture": [rows, footer]
func rows(p: Dictionary) -> Array:
	if page == "sizes":
		return sizes.rows()
	var out: Array = []
	var key := U.C_KEY
	var lib := setup()
	var ready := _scaled == int(p["stamp"])
	out.append([{"text": "Size", "w": 0.24}, {"id": "pic:ruler", "text": "Find a ruler", "w": 0.36, "align": 1, "bg": GOOD if lib and not ready else key, "off": not lib}, {"id": "pic:size", "text": "Two points", "w": 0.4, "align": 1, "bg": key if lib or ready else GOOD}])
	out.append([{"text": "", "w": 0.24}, {"id": "pic:sheet", "text": "Photo from an angle", "w": 0.4, "align": 1, "off": not lib}, {"id": "pic:width", "text": "Width %s" % U.length(float(p["width"]), 2), "w": 0.36, "align": 1}])
	var n: int = p.get("sizes", []).size()
	out.append([{"text": "Measure", "w": 0.24}, {"id": "pic:measure", "text": "Measure a size", "w": 0.4, "align": 1}, {"id": "pic:sizes", "text": "%d size%s" % [n, "" if n == 1 else "s"], "w": 0.36, "align": 1, "off": n == 0}])
	out.append([{"text": "Edges", "w": 0.24}, {"id": "pic:edges", "text": "Hide" if edges_on else "Show", "w": 0.18, "align": 1, "on": edges_on, "off": not lib}, {"id": "pic:copy", "text": "Copy edges", "w": 0.28, "align": 1, "off": not lib},
		{"id": "pic:fewer", "text": "Fewer", "w": 0.15, "align": 1, "off": not edges_on or detail == 0}, {"id": "pic:more", "text": "More", "w": 0.15, "align": 1, "off": not edges_on or detail == DETAILS.size() - 1}])
	out.append([{"text": "Part", "w": 0.24}, {"id": "pic:part", "text": "Find the outline of a part", "w": 0.76, "align": 1, "bg": GOOD if ready else key, "off": not lib}])
	out.append([{"text": "Plane", "w": 0.24}, {"id": "pic:plane", "text": "Add a second plane", "w": 0.4, "align": 1}, {"id": "pic:offset", "text": "Move this plane", "w": 0.36, "align": 1}])
	out.append([{"text": "Position", "w": 0.24}, {"id": "pic:move", "text": "Move a point", "w": 0.26, "align": 1}, {"id": "pic:level", "text": "Make straight", "w": 0.28, "align": 1}, {"id": "pic:turn", "text": "Turn 90\u00b0", "w": 0.22, "align": 1}])
	var cells: Array = [{"text": "Strength", "w": 0.24}]
	for s: int in [25, 50, 75, 100]:
		cells.append({"id": "pic_strength:%d" % s, "text": "%d %%" % s, "w": 0.19, "align": 1, "on": absf(float(p["strength"]) * 100.0 - s) < 1.0, "bg": key})
	out.append(cells)
	var eye := float(p.get("camera", [0, 0, 0])[2]) * float(p["width"])
	out.append([{"text": "Camera", "w": 0.24}, {"id": "pic:camera", "text": "%s from this plane" % U.length(eye, 0) if eye > 0.0 else "Distance is not known", "w": 0.76}])
	return [out, [{"id": "pic:hide", "text": "Show" if p["hidden"] else "Hide", "w": 0.22, "align": 1}, {"id": "imports", "text": "Different file", "w": 0.3, "align": 1}, {"id": "pic:delete", "text": "Delete", "w": 0.22, "align": 1, "bg": Color("4a3340")}]]

## A button of the table
func press(what: String) -> void:
	var p := picture()
	if p.is_empty():
		return
	if p["hidden"] and what in ["ruler", "sheet", "edges", "copy", "measure", "part"]:
		ui.exec({"cmd": "picture.set", "hidden": false})
	match what:
		"measure":
			page = ""
			ui.table.visible = false
			ui.action("picture_sizes")
		"sizes", "back":
			page = "sizes" if what == "sizes" else ""
			ui._show_table("picture", false)
		"ruler":
			find_ruler()
		"sheet":
			ask_sheet()
		"edges":
			show_edges(not edges_on)
		"fewer", "more":
			detail = clampi(detail + (1 if what == "more" else -1), 0, DETAILS.size() - 1)
			ui._show_table("picture", false)
		"copy":
			ui.table.visible = false
			ui.action("picture_edges")
		"part":
			ui.table.visible = false
			ui.action("picture_part")
		"plane":
			ask_plane()
		"offset":
			ask_offset()
		"camera":
			ask_camera()
		"size", "move", "level":
			clear()
			ui.table.visible = false
			ui.action("picture_" + what)
		"width":
			var ratio: float = float(p["height"]) / float(p["width"])
			ui.ask("Width of the picture", U.expr(float(p["width"])), func(e: String) -> void:
				var v: float = ui.cad.exec({"cmd": "eval", "expr": e}).get("value", 0.0)
				ui.exec({"cmd": "picture.set", "width": v, "height": v * ratio}))
		"turn":
			ui.exec({"cmd": "picture.set", "angle": float(p["angle"]) + 90.0})
		"hide":
			ui.exec({"cmd": "picture.set", "hidden": not p["hidden"]})
		"delete":
			ui.exec({"cmd": "picture.delete"})

func show_edges(on: bool) -> void:
	edges_on = on and setup()
	if on and not edges_on:
		ui.toast("The library for photos is not in this app.", true)
	elif on:
		ui.toast("The app looks for the edges. The lines that you draw then snap to them.")
	if ui.table.visible:
		ui._show_table("picture", false)

## How the camera stored the photo, 1 to 8. 1: not turned
func direction_of(path: String) -> int:
	return node.direction(_head(path)) if path.get_extension().to_lower() in ["jpg", "jpeg"] and setup() else 1

func _head(path: String) -> PackedByteArray:
	var f := FileAccess.open(path, FileAccess.READ)
	return f.get_buffer(262144) if f != null else PackedByteArray()

## The camera of a new photo, from the data in its file: [x, y, distance], in widths of the picture. [0, 0, 0]: not known.
## We assume that the camera looks straight down. A photo from an angle gets the exact position from its sheet.
func camera_of(path: String, width: int, height: int) -> Array:
	if not path.get_extension().to_lower() in ["jpg", "jpeg"] or not setup():
		return [0, 0, 0]
	var film: float = node.focal(_head(path))
	return [0, 0, film * Vector2(width, height).length() / 43.267 / width]
