# SPDX-License-Identifier: LGPL-2.1-or-later
## Tests the tables of the interface: each table opens, each button has one owner, and the buttons of a mesh operate.
## It calls the functions directly, with the core. It does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/tables_test.gd
extends SceneTree

const PartCopy := preload("res://vr/copy_sources.gd")
const PartCopies := preload("res://vr/copies_tool.gd")

var count := 0
var fails := 0


func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: ", what)


func _initialize() -> void:
	run.call_deferred()


func run() -> void:
	var cad := ClassDB.instantiate("VrCad") as Node
	root.add_child(cad)
	var v: Node = load("res://vr/vr_root.tscn").instantiate()
	v.simulated = true   # Do not read the controllers.
	root.add_child(v)
	v.set_process(false)
	v.setup(cad)
	v.controllers.update(false, 5.0)   # This computer has no controller.
	check(v.controllers.text.begins_with("OccuCAD does not find the controllers"), "the text without a controller: " + v.controllers.text)
	v.controllers.update(true, 0.1)
	check(v.controllers.text == "", "no text with a controller")
	var owner_of := {}
	for o: Object in v._owners:
		for b: String in o.BUTTONS:
			check(not owner_of.has(b), "the button %s has two owners" % b)
			owner_of[b] = o
	v.mesh.start(v.MeshEditor.SHAPES.values()[0], 20.0)
	v.mesh.finish()
	var id := int(v.state["features"][-1]["id"])
	check(v._feature(id).get("type") == "mesh", "a mesh")
	v._shown = id
	v.part_files._shown_file = "test.xyz"
	v.message("Title", "Text", [["OK", func() -> void: pass]])
	for k: String in v._tables:
		v._show_table(k)
		check(v.table.visible and v._table_kind == k and v.table.title != "", "the table %s opens" % k)
	v._shown = id
	v._show_table("feature")
	v._on_table("mesh_level")
	check(int(v._feature(id).get("smooth", 0)) == 1, "the button for the smooth level: %s" % [v._feature(id)])
	v._shown = 9999
	v._show_table("feature")
	check(v._table_kind == "history", "a feature that does not exist gives the history")
	_dimensions(v)
	await _errors(v)
	_variants(v)
	await _print(v)
	await _next_hole(v)
	await _origin(v)
	await _largest(v)
	await _rows(v)
	await _two_radii(v)
	_long_history(v)
	await _face_edges(v)
	_rows_and_columns(v)
	_delete_variable(v)
	_against(v)
	await _centers(v)
	await _real_size(v)
	await _center_shapes(v)
	await _delete_sketch(v)
	_functions(v)
	_operators(v)
	_repeat(v)
	_older(v)
	await _selected_solids(v)
	await _new_plane(v)
	await _delete_solid(v)
	await _joint_of_selection(v)
	_apart(v)
	_find(v)
	await _insert_on_face(v)
	await _space_for_fit(v)
	await _nut_of_bolt(v)
	await _hidden_export(v)
	await _export_again(v)
	await _move_again(v)
	await _section_hole(v)
	print("tables_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)


## The dimensions of a sketch are in the table of its feature.
func _dimensions(v: Node) -> void:
	v.exec({"cmd": "sketch.begin", "plane": "XY"})
	var sk := int(v.state["active_sketch"])
	var box: Array = v.exec({"cmd": "sketch.add", "kind": "rect", "points": [[0, 0], [40, 20]]})["ids"]
	var hole := int(v.exec({"cmd": "sketch.add", "kind": "circle", "points": [[10, 10], [13, 10]]})["ids"][0])
	v.exec({"cmd": "var.set", "name": "dia", "expr": "6"})
	var length := int(v.exec({"cmd": "sketch.constrain", "type": "distance", "a": {"geo": box[0], "pos": 0}, "expr": "40"})["constraint"])
	var dia := int(v.exec({"cmd": "sketch.constrain", "type": "diameter", "a": {"geo": hole, "pos": 0}, "expr": "dia"})["constraint"])
	var gap := int(v.exec({"cmd": "sketch.constrain", "type": "distance_x", "a": {"geo": box[0], "pos": 1}, "b": {"geo": hole, "pos": 3}, "expr": "10"})["constraint"])
	v.exec({"cmd": "sketch.constrain", "type": "distance", "a": {"geo": box[1], "pos": 0}, "reference": true})
	v.exec({"cmd": "sketch.close"})
	var pad := int(v.exec({"cmd": "feature.add", "type": "pad", "sketch": sk, "length": "5"})["feature"])
	check(v.part.sketches.has(sk), "the part has the sketch")
	var rows: Array = v.sketch_dims.rows(v._feature(pad))
	check(rows.size() == 4 and rows[0][0]["text"].begins_with("Dimensions of "), "a title and three dimensions, without the reference: %s" % [rows])
	if rows.size() == 4:
		check([rows[1][0]["text"], rows[2][0]["text"], rows[3][0]["text"]] == ["Length", "Diameter", "Distance in X"], "the names: %s" % [rows])
		check(rows[1][1]["id"] == "dim:%d:%d" % [sk, length], "the id of the cell: %s" % [rows[1][1]])
	check(v.sketch_dims.rows(v._feature(sk)).size() == 3, "the table of the sketch has the same dimensions")
	var l: Array = v.sketch_dims.lines("%d:%d" % [sk, gap])
	check(l.size() == 2 and l[1].size() == 1 and l[1][0][1].distance_to(Vector2(10, 10)) < 0.01, "the line between two points: %s" % [l])
	check(v.sketch_dims.lines("%d:%d" % [sk, dia])[1].size() == 1, "the circle of the diameter")
	v._shown = pad
	v._show_table("feature")
	v._on_table("dim:%d:%d" % [sk, length])
	check(v.keypad.visible, "the number pad opens")
	v.keypad.enter("50", true)
	v.keypad.key("ok")
	check(_dim(v, sk, length)["expr"] == "50" and int(v.state["active_sketch"]) == 0, "a new length, and the sketch stays closed: %s" % [_dim(v, sk, length)])
	v._on_table("dim:%d:%d" % [sk, dia])
	v.keypad.enter("8", true)
	v.keypad.key("ok")
	check(_dim(v, sk, dia)["expr"] == "dia" and absf(_dim(v, sk, dia)["value"] - 8.0) < 1e-6, "a dimension with a name changes the variable: %s" % [_dim(v, sk, dia)])
	v._on_table("dim:%d:999" % sk)
	check(not v.keypad.visible, "a dimension that does not exist opens nothing")
	v.exec({"cmd": "undo"})
	v.exec({"cmd": "undo"})
	check(_dim(v, sk, length)["expr"] == "40", "each change is one undo step: %s" % [_dim(v, sk, length)])


func _dim(v: Node, sk: int, id: int) -> Dictionary:
	return v.state["sketches"][str(sk)]["constraints"].filter(func(k: Dictionary) -> bool: return int(k["id"]) == id)[0]


func _ready_(v: Node) -> void:
	for i in 1500:
		await process_frame
		if v.cad.calculating() == 0:
			break
	await process_frame   # The result can come after the node looked for it in this frame.
	v.sync()


## A feature with an error: the message, and the way to its table.
func _errors(v: Node) -> void:
	await _ready_(v)
	v.errors.update(false)
	check(v.errors.wrong().is_empty() and v.errors.update(false) == "", "no error: %s" % [v.errors.wrong()])
	v.exec({"cmd": "sketch.begin", "plane": "XY"})
	var sk := int(v.state["active_sketch"])
	v.exec({"cmd": "sketch.add", "kind": "line", "points": [[0, 0], [10, 0]]})
	v.exec({"cmd": "sketch.close"})
	var pad := int(v.exec({"cmd": "feature.add", "type": "pad", "sketch": sk, "length": "5"}, true).get("feature", 0))
	await _ready_(v)
	check(pad != 0 and v.errors.wrong().size() == 1, "one error: %s" % [v._feature(pad)])
	check(v.errors.update(true) == "", "no message while the user changes a value")
	var text: String = v.errors.update(false)
	check(text.begins_with(v._feature(pad).get("name", "?") + ": "), "the message: " + text)
	check(v.errors.update(false) == "", "one message for each error")
	v.table.visible = false
	v._toast_t = 0.0
	v.part.sel.clear()
	v._show_prompt(0.1)
	check(v.hand_panel.items[1]["text"].begins_with(v._feature(pad).get("name", "?") + ": "), "the hand panel shows the reason: %s" % [v.hand_panel.items[1]])
	check(v.hand_panel.find("show_error").get("text", "").begins_with("Open "), "the button: %s" % [v.hand_panel.find("show_error")])
	v.action("show_error")
	check(v.table.visible and v._table_kind == "feature" and v._shown == pad, "the table of the feature")


## "Save as" gives the next name, and the table of a file shows its variables beside those of the open part.
func _variants(v: Node) -> void:
	var next: Callable = preload("res://vr/part_variants.gd").next_name
	var used := func(n: String) -> bool: return n in ["box_2", "a_3"]
	check([next.call("box", used), next.call("box_2", used), next.call("box_9", used), next.call("a_2", used), next.call("top_plate", used), next.call("m_05", used)] == ["box_3", "box_3", "box_10", "a_4", "top_plate_2", "m_05_2"], "the next names")
	var was: String = v.files_dir
	v.files_dir = "user://variants_test"
	for f in DirAccess.get_files_at(v.files_dir):
		DirAccess.remove_absolute(v.files_dir.path_join(f))
	DirAccess.make_dir_recursive_absolute(v.files_dir)
	v._on_table("clear")
	if v.table.visible and v._table_kind == "message":
		v._on_table("answer:1")
	v.exec({"cmd": "var.set", "name": "width", "expr": "40"})
	v.exec({"cmd": "var.set", "name": "wall", "expr": "2"})
	v.part_files._save_as("box")
	v.exec({"cmd": "var.set", "name": "width", "expr": "60"})
	v.action("save_as")
	check(v.keypad.visible and v.keypad.text == "box_2", "the pad has the next name: " + v.keypad.text)
	v.keypad.key("ok")
	check(v.part_files._file == "box_2" and v._toast.ends_with("\"box\" stays the same."), "the variant is open: " + v._toast)
	v.part_files.press("file", "box")
	var rows: Array = v.part_files.file_rows()[1].slice(-2)
	check([rows[0][0]["text"], rows[0][1]["text"], rows[0][2]["text"]] == ["width", "40", "60"] and rows[0][2]["col"] != rows[1][2]["col"], "the variables of the two parts: %s" % [rows])
	check(v.part_files._variants.rows("user://no_file.vrcad", []).is_empty(), "no file, no rows")
	for f in DirAccess.get_files_at(v.files_dir):
		DirAccess.remove_absolute(v.files_dir.path_join(f))
	v.files_dir = was


## The print side of more than one solid, and a solid that is larger than the printer.
func _print(v: Node) -> void:
	var large: Callable = v.exchange.too_large
	var printer := Vector3(200, 220, 250)
	check([large.call(Vector3(240, 100, 100), printer), large.call(Vector3(210, 190, 10), printer), large.call(Vector3(260, 10, 10), printer), large.call(Vector3(210, 210, 210), printer)] == [false, false, true, true], "the size of the printer")
	v._on_table("clear")
	if v.table.visible and v._table_kind == "message":
		v._on_table("answer:1")
	for x in [0, 300]:
		v.exec({"cmd": "feature.add", "type": "box", "x": "260" if x > 0 else "20", "y": "20", "z": "20", "at": [x, 0, 0], "op": "new"})
	await _ready_(v)
	var ids: Array = v.part.bodies.keys()
	check(ids.size() == 2, "two solids: %s" % [ids])
	if ids.size() != 2:
		return
	v.table.visible = false
	v.part.sel.assign(ids.map(func(b: int) -> Dictionary: return {"kind": "face", "body": b, "n": 1, "p": Vector3.ZERO}))
	check(v.part.can("print_side") and v.part.suggestions()[0] == "print_side", "the hand panel has the tool first: %s" % [v.part.suggestions()])
	v.action("print_side")
	await _ready_(v)
	check(ids.all(func(b: int) -> bool: return int(v.part.look(b).get("print_face", 0)) == 1) and v.part.is_print_side(), "the two solids have a print side: %s" % [v.state["solids"]])
	v.exec({"cmd": "undo"})
	check(ids.all(func(b: int) -> bool: return not v.part.look(b).has("print_face")), "one undo step")
	v.part.sel.assign([{"kind": "face", "body": ids[0], "n": 1, "p": Vector3.ZERO}, {"kind": "face", "body": ids[0], "n": 2, "p": Vector3.ZERO}])
	check(not v.part.can("print_side"), "a solid has only one print side")
	v.part.sel.assign([{"kind": "face", "body": ids[1], "n": 1, "p": Vector3.ZERO}])
	v.plate.chosen = true
	v.exchange._which = 1
	var rows: Array = v.exchange.export_rows()[1]
	check(rows[0][0]["text"].begins_with("This solid is larger"), "the large solid: %s" % [rows[0]])
	v.part.sel[0]["body"] = ids[0]
	check(not v.exchange.export_rows()[1][0][0]["text"].begins_with("This solid is larger"), "the small solid")
	v.plate.chosen = false
	v.exchange._which = 0


## The table of a screw hole makes the hole for the thread in the solid below.
func _next_hole(v: Node) -> void:
	v.exec({"cmd": "new"})
	var lid := int(v.exec({"cmd": "feature.add", "type": "box", "op": "new", "x": "40", "y": "40", "z": "5"})["feature"])
	var base := int(v.exec({"cmd": "feature.add", "type": "box", "op": "new", "x": "40", "y": "40", "z": "30", "down": true})["feature"])
	v.exec({"cmd": "sketch.begin", "plane": "XY", "offset": "5"})
	var sk := int(v.state["active_sketch"])
	v.exec({"cmd": "sketch.add", "kind": "point", "points": [[10, 10]]})
	v.exec({"cmd": "sketch.close"})
	v._shown = int(v.exec({"cmd": "feature.add", "type": "hole", "sketch": sk, "body": lid, "screw": "M3", "through": true})["feature"])
	await _ready_(v)
	v._show_table("feature")
	check(v.feature_table.feature_rows()[1].any(func(r: Array) -> bool: return r.any(func(c: Dictionary) -> bool: return c.get("id", "") == "next_hole")), "the row for the solid below: %s" % [v._feature(v._shown)])
	v._on_table("next_hole")
	var f: Dictionary = v.state["features"][-1]
	check(int(f["body"]) == base and f.get("fit", "") == "thread" and int(f["sketch"]) == sk, "the hole for the thread: %s" % f)


## An import goes to the origin, with the selected face at the bottom.
func _origin(v: Node) -> void:
	v.exec({"cmd": "new"})
	v.exec({"cmd": "feature.add", "type": "box", "op": "new", "x": "40", "y": "30", "z": "10", "at": [200, 50, 7]})
	await _ready_(v)
	var path := OS.get_user_data_dir().path_join("origin_test.brep")
	check(v.exec({"cmd": "export", "path": path}).get("ok", false), "the file")
	v.exec({"cmd": "new"})
	var id := int(v.exec({"cmd": "import", "path": path})["feature"])
	await _ready_(v)
	DirAccess.remove_absolute(path)
	check(v.exchange._is_far(id), "the solid is far from the origin")
	v._shown = id
	v._show_table("feature")
	v._on_table("to_zero")
	await _ready_(v)
	var m: Dictionary = v.cad.exec({"cmd": "measure", "body": id})
	check(Vector3(m["min"][0], m["min"][1], m["min"][2]).distance_to(Vector3(-20, -15, 0)) < 1e-3 and not v.exchange._is_far(id), "on the origin: %s" % [m["min"]])
	for n in range(1, 7):
		if absf(float(v.cad.exec({"cmd": "face_info", "body": id, "face": n})["area"]) - 300.0) < 0.01:
			v.part.sel.assign([{"kind": "face", "body": id, "n": n, "p": Vector3.ZERO}])
			break
	check(v.exchange.zero_row(id)[1]["text"] == "The selected face down", "the text of the button")
	v._on_table("to_zero")
	await _ready_(v)
	m = v.cad.exec({"cmd": "measure", "body": id})
	check(absf(m["max"][2] - 40.0) < 1e-3 and absf(m["min"][2]) < 1e-3, "the face is at the bottom: %s" % [m["max"]])


## The table of a fillet that is too large has a button for the largest radius.
func _largest(v: Node) -> void:
	v.exec({"cmd": "new"})
	var id := int(v.exec({"cmd": "feature.add", "type": "box", "op": "new", "x": "30", "y": "20", "z": "10"})["feature"])
	await _ready_(v)
	var edge := int(v.cad.exec({"cmd": "edge_group", "body": id})["edges"][0])
	v._shown = int(v.exec({"cmd": "feature.add", "type": "fillet", "body": id, "edges": [edge], "radius": "40"})["feature"])
	await _ready_(v)
	check(v.feature_table.feature_rows()[1].any(func(r: Array) -> bool: return r[0].get("id", "") == "largest"), "the button: %s" % [v._feature(v._shown)])
	v._show_table("feature")
	v._on_table("largest")
	await _ready_(v)
	check(str(v._feature(v._shown).get("error", "")) == "" and float(v._feature(v._shown)["radius"]) > 5.0, "the largest radius: %s" % [v._feature(v._shown)])


## A fillet with two radii: the row "Type" adds the second radius, and "Change the two ends" exchanges them.
func _two_radii(v: Node) -> void:
	v.exec({"cmd": "new"})
	var id := int(v.exec({"cmd": "feature.add", "type": "box", "op": "new", "x": "30", "y": "20", "z": "10"})["feature"])
	await _ready_(v)
	var edge := int(v.cad.exec({"cmd": "edge_group", "body": id})["edges"][0])
	v._shown = int(v.exec({"cmd": "feature.add", "type": "fillet", "body": id, "edges": [edge], "radius": "2"})["feature"])
	await _ready_(v)
	var names := func() -> Array: return v.feature_table.feature_rows()[1].map(func(r: Array) -> String: return str(r[0].get("text", "")))
	check("Type" in names.call() and not "Change the two ends" in names.call(), "one radius: %s" % [names.call()])
	v._show_table("feature")
	v._on_table("chamfer_type")
	await _ready_(v)
	check(str(v._feature(v._shown).get("radius2", "")) == "2" and "Radius at the other end" in names.call() and "Change the two ends" in names.call(), "two radii: %s %s" % [v._feature(v._shown), names.call()])
	v.exec({"cmd": "feature.edit", "feature": v._shown, "radius2": "4"})
	v._on_table("option:flip")
	await _ready_(v)
	check(v._feature(v._shown).get("flip", false) and str(v._feature(v._shown).get("error", "")) == "", "the ends are exchanged: %s" % [v._feature(v._shown)])
	v._on_table("chamfer_type")
	await _ready_(v)
	check(not v._feature(v._shown).has("radius2") and not v._feature(v._shown).has("flip"), "one radius again: %s" % [v._feature(v._shown)])


## A long history opens at the last feature, and the list moves quickly while the user holds the thumbstick.
func _long_history(v: Node) -> void:
	v.exec({"cmd": "new"})
	for i in 30:
		v.exec({"cmd": "feature.add", "type": "box", "op": "new", "x": "1", "y": "1", "z": "1", "at": [i * 2, 0, 0]})
	v.part.sel.clear()
	v._show_table("files")
	v._show_table("history")
	var names: Array = v.table.items.map(func(c: Dictionary) -> String: return c.get("text", ""))
	check("Box 30" in names and v.table.top == 24, "the last feature is visible: %d" % v.table.top)
	v.exec({"cmd": "history.marker", "feature": int(v.state["features"][9]["id"])})
	v._show_table("history")
	check(v.table.top == 7, "the marker is visible: %d" % v.table.top)
	v._show_table("feature")
	v._show_table("history")
	for i in 4:
		v.table.step(1, 10000 + i * 1000)
	check(v.table.top == 11, "single steps: %d" % v.table.top)
	v.table.top = 0
	for i in 8:
		v.table.step(1, 20000 + i * 160)
	check(v.table.top == 4 + 4 * 3, "quicker after 4 steps: %d" % v.table.top)


## The edges that "Model edges" shows for a face.
func _face_edges(v: Node) -> void:
	v.exec({"cmd": "new"})
	var id := int(v.exec({"cmd": "feature.add", "type": "cylinder", "op": "new", "radius": "5", "height": "8"})["feature"])
	while v.cad.calculating() > 0.0 or not v.part.bodies.has(id):
		v.sync()
		await process_frame
	var n := []
	for f in range(1, 4):
		n.append(v.part.pick.edges_of(id, f).size())
	n.sort()
	check(n == [1, 1, 2], "the edges of the faces of a cylinder: %s" % [n])


## A pattern of a pattern also copies the first shape. Thus there are rows and columns.
func _rows_and_columns(v: Node) -> void:
	v.exec({"cmd": "new"})
	var add := func(c: Dictionary) -> int: return int(v.exec({"cmd": "feature.add"}.merged(c))["feature"])
	var plate: int = add.call({"type": "box", "op": "new", "x": "100", "y": "100", "z": "5"})
	var post: int = add.call({"type": "box", "op": "add", "x": "4", "y": "4", "z": "10", "at": [-40, -40, 5]})
	var row: int = add.call({"type": "linear", "source": post, "axis": "X", "count": "4", "step": "20"})
	v._shown = row
	v._show_table("feature")
	check(v.table.footer.any(func(c: Dictionary) -> bool: return c.get("id", "") == "copy:linear3d"), "the table of a pattern can copy it")
	var way := func() -> String: return str(PartCopy.rows(v._feature(row))[0][1]["text"])
	check(way.call() == "X", "the direction: %s" % way.call())
	v._on_table("pattern_way")
	check(way.call() == "Y" and v._feature(row)["axis"] == "Y", "the next direction: %s" % way.call())
	while v.cad.calculating() > 0.0:
		OS.delay_msec(5)
	v.exec({"cmd": "feature.edit", "feature": row, "axis_body": plate, "axis_edge": 1})
	check(way.call() == "An edge", "the direction of an edge: %s" % way.call())
	v._on_table("pattern_way")
	check(way.call() == "X", "an axis after an edge: %s" % way.call())
	v._on_table("copy:linear3d")
	check(v.part.tool == "linear3d" and v.part.sources == ([post, row] as Array[int]), "the sources: %s" % [v.part.sources])
	var all: Array = v.part.sources.duplicate()
	v.part.cancel()
	add.call({"type": "linear", "sources": all, "axis": "Y", "count": "3", "step": "20"})
	while v.cad.calculating() > 0.0:
		OS.delay_msec(5)
	var r: Dictionary = v.exec({"cmd": "measure", "body": plate})
	check(absf(float(r.get("volume", 0.0)) - (50000.0 + 12 * 160.0)) < 0.01, "12 posts: %s" % [r])
	var solid: int = add.call({"type": "linear", "source": 0, "axis": "Z", "count": "2", "step": "50", "op": "new"})
	while v.cad.calculating() > 0.0:
		OS.delay_msec(5)
	var flip: int = add.call({"type": "mirror", "source": post, "plane_body": plate, "plane_face": 1})
	v._shown = flip
	check(PartCopy.rows(v._feature(flip))[0][1]["text"] == "A face", "the plane of a mirror: %s" % [v._feature(flip)])
	v._on_table("pattern_way")
	check(v._feature(flip).get("plane") == "YZ" and PartCopy.rows(v._feature(flip))[0][1]["text"] == "YZ", "a base plane after a face: %s" % [v._feature(flip)])
	check(not v.PartEditor.can_copy(v._feature(solid)), "a pattern of a full solid has no feature to copy")


## "Delete" of a variable that is in use asks, and then each size gets its value.
func _delete_variable(v: Node) -> void:
	v.exec({"cmd": "new"})
	v.exec({"cmd": "var.set", "name": "w", "expr": "12"})
	var id := int(v.exec({"cmd": "feature.add", "type": "box", "op": "new", "x": "w", "y": "w + 1", "z": "5"})["feature"])
	v._show_table("variables")
	v._on_table("drop:w")
	check(v._table_kind == "message" and v.state["variables"].size() == 1, "a question before the change: %s" % v._table_kind)
	v._on_table("answer:0")
	check(v.state["variables"].is_empty() and v._feature(id)["x"] == "12" and v._feature(id)["y"] == "12 + 1", "the sizes: %s" % [v._feature(id)])
	check(v.table.visible and v._table_kind == "variables", "the variables are visible again")


## The constraints that refuse a new one are red until the sketch changes.
func _against(v: Node) -> void:
	v.exec({"cmd": "new"})
	v.exec({"cmd": "sketch.begin", "plane": "XY"})
	var a := {"geo": int(v.exec({"cmd": "sketch.add", "kind": "line", "points": [[0, 0], [20, 2]]})["ids"][0]), "pos": 0}
	var id := int(v.exec({"cmd": "sketch.constrain", "type": "horizontal", "a": a})["constraint"])
	v.exec({"cmd": "sketch.constrain", "type": "angle", "a": a, "expr": "30"})
	check(v.sketch.view.against == ([id] as Array[int]), "the cause is red: %s" % [v.sketch.view.against])
	v.exec({"cmd": "sketch.unconstrain", "constraint": id})
	check(v.sketch.view.against.is_empty(), "the next change removes the color")
	v.exec({"cmd": "sketch.close"})


## The measurement between two round faces uses the distance between their centres.
func _centers(v: Node) -> void:
	v.exec({"cmd": "new"})
	var at := []
	for x: int in [0, 30]:
		at.append(int(v.exec({"cmd": "feature.add", "type": "cylinder", "op": "new", "radius": "5", "height": "8", "at": [x, 0, 0]})["feature"]))
	await _ready_(v)
	v.part.sel.clear()
	for id: int in at:
		for n in range(1, 4):
			if v.cad.exec({"cmd": "face_info", "body": id, "face": n})["kind"] == "cylinder":
				v.part.sel.append({"kind": "face", "body": id, "n": n, "p": Vector3.ZERO})
	v.part.tool = "select"
	check(v.part.facts().begins_with("From the centre 30") and v.part.facts().contains("shortest distance 20"), "the text: %s" % v.part.facts())
	check(v.part.measured()[0] == "distance" and is_equal_approx(v.part.measured()[1], 30.0), "the variable: %s" % [v.part.measured()])
	v.part.sel.clear()


## The full size of a solid, and the factor of a scale or an import from a real size. A later feature does not change the factor.
func _real_size(v: Node) -> void:
	v.exec({"cmd": "new"})
	var box := int(v.exec({"cmd": "feature.add", "type": "box", "op": "new", "x": "40", "y": "30", "z": "20", "at": [0, 0, 0]})["feature"])
	await _ready_(v)
	v.part.tool = "select"
	v.part.sel.assign([{"kind": "face", "body": box, "n": 1, "p": Vector3.ZERO}])
	check(v.part.facts().contains("size of the solid 40 x 30 x 20 mm"), "the size of the solid: %s" % v.part.facts())
	v.part.sel.clear()
	var path := OS.get_user_data_dir().path_join("real_size.step")
	check(v.cad.exec({"cmd": "export", "path": path}).get("ok", false), "the file for the import")
	var scale := int(v.exec({"cmd": "feature.add", "type": "scale", "body": box, "factor": "1.5"})["feature"])
	v.exec({"cmd": "feature.add", "type": "box", "op": "add", "body": box, "x": "10", "y": "10", "z": "100", "at": [0, 0, 0]})
	await _ready_(v)
	check(v.real_size.size_of(v._feature(scale)).is_equal_approx(Vector3(60, 45, 30)), "the size after the scale: %s" % v.real_size.size_of(v._feature(scale)))
	await _type_size(v, scale, 0, "100")
	check(v._feature(scale)["factor"] == "100 / 40", "the factor: %s" % v._feature(scale)["factor"])
	check(v.real_size.size_of(v._feature(scale)).is_equal_approx(Vector3(100, 75, 50)), "all sizes change")
	v._shown = scale
	v._on_table("each_axis")
	await _ready_(v)
	await _type_size(v, scale, 2, "10 + 20")
	check(v.real_size.size_of(v._feature(scale)).is_equal_approx(Vector3(100, 75, 30)), "only Z changes: %s" % v.real_size.size_of(v._feature(scale)))
	v.exec({"cmd": "new"})
	var got := int(v.exec({"cmd": "import", "path": path, "op": "new"})["feature"])
	await _ready_(v)
	await _type_size(v, got, 1, "15")
	check(v.real_size.size_of(v._feature(got)).is_equal_approx(Vector3(20, 15, 10)), "the import: %s" % v.real_size.size_of(v._feature(got)))
	DirAccess.remove_absolute(path)


func _type_size(v: Node, id: int, axis: int, value: String) -> void:
	v._shown = id
	v._show_table("feature")
	v._on_table("real_size:%d" % axis)
	check(v.keypad.visible, "the size opens the number pad")
	v.keypad.text = value
	v.keypad.key("ok")
	await _ready_(v)


## A text goes to the middle of its face in one step, and one Undo puts it back.
func _center_shapes(v: Node) -> void:
	v.exec({"cmd": "new"})
	var box := int(v.exec({"cmd": "feature.add", "type": "box", "op": "new", "x": "60", "y": "20", "z": "5", "at": [50, 30, 0]})["feature"])
	await _ready_(v)
	var top := 0
	for n in range(1, 7):
		if v.cad.exec({"cmd": "face_info", "body": box, "face": n})["normal"][2] > 0.9:
			top = n
	v.exec({"cmd": "sketch.begin", "body": box, "face": top})
	await _ready_(v)
	var s: Dictionary = preload("res://vr/letters.gd").shape("Yavi")
	var id := int(v.exec({"cmd": "sketch.add", "kind": "text", "text": "Yavi", "outline": s["outline"], "points": [[3, 4], [33, 4]]})["ids"][0])
	v.sketch.selection.assign([{"geo": id, "pos": 0}])
	check("center_shapes" in v.sketch.suggestions(), "the button for a text")
	var before: Vector2 = v.sketch.view.lines[id][0]
	v.action("center_shapes")
	var m: Dictionary = v.cad.exec({"cmd": "sketch.middle", "ids": [id]})
	check(m["face"] and Vector2(m["from"][0], m["from"][1]).distance_to(Vector2(m["to"][0], m["to"][1])) < 1e-3, "the text is in the middle: %s" % m)
	check(is_equal_approx((v.sketch.view.lines[id][1] as Vector2).distance_to(v.sketch.view.lines[id][0]), 30.0), "the size stays")
	check(v.state["undo_name"] == "Centre on face", "the name of the undo step: %s" % v.state.get("undo_name"))
	v.action("undo")
	check((v.sketch.view.lines[id][0] as Vector2).distance_to(before) < 1e-4, "one Undo puts it back")
	v.exec({"cmd": "sketch.close"})


## "Delete" on a selected sketch that a feature uses: the second push deletes the two.
func _delete_sketch(v: Node) -> void:
	v.exec({"cmd": "new"})
	var id := int(v.exec({"cmd": "sketch.begin", "plane": "XY"})["sketch"])
	v.exec({"cmd": "sketch.add", "kind": "rect", "points": [[0, 0], [20, 10]]})
	v.exec({"cmd": "sketch.close"})
	v.exec({"cmd": "feature.add", "type": "pad", "sketch": id, "length": "5"})
	await _ready_(v)
	v.part.sel.assign([{"kind": "sketch", "id": id}])
	check(v.part._selected_sketch() == id, "the sketch is selected")
	v.part.action("delete")
	check(v.state["features"].size() == 2 and v._toast.contains("Push Delete again"), "the first push only tells it: %s" % v._toast)
	v.part.sel.assign([{"kind": "sketch", "id": id}])
	v.part.action("delete")
	check(v.state["features"].is_empty(), "the second push deletes the sketch and its feature")


## The number pad does not take a function for a new variable. A variable can have the name of a function.
func _functions(v: Node) -> void:
	v.exec({"cmd": "new"})
	v.exec({"cmd": "var.set", "name": "width", "expr": "47"})
	v.ask("Number of copies", "3", func(_e: String) -> void: pass, "")
	for q: Array in [["floor(width / 20)", "", 2.0], ["max (width, 50)", "", 50.0], ["max * 2", "max", null], ["sin(30) + wall", "wall", null]]:
		v.keypad.enter(q[0], true)
		check(", ".join(v.keypad.unknown()) == q[1], "the unknown names in %s: %s" % [q[0], v.keypad.unknown()])
		check(v.keypad._ok == (q[2] != null) and (q[2] == null or v.keypad._info.contains(str(int(q[2])))), "the value of %s: %s" % [q[0], v.keypad._info])
	v.keypad.cancel()


## An export asks about hidden solids. A box has 12 triangles, and an STL file has 84 bytes and 50 bytes for each triangle.
func _hidden_export(v: Node) -> void:
	v.exec({"cmd": "new"})
	var ids := []
	for x: int in [0, 50]:
		ids.append(int(v.exec({"cmd": "feature.add", "type": "box", "op": "new", "x": "10", "y": "10", "z": "10", "at": [x, 0, 0]})["feature"]))
	await _ready_(v)   # The core hides only a solid that it has calculated.
	check(v.exec({"cmd": "solid.set", "body": ids[1], "hidden": true}).get("ok", false), "hide the second solid")
	await _ready_(v)
	v.part.sel.clear()
	v.part_files._file = "hidden_export"
	var path: String = v.part_files._path("hidden_export.stl")
	for q: Array in [[0, 84 + 50 * 12], [1, 84 + 50 * 24]]:
		DirAccess.remove_absolute(path)
		v.exchange._export("stl")
		check(not FileAccess.file_exists(path) and v.questions._message["title"] == "1 solid is hidden", "the question comes before the file")
		v._on_table("answer:%d" % q[0])
		check(FileAccess.get_file_as_bytes(path).size() == q[1], "the size of the file: %d" % FileAccess.get_file_as_bytes(path).size())
	DirAccess.remove_absolute(path)
	v.exchange._which = 2
	v.exchange._export("stl")
	v._on_table("answer:0")
	var made: Array = v.exchange._exported.keys().filter(func(f: String) -> bool: return f.begins_with("hidden_export_"))
	check(made.size() == 1, "one file for the visible solid: %s" % [made])
	for f: String in made:
		DirAccess.remove_absolute(v.part_files._path(f))
	v.exec({"cmd": "solid.set", "body": ids[1], "hidden": false})
	v.exchange._which = 0
	v.exchange._export("stl")
	check(FileAccess.file_exists(path), "no question without a hidden solid")
	DirAccess.remove_absolute(path)
	v.part_files._file = ""


## An operator as the first key continues with the present size. A digit or "-" replaces it.
func _operators(v: Node) -> void:
	for q: Array in [["20", "+5", "20+5"], ["20", "*2", "20*2"], ["10+5", "/3", "(10+5)/3"], ["10 + 5", "+1", "10 + 5+1"], ["20", "-5", "-5"], ["20", "7", "7"], ["", "+5", "+5"]]:
		v.ask("Length", q[0], func(_e: String) -> void: pass)
		for c: String in q[1]:
			v.keypad.key("k:" + c)
		check(v.keypad.text == q[2], "%s, then %s: %s" % [q[0], q[1], v.keypad.text])
		v.keypad.cancel()


## The repeat of a held button, and the end of the Undo steps
func _repeat(v: Node) -> void:
	var r := preload("res://vr/repeat.gd").new()
	var n := 0
	for i in 21:   # 2.1 s: the first repeat after 0.6 s, then each 0.25 s
		n += int(r.due(true, 0.1))
	check(n >= 5 and n <= 7, "the number of repeats: %d" % n)
	check(not r.due(false, 1.0) and not r.due(true, 0.1), "a new push starts again")
	v.exec({"cmd": "new"})
	v.exec({"cmd": "var.set", "name": "a", "expr": "1"})
	check(v._has_step("undo") and not v._has_step("redo"), "one more step back, and none forward")
	v.action("undo")
	check(v._has_step("redo"), "one step forward")


## The app keeps the file from before this session, and a part that the user deletes.
func _older(v: Node) -> void:
	var names := func() -> Array: return v.part_files._files().map(func(f: Dictionary) -> String: return f["name"])
	var text := func(n: String) -> String: return FileAccess.get_file_as_string(v.part_files._path(n + ".vrcad"))
	var clean := func() -> void:
		for n: String in ["keep_part", "keep_part_2"]:
			DirAccess.remove_absolute(v.part_files._path(n + ".vrcad"))
		for q: Dictionary in v.older.all("keep_part"):
			DirAccess.remove_absolute(v.older._folder().path_join(q["file"]))
		v.part_files._file = ""
	clean.call()
	v.exec({"cmd": "new"})
	v.exec({"cmd": "var.set", "name": "size", "expr": "101"})
	v.part_files._save_as("keep_part")
	v.older._done.clear()   # A new session
	for s: String in ["102", "103"]:
		v.exec({"cmd": "var.set", "name": "size", "expr": s})
		v.part_files._save()
	check(v.older.all("keep_part").size() == 1, "one version for two saves: %s" % [v.older.all("keep_part")])
	v.part_files._shown_file = "keep_part"
	v._show_table("file", false)
	v._on_table("get_back:" + v.older.all("keep_part")[0]["file"])
	check(text.call("keep_part_2").contains("101") and text.call("keep_part").contains("103"), "the older version is a new file: %s" % [names.call()])
	v.part_files._delete_file("keep_part")
	check(not "keep_part" in names.call(), "the part is deleted")
	v._show_table("older", false)
	var l: Array = v.older.all("keep_part").filter(func(q: Dictionary) -> bool: return FileAccess.get_file_as_string(v.older._folder().path_join(q["file"])).contains("103"))
	check(l.size() == 1, "the deleted part is in the list: %s" % [v.older.all("keep_part")])
	if l.size() == 1:
		check(v.older.get_back(l[0]["file"]) == "keep_part" and text.call("keep_part").contains("103"), "the deleted part has its name again")
	for i in 5:   # More than three versions: three stay.
		DirAccess.copy_absolute(v.part_files._path("keep_part.vrcad"), v.older._folder().path_join("keep_part~%d.vrcad" % (1000 + i)))
	v.older._clean()
	check(v.older.all("keep_part").size() == 3, "three versions: %d" % v.older.all("keep_part").size())
	clean.call()


func _ready_solids(v: Node) -> void:
	while v.cad.calculating() > 0.0:
		await process_frame
	await process_frame


## "Join" and "Subtract" use the selected solids.
func _selected_solids(v: Node) -> void:
	var boxes := func() -> Array[int]:
		v.exec({"cmd": "new"})
		var l: Array[int] = []
		for i in 3:
			l.append(int(v.exec({"cmd": "feature.add", "type": "box", "op": "new", "x": "10", "y": "10", "z": "10", "at": [i * 8, 0, 0]})["feature"]))
		return l
	var pick := func(l: Array) -> void:
		v.part.sel.assign(l.map(func(b: int) -> Dictionary: return {"kind": "face", "body": b, "n": 6, "p": Vector3.ZERO}))
	var b: Array[int] = boxes.call()
	await _ready_solids(v)
	pick.call([b[1], b[0]])
	check("join" in v.part.suggestions() and "subtract" in v.part.suggestions() and v.part.suggestions().size() <= 7, "two solids: %s" % [v.part.suggestions()])
	v.part.action("subtract")
	check(v.part.data.get("body") == b[1] and v.part.data.get("body2") == b[0] and v.part.want() == "clearance", "the first selected solid stays: %s" % [v.part.data])
	v.part.cancel()
	v.keypad.visible = false
	pick.call(b)
	check("join" in v.part.suggestions() and not "subtract" in v.part.suggestions(), "three solids: %s" % [v.part.suggestions()])
	v.part.action("join")
	await _ready_solids(v)
	check(v.part.bodies.keys() == [b[0]] and v.part.tool == "select", "one solid: %s" % [v.part.bodies.keys()])
	v.exec({"cmd": "undo"})
	await _ready_solids(v)
	check(v.part.bodies.size() == 3, "one Undo step for all: %s" % [v.part.bodies.keys()])
	pick.call([b[0], b[1]])
	v.part.action("join")
	await _ready_solids(v)
	check(v.part.bodies.size() == 2, "two solids are one solid: %s" % [v.part.bodies.keys()])
	pick.call([b[0]])
	v.part.action("join")
	check(v.part.want() == "body2" and v.part.data["body"] == b[0], "one selected solid is the first one")
	v.part.cancel()


## The table of a split, a mirror and a pattern can select a new plane or axis in the model.
func _new_plane(v: Node) -> void:
	v.exec({"cmd": "new"})
	var add := func(c: Dictionary) -> int: return int(v.exec({"cmd": "feature.add"}.merged(c))["feature"])
	var box: int = add.call({"type": "box", "op": "new", "x": "40", "y": "20", "z": "10"})
	var cut: int = add.call({"type": "split", "body": box, "plane": "YZ", "distance": "5"})
	await _ready_solids(v)
	v._shown = cut
	v._show_table("feature", false)
	v._on_table("pattern_pick:")
	check(v.part.tool == "edit_plane" and v.part.prompt().begins_with("Select plane: "), "the tool starts: %s, %s" % [v.part.tool, v.part.prompt()])
	await _ready_solids(v)
	check(v.part.bodies.size() == 1, "the model shows the solid before the split")
	var top := 0
	for n in range(1, 7):
		if absf(float(v.exec({"cmd": "face_info", "body": box, "face": n})["normal"][2]) - 1.0) < 0.01:
			top = n
	v.part._take({"kind": "face", "body": box, "n": top, "p": Vector3.ZERO})
	await _ready_solids(v)
	var f: Dictionary = v._feature(cut)
	check(f.get("plane_face", false) and v.part.tool == "select" and str(f.get("error", "")) == "" and v.part.bodies.size() == 2, "the top face divides the solid: %s, %s" % [f, v.part.bodies.keys()])
	check(absf(v.part.bodies[box]["mesh"].get_aabb().size.z - 5.0) < 0.01, "the cut is in the middle: %s" % [v.part.bodies[box]["mesh"].get_aabb()])
	v._on_table("pattern_way:")
	check(v._feature(cut).get("plane") == "XY" and PartCopy.rows(v._feature(cut))[0][1]["text"] == "XY", "a base plane after a face: %s" % [v._feature(cut)])
	v.exec({"cmd": "feature.delete", "feature": cut})
	var row: int = add.call({"type": "linear", "source": 0, "axis": "X", "count": "2", "step": "50", "op": "new"})
	await _ready_solids(v)
	v._shown = row
	v._on_table("pattern_pick:")
	await _ready_solids(v)
	check(v.part.tool == "edit_axis" and v.part.want() == "axis", "the axis of a pattern: %s" % v.part.tool)
	v.part._take({"kind": "edge", "body": box, "n": 1, "p": Vector3.ZERO})
	await _ready_solids(v)
	check(v._feature(row).has("axis_body") and v.part.tool == "select" and str(v._feature(row).get("error", "")) == "", "an edge gives the direction: %s" % [v._feature(row)])


## A line pattern with a second direction, and a copy that the user leaves out
func _rows(v: Node) -> void:
	v.exec({"cmd": "new"})
	var add := func(c: Dictionary) -> int: return int(v.exec({"cmd": "feature.add"}.merged(c))["feature"])
	var box: int = add.call({"type": "box", "op": "new", "x": "100", "y": "60", "z": "5"})
	var hole: int = add.call({"type": "cylinder", "op": "cut", "body": box, "radius": "2", "height": "5", "at": [-40, -20, 0]})
	var row: int = add.call({"type": "linear", "source": hole, "axis": "X", "count": "3", "step": "20"})
	await _ready_solids(v)
	v._shown = row
	v._show_table("feature")
	v._on_table("row_way")
	await _ready_solids(v)
	check(v._feature(row)["count2"] == "2" and v._feature(row)["step2"] == "20" and PartCopies.rows(v._feature(row))[0][1]["text"] == "Right angle", "the second direction: %s" % [v._feature(row)])
	v._on_table("leave_out")
	check(v.part.tool == "leave_out" and v.part.copies.copies.size() == 5, "the copies: %s" % [v.part.copies.copies])
	var at: int = v.part.copies.find(Vector3(-20, 0, 200), Vector3.FORWARD)
	check(at >= 0 and v.part.copies.copies[at]["index"] == [1, 1], "the copy below the pointer: %d" % at)
	v.part.copies.turn(at)
	await _ready_solids(v)
	check(v.part.tool == "leave_out" and v._feature(row)["skip"] == [[1, 1]], "one copy is out: %s" % [v._feature(row)])
	v.part.copies._read()
	check(v.part.copies.copies[at]["off"], "the list shows it")
	v.exec({"cmd": "feature.edit", "feature": row, "count": "2"})
	await _ready_solids(v)
	v.part.copies._read()
	v.part.copies.turn(v.part.copies.find(Vector3(-20, 0, 200), Vector3.FORWARD))
	await _ready_solids(v)
	check(not v._feature(row).has("skip"), "it is back: %s" % [v._feature(row)])
	v.part.next()
	check(v.part.tool == "select", "A ends the tool")
	v._shown = row
	for way: String in ["Y", "Z", "None"]:
		v._on_table("row_way")
		check(PartCopies.rows(v._feature(row))[0][1]["text"] == way, "the next direction: %s" % [v._feature(row)])
	v._on_table("row_pick")
	await _ready_solids(v)
	check(v.part.tool == "edit_axis", "select the second direction")
	v.part._take({"kind": "axis", "axis": "Y", "p": Vector3.ZERO})
	await _ready_solids(v)
	check(v._feature(row).get("axis2") == "Y" and v._feature(row)["axis"] == "X" and v.part.tool == "select", "the axis Y: %s" % [v._feature(row)])


## "Delete" in the table of the solids. Its features also go away.
func _delete_solid(v: Node) -> void:
	v.exec({"cmd": "new"})
	var add := func(c: Dictionary) -> int: return int(v.exec({"cmd": "feature.add"}.merged(c))["feature"])
	var a: int = add.call({"type": "box", "op": "new", "x": "10", "y": "10", "z": "10"})
	var b: int = add.call({"type": "box", "op": "new", "x": "10", "y": "10", "z": "10", "at": [30, 0, 0]})
	await _ready_solids(v)
	add.call({"type": "fillet", "body": a, "edges": [1], "radius": "1"})
	await _ready_solids(v)
	v.exec({"cmd": "solid.set", "body": b, "print_face": 1})
	v._show_table("solids", false)
	for r: Array in v.solid_table.solid_rows()[1].slice(0, 2):
		var w := 0.0
		for c: Dictionary in r:
			w += c["w"]
		check(absf(w - 1.0) < 0.001, "the width of a row: %s" % w)
	v._on_table("bdelete:%d" % a)
	await _ready_solids(v)
	check(v.part.bodies.keys() == [b] and v.state["features"].size() == 1, "one solid stays: %s" % [v.part.bodies.keys()])
	v._on_table("bdelete:%d" % b)
	await _ready_solids(v)
	check(v.part.bodies.is_empty(), "the last solid goes away")


## "Joint" with a selected face makes the joint immediately if there is only one other solid.
func _joint_of_selection(v: Node) -> void:
	v.exec({"cmd": "new"})
	var a := int(v.exec({"cmd": "feature.add", "type": "box", "op": "new", "x": "10", "y": "10", "z": "10"})["feature"])
	var b := int(v.exec({"cmd": "feature.add", "type": "box", "op": "new", "x": "10", "y": "10", "z": "10", "at": [0, 0, 10]})["feature"])
	await _ready_solids(v)
	v.part.sel.assign([{"kind": "face", "body": b, "n": 1, "p": Vector3.ZERO}])
	v.action("joint")
	var all: Array = v.state["joints"]
	check(v.joint.active and all.size() == 1 and int(all[0]["body"]) == b and int(all[0]["to"]) == a and v._table_kind == "joint", "a joint from the selection: %s" % [all])
	v.joint.finish()


## The history with a filter. The part has two boxes.
func _find(v: Node) -> void:
	var second := int(v.state["features"][1]["id"])
	v.exec({"cmd": "feature.rename", "feature": second, "name": "Lid"})
	var features := func() -> Array: return v.history_table.history_rows()[1].filter(func(r: Array) -> bool: return str(r[0].get("id", "")).begins_with("fname:"))
	v.history_table.find = "lid"
	check(features.call().size() == 1 and features.call()[0][0]["id"] == "fname:%d" % second, "find by the name")
	v.history_table.find = "BOX"
	check(features.call().size() == 2, "find by the type")
	v._show_table("history")
	v._on_table("find_all")
	check(features.call().size() == 2 and v.history_table.find == "", "all rows")
	v.history_table.find = "x"
	v.action("history")
	check(v.history_table.find == "", "the history opens without a filter")
	v.action("find_feature")
	check(v.keypad.visible, "the letter pad opens")
	v.keypad.cancel()


## "Apart" uses the two solids of the joint test. The part does not change.
func _apart(v: Node) -> void:
	var before: String = JSON.stringify(v.state["features"])
	v.action("apart")
	check(v.apart.active and v.added_mode() == v.apart and v.mode_name() != "", "the solids apart")
	while not v.apart.calculate(10.0):
		pass
	check(v.apart.ways.size() == 2 and v.apart.bounds().size.length() > v.part.bounds().size.length(), "the view has all solids")
	v.action("apart_home")
	check(v.apart.goal == 0.0 and not v.apart.can("apart_home") and v.apart.can("apart_open"), "put back")
	v.action("apart_value")
	v.keypad.enter("150", true)
	v.keypad.key("ok")
	check(is_equal_approx(v.apart.goal, 1.5), "the distance in percent: %s" % v.apart.goal)
	v.action("apart_done")
	check(not v.apart.active and v.apart._nodes.is_empty() and JSON.stringify(v.state["features"]) == before, "the part is the same")


## "Insert part" with a selected flat face: the origin of the saved part goes to the middle of the face, and its Z axis points away from it.
func _insert_on_face(v: Node) -> void:
	var file: String = v.part_files._path("inserted_part.vrcad")
	v.exec({"cmd": "new"})
	v.exec({"cmd": "feature.add", "type": "box", "op": "new", "x": "2", "y": "4", "z": "10"})
	await _ready_solids(v)
	v.exec({"cmd": "save", "path": file})
	v.exec({"cmd": "new"})
	var a := int(v.exec({"cmd": "feature.add", "type": "box", "op": "new", "x": "30", "y": "20", "z": "12", "at": [5, 0, 0]})["feature"])
	await _ready_solids(v)
	for n in range(1, 7):
		var r: Dictionary = v.cad.exec({"cmd": "face_info", "body": a, "face": n})
		var z := Vector3(r["normal"][0], r["normal"][1], r["normal"][2])
		var at := Vector3(r["origin"][0], r["origin"][1], r["origin"][2])
		v.part.sel.assign([{"kind": "face", "body": a, "n": n, "p": at}])
		v._show_table("parts", false)
		v.exchange._import("inserted_part.vrcad")
		await _ready_solids(v)
		var id := int(v.state["features"].back()["id"])
		var box: AABB = v.part.bodies[id]["mesh"].get_aabb()
		check(id != a and (box.get_center() - at - z * 5.0).length() < 0.01 and absf(absf(box.size.dot(z)) - 10.0) < 0.01, "a part on face %d: %s" % [n, box])
		v.exec({"cmd": "undo"})
		await _ready_solids(v)
	DirAccess.remove_absolute(file)


## "Examine fit": a button makes space for an overlap, and then for a gap that is too small.
func _space_for_fit(v: Node) -> void:
	v.exec({"cmd": "new"})
	var a := int(v.exec({"cmd": "feature.add", "type": "box", "op": "new", "x": "30", "y": "30", "z": "10"})["feature"])
	var b := int(v.exec({"cmd": "feature.add", "type": "cylinder", "op": "new", "radius": "5", "height": "20", "at": [0, 0, 4]})["feature"])
	await _ready_solids(v)
	var done := func() -> void:
		for i in 300:
			await process_frame
			v.fits.update()
			if not v.fits.running():
				return
			OS.delay_msec(10)
	v.fits.gap = "0"
	v.action("fit_check")
	await done.call()
	check(v.fits.pairs().size() == 1 and v.fits.pairs()[0]["kind"] == "overlap", "an overlap: %s" % [v.fits.pairs()])
	v._on_table("fit_pair:0")
	for r: Array in v.fits.fit_rows()[1]:
		var w := 0.0
		for c: Dictionary in r:
			w += c["w"]
		check(absf(w - 1.0) < 0.001, "the width of a row: %s" % w)
	var k := "a" if int(v.fits.pairs()[0]["a"]) == a else "b"
	v.last_gap = "0.2"
	v._on_table("fit_space:" + k)
	await _ready_solids(v)
	await done.call()
	check(v.part.bodies.keys() == [a, b] and v.fits.pairs().is_empty() and v.state["features"].back()["clearance"] == "0.2", "space: %s" % [v.fits.pairs()])
	v.fits.gap = "0.3"
	await process_frame
	await done.call()
	check(v.fits.pairs().size() == 1 and v.fits.pairs()[0]["kind"] == "gap", "a small gap: %s" % [v.fits.pairs()])
	v._on_table("fit_pair:0")
	v._on_table("fit_space:" + k)
	await _ready_solids(v)
	await done.call()
	check(v.fits.pairs().is_empty(), "the gap is sufficient: %s" % [v.fits.pairs()])
	v.fits.gap = "0"
	v.fits.end()


## The table of a bolt changes its nut. A nut of a different bolt does not change.
func _nut_of_bolt(v: Node) -> void:
	v.exec({"cmd": "new"})
	var ids := []
	for x in 2:
		var d := {"cmd": "feature.add", "type": "bolt", "op": "new", "at": [60 * x, 0, 0], "diameter": "6", "length": "10", "clearance": "(0.2) / 2"}
		ids.append(int(v.exec(d)["feature"]))
		ids.append(int(v.exec(v.part.BoltTool.nut_for(d))["feature"]))
	await _ready_solids(v)
	v._shown = ids[0]
	check(v.part.BoltTool.nut_change(v.state["features"], ids[0]).is_empty(), "the nut fits")
	v.exec({"cmd": "feature.edit", "feature": ids[0], "diameter": "10", "pitch": "1.25", "left": true})
	await _ready_solids(v)
	v._show_table("feature", false)
	v._on_table("nut_fit")
	await _ready_solids(v)
	var nut: Dictionary = v._feature(ids[1])
	check(nut["diameter"] == "10" and nut["pitch"] == "1.25" and nut["left"] and str(nut["at"][0]).ends_with("2.5 * (10)") and str(nut.get("error", "")) == "", "the nut changes: %s" % [nut])
	check(v._feature(ids[3])["diameter"] == "6" and v.part.BoltTool.nut_change(v.state["features"], ids[0]).is_empty(), "the other nut stays")
	v.exec({"cmd": "feature.edit", "feature": ids[0], "pitch": "", "left": false})
	v._on_table("nut_fit")
	await _ready_solids(v)
	check(not v._feature(ids[1]).get("left", false) and str(v._feature(ids[1]).get("pitch", "")) == "", "the usual pitch: %s" % [v._feature(ids[1])])


## After a copy to Download, one push makes the same export and copies it.
func _export_again(v: Node) -> void:
	v.exec({"cmd": "new"})
	v.exec({"cmd": "feature.add", "type": "box", "op": "new", "x": "10", "y": "10", "z": "10"})
	await _ready_solids(v)
	var was: String = v.transfer.folder
	v.transfer.folder = v.part_files._path("test_download")
	v.part_files._file = "again_part"
	var here: String = v.part_files._path("again_part.stl")
	var there: String = v.transfer.folder.path_join("again_part.stl")
	DirAccess.remove_absolute(here)
	var has := func() -> bool: return v.exchange.export_rows()[1].any(func(r: Array) -> bool: return r.any(func(c: Dictionary) -> bool: return c.get("id", "") == "again"))
	check(not has.call(), "no button before the first export")
	v._on_table("export:stl")
	check(not FileAccess.file_exists(there), "the app asks before the first copy")
	v._on_table("answer:0")
	while v.transfer.busy:
		await process_frame
	check(FileAccess.file_exists(there) and has.call(), "the file is in Download")
	DirAccess.remove_absolute(there)
	v._on_table("again:")
	while v.transfer.busy:
		await process_frame
	check(FileAccess.file_exists(there), "one push makes and copies the file")
	for p: String in [here, there, v.transfer.folder]:
		DirAccess.remove_absolute(p)
	v.transfer.folder = was
	v.part_files._file = ""


## "Move solid" with a selected solid, two movements in one feature, and turns of 90 degrees.
func _move_again(v: Node) -> void:
	v.exec({"cmd": "new"})
	var box := int(v.exec({"cmd": "feature.add", "type": "box", "op": "new", "x": "10", "y": "20", "z": "30"})["feature"])
	await _ready_solids(v)
	v.part.action("move_solid")
	check("push A" in v.part.prompt(), "the instruction: %s" % v.part.prompt())
	v.part.next()
	var last := func() -> Dictionary: return v.state["features"][-1]
	check(last.call()["type"] == "transform" and last.call()["dx"] == "0" and v._shown == int(last.call()["id"]) and v.table.visible, "the table opens: %s" % [last.call()])
	await _ready_solids(v)
	v.part.action("move_solid")
	v.part._take({"kind": "at", "body": box, "p": Vector3(1, 2, 3)})
	v.part._take({"kind": "at", "body": 0, "p": Vector3(6, 2, 0), "top": false})
	check(v.state["features"].size() == 2 and last.call()["dx"] == "5" and last.call()["dz"] == "-3", "the same feature moves: %s" % [last.call()])
	v.exec({"cmd": "feature.edit", "feature": last.call()["id"], "dx": "2*4"})
	await _ready_solids(v)
	v.part.action("move_solid")
	v.part._take({"kind": "at", "body": box, "p": Vector3.ZERO})
	v.part._take({"kind": "at", "body": 0, "p": Vector3(1, 0, 0), "top": false})
	await _ready_solids(v)
	check(last.call()["dx"] == "(2*4)+1" and absf(v.part.bodies[box]["mesh"].get_aabb().get_center().x - 9.0) < 0.01, "a calculation stays: %s" % [last.call()])
	v._shown = int(last.call()["id"])
	v._show_table("feature", false)
	for q: Array in [[0, Vector3(10, 30, 20)], [1, Vector3(20, 30, 10)], [2, Vector3(30, 20, 10)]]:   # Each turn is about an axis of the room.
		v._on_table("quarter:%d" % q[0])
		await _ready_solids(v)
		check((v.part.bodies[box]["mesh"].get_aabb().size - q[1]).length() < 0.01, "a turn: %s, %s" % [v.part.bodies[box]["mesh"].get_aabb().size, last.call()])
	var b := Basis.IDENTITY
	var f := {}
	for i: int in [0, 1, 0, 2, 2, 1, 0, 1]:
		f = v.QuarterTurn.turned(f, i)
		var d := Vector3.ZERO
		d[i] = 1.0
		b = Basis(d, PI / 2) * b
		var m := Basis(Vector3.BACK, deg_to_rad(float(f["rz"]))) * Basis(Vector3.UP, deg_to_rad(float(f["ry"]))) * Basis(Vector3.RIGHT, deg_to_rad(float(f["rx"])))
		check(m.is_equal_approx(b), "the sequence of turns: %s" % [f])


## The section view goes through the axis of a selected hole, or of two holes.
func _section_hole(v: Node) -> void:
	v.exec({"cmd": "new"})
	var box := int(v.exec({"cmd": "feature.add", "type": "box", "op": "new", "x": "60", "y": "40", "z": "10"})["feature"])
	for p: Array in [[-20, -7, 0], [13, 8, 0]]:
		v.exec({"cmd": "feature.add", "type": "cylinder", "op": "cut", "radius": "3", "height": "10", "at": p})
	await _ready_solids(v)
	var holes: Array = []
	for n in range(1, 9):
		if str(v.exec({"cmd": "face_info", "body": box, "face": n}).get("kind", "")) == "cylinder":
			holes.append({"kind": "face", "body": box, "n": n, "p": Vector3.ZERO})
	check(holes.size() == 2, "two holes")
	var spots := [Vector3(-20, -7, 0), Vector3(13, 8, 0)]
	for i in 2:
		v.part.sel.assign([holes[i]])
		v.action("section")
		var near: float = minf(absf((spots[0] - v.section.at).dot(v.section.normal)), absf((spots[1] - v.section.at).dot(v.section.normal)))
		check(v.section.on and not v.section.moving and near < 1e-4 and absf(v.section.normal.z) < 1e-4, "through the axis: %s, %s" % [v.section.at, v.section.normal])
		v.action("section")
		check(not v.section.on, "the same tool removes the plane")
	v.part.sel.assign(holes)
	v.action("section")
	check(spots.all(func(p: Vector3) -> bool: return absf((p - v.section.at).dot(v.section.normal)) < 1e-4) and not v.section.moving, "through two axes: %s, %s" % [v.section.at, v.section.normal])
	v.action("section")
	v.part.sel.assign([{"kind": "face", "body": box, "n": 1, "p": Vector3.ZERO}])
	v.action("section")
	check(v.section.on and v.section.moving, "without a round element, the hand moves the plane")
	v.section.moving = false
	v.part.sel.clear()
	check(v.part.suggestions().has("section_type"), "the hand panel has the types of the cut")
	for name_: String in ["Corner of two planes", "Corner of three planes", "Box", "One plane"]:
		v.action("section_type")
		v.section.update()
		check(v.section.name_of() == name_, "the next type is %s" % name_)
	v.part.sel.assign([{"kind": "face", "body": box, "n": 1, "p": Vector3.ZERO}])
	v.action("section_whole")
	v.section.update()
	check(v.section.whole.has(box) and v.part.display._whole_edges.mesh != null and v.part.bodies[box]["node"].material_override is StandardMaterial3D, "a solid without a cut")
	v.action("surface_check")
	v.surface.update()
	check(v.surface.on and not v.surface._shown, "the section view hides the colors of the surface")
	v.action("section_move")
	check(v.section.moving, "the cut moves again")
	v.section.stop()
	v.section.update()
	check(v.part.display._whole_edges.mesh == null, "all solids are normal after the end")
	v.surface.update()
	check(v.part.bodies[box]["node"].material_override == v.surface._mat and v.surface.kind == v.surface.STRIPES, "stripes")
	v.action("surface_type")
	check(v.surface.kind == v.surface.CURVATURE and v.surface.text({"body": box, "tri": 0}) != "", "curvature")
	var flat := range(1, 9).filter(func(n: int) -> bool: return v.exec({"cmd": "face_info", "body": box, "face": n}).get("planar", false))
	v.part.sel.assign([{"kind": "face", "body": box, "n": flat[0], "p": Vector3.ZERO}])
	v.action("surface_way")
	var n3: Array = v.exec({"cmd": "face_info", "body": box, "face": flat[0]})["normal"]
	var to := Vector3(n3[0], n3[1], n3[2])
	check(v.surface.kind == v.surface.ANGLE and v.surface.way.is_equal_approx(to), "the direction for the angle")
	v.action("surface_angle")
	v.keypad.enter("5", true)
	v.keypad.key("ok")
	check(v.surface.limit == 5.0, "the smallest angle")
	v.action("surface_check")
	v.surface.update()
	check(not v.surface.on and v.part.bodies[box]["node"].material_override is StandardMaterial3D, "the normal colors")
	check(not v.section.through([[Vector3.ZERO, Vector3.RIGHT], [Vector3.ONE, Vector3.UP]], Vector3.BACK), "two axes that are not parallel")
