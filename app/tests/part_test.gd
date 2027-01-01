# SPDX-License-Identifier: LGPL-2.1-or-later
## Makes complete parts with the VrCad node, from the first sketch to the export, and compares the volumes with calculated values.
## Run: godot --headless --path app -s res://tests/part_test.gd
extends SceneTree

const DIR := "user://part_test"
## Bugs that have an open issue. They do not stop the test. Remove the number here when the bug is corrected.
const KNOWN: Array[int] = []

var cad: Node
var fails := 0
var count := 0
var known := {}      # Issue number to true if a check of this bug failed.


func _initialize() -> void:
	create_timer(120.0).timeout.connect(func() -> void:
		print("FAIL: the test did not complete in 120 seconds")
		quit(1))
	run.call_deferred()


func run() -> void:
	if not ClassDB.can_instantiate("VrCad"):
		print("FAIL: the core library is not loaded. Build it, then run: godot --headless --path app --import")
		quit(1)
		return
	var args := OS.get_cmdline_user_args()
	if args.size() == 2 and args[0] == "damaged":
		load_damaged(args[1])
		return
	DirAccess.make_dir_recursive_absolute(DIR)
	for t: String in ["bracket", "flange", "shaft", "enclosure", "pipe", "two_solids", "plate_with_holes", "undo_all", "files", "variables",
			"incorrect_input", "large_change", "overlap", "same_shape", "ellipse", "text", "other_files", "svg", "picture", "panel_row", "loft_hole", "thick_shell", "history_order", "quick_changes", "damaged_file"]:
		if cad != null:
			cad.free()
		cad = ClassDB.instantiate("VrCad")
		root.add_child(cad)
		call("t_" + t)
	for f in DirAccess.get_files_at(DIR):
		DirAccess.remove_absolute(DIR.path_join(f))
	DirAccess.remove_absolute(DIR)
	for n: int in KNOWN:
		print("Issue #%d: %s" % [n, "the bug is still there" if known.get(n, false) else "all checks pass. If the bug is corrected, remove the number from KNOWN."])
	print("part_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)


# --- Tools for the tests ---

func check(ok: bool, what: String, issue: int = 0) -> void:
	count += 1
	if ok:
		return
	if issue in KNOWN:
		known[issue] = true
		return
	fails += 1
	print("FAIL: ", what)


func near(a: float, b: float, what: String, issue: int = 0, tolerance: float = 0.01) -> void:
	check(absf(a - b) <= tolerance, "%s is %f, correct %f" % [what, a, b], issue)


func ex(cmd: String, fields: Dictionary = {}) -> Dictionary:
	var c := fields.duplicate()
	c["cmd"] = cmd
	return cad.exec(c)


func ok(cmd: String, fields: Dictionary = {}) -> Dictionary:
	var r := ex(cmd, fields)
	check(r.ok, "%s %s: %s" % [cmd, fields, r.get("error", "")])
	return r


func path(f: String) -> String:
	return ProjectSettings.globalize_path(DIR.path_join(f))


## An export waits for the calculation of the solids.
func wait() -> void:
	ex("export_stl", {"path": path("wait.stl")})


func volume(body: int = 0) -> float:
	wait()
	var r := ex("measure", {"body": body} if body else {})
	return r.get("volume", 0.0)


func errors() -> Array:
	wait()
	return cad.get_state().features.filter(func(f: Dictionary) -> bool: return f.error != "").map(func(f: Dictionary) -> String: return "%s: %s" % [f.name, f.error])


func no_errors(what: String) -> void:
	var e := errors()
	check(e.is_empty(), "%s: %s" % [what, e])


func variable(name: String, expr: String) -> Dictionary:
	return ex("var.set", {"name": name, "expr": expr})


func feature(type: String, fields: Dictionary) -> int:
	fields["type"] = type
	return ok("feature.add", fields).get("feature", 0)


func sketch(fields: Dictionary = {"plane": "XY"}) -> int:
	return ok("sketch.begin", fields).get("sketch", 0)


func shape(kind: String, points: Array, more: Dictionary = {}) -> Array:
	more.merge({"kind": kind, "points": points})
	return ok("sketch.add", more).get("ids", [])


func constrain(type: String, a: Array, b: Array = [], expr: String = "") -> void:
	var c := {"type": type, "a": {"geo": a[0], "pos": a[1]}}
	if not b.is_empty():
		c["b"] = {"geo": b[0], "pos": b[1]}
	if expr != "":
		c["expr"] = expr
	ok("sketch.constrain", c)


## The flat face with this normal that is the farthest in the direction of the normal, or the one at the distance h.
func face(body: int, normal: Vector3, h: float = INF) -> int:
	wait()
	var best := 0
	var far := -INF
	for i in range(1, 200):
		var f := ex("face_info", {"body": body, "face": i})
		if not f.ok:
			break
		var n := Vector3(f.normal[0], f.normal[1], f.normal[2])
		var d := Vector3(f.origin[0], f.origin[1], f.origin[2]).dot(normal)
		if not f.planar or n.dot(normal) < 0.9999 or (h != INF and absf(d - h) > 1e-3):
			continue
		if d > far:
			far = d
			best = i
	check(best > 0, "a face in the direction %s" % normal)
	return best


## Edges of a body that the function accepts.
func edges(body: int, accept: Callable) -> Array:
	wait()
	var out := []
	for i in range(1, 500):
		var e := ex("edge_info", {"body": body, "edge": i})
		if not e.ok:
			break
		if accept.call(e):
			out.append(i)
	return out


## Lines through the points. Each line starts at the end of the line before it. The first line starts at the origin.
func outline(points: Array) -> Array:
	var ids := []
	for i in points.size():
		var from := {"geo": ids[-1], "pos": 2, "kind": 1} if i > 0 else {"geo": -1, "pos": 1, "kind": 1}
		var to: Variant = {"geo": ids[0], "pos": 1, "kind": 1} if i == points.size() - 1 else null
		ids.append(shape("line", [points[i], points[(i + 1) % points.size()]], {"refs": [from, to]})[0])
	return ids


func data() -> String:
	var s: Dictionary = cad.get_state()
	return var_to_str([s.features, s.sketches, s.variables])


# --- Parts ---

## An L-shaped bracket with four countersunk holes and a fillet. The variables w, t and h give the sizes.
func bracket() -> int:
	variable("w", "60")
	variable("t", "6")
	variable("h", "w * 2 / 3")
	var s := sketch({"plane": "XZ"})
	var l := outline([[0, 0], [60, 0], [60, 6], [6, 6], [6, 40], [0, 40]])
	constrain("distance", [l[0], 0], [], "w")
	constrain("distance", [l[1], 0], [], "t")
	constrain("distance", [l[5], 0], [], "h")
	constrain("equal", [l[1], 0], [l[4], 0])
	check(cad.get_state().sketches[str(s)].dof == 0, "the sketch of the bracket has no freedom")
	return feature("pad", {"sketch": s, "length": "40", "symmetric": true})


func t_bracket() -> void:
	var pad := bracket()
	near(volume(), 22560.0, "bracket")
	sketch({"body": pad, "face": face(pad, Vector3.BACK, 6.0)})
	for p: Array in [[0, 10], [0, -10], [18, 10], [18, -10]]:
		shape("point", [p])
	var s: int = cad.get_state().active_sketch
	feature("hole", {"sketch": s, "diameter": "5", "through": true, "head_diameter": "9", "head_depth": "2", "countersink": true})
	var head := PI * 2.0 / 3.0 * (4.5 * 4.5 + 4.5 * 2.5 + 2.5 * 2.5)
	near(volume(), 22560.0 - 4.0 * (head + PI * 6.25 * 4.0), "bracket with holes")
	var v := volume()
	feature("fillet", {"body": pad, "radius": "t / 2", "edges": edges(pad, func(e: Dictionary) -> bool:
		return absf(e.length - 40.0) < 1e-3 and absf(e.middle[0] - 6.0) < 1e-3 and absf(e.middle[2] - 6.0) < 1e-3)})
	near(volume(), v + 40.0 * 9.0 * (1.0 - PI / 4.0), "bracket with a fillet")
	no_errors("bracket")


## A round flange. The number of holes is a variable.
func t_flange() -> void:
	variable("n", "6")
	var s := sketch({"plane": "XZ"})
	shape("rect", [[10, 0], [40, 8]])
	var f := feature("revolve", {"sketch": s, "axis": -2})
	near(volume(), PI * 1500.0 * 8.0, "ring")
	var top := sketch({"body": f, "face": face(f, Vector3.BACK)})
	shape("point", [[30, 0]])
	var h := feature("hole", {"sketch": top, "diameter": "6", "through": true})
	feature("polar", {"source": h, "axis": "Z", "count": "n"})
	for n: int in [6, 8, 12, 2, 6]:
		variable("n", str(n))
		near(volume(), PI * (12000.0 - n * 9.0 * 8.0), "flange with %d holes" % n)
	no_errors("flange")


func t_shaft() -> void:
	var s := sketch({"plane": "XZ"})
	shape("rect", [[0, 0], [10, 50]])
	feature("revolve", {"sketch": s, "axis": -2, "angle": "360"})
	s = sketch({"plane": "XZ"})
	shape("rect", [[8, 20], [12, 23]])
	var g := feature("groove", {"sketch": s, "axis": -2})
	near(volume(), PI * (5000.0 - 36.0 * 3.0), "shaft with a groove")
	ok("feature.edit", {"feature": g, "angle": "180"})
	near(volume(), PI * (5000.0 - 18.0 * 3.0), "shaft with a half groove")


## A box with round corners and thin walls.
func enclosure() -> int:
	variable("L", "80")
	variable("wall", "2")
	var s := sketch()
	var r := shape("rect_center", [[0, 0], [40, 25]], {"refs": [{"geo": -1, "pos": 1, "kind": 1}, null]})
	constrain("distance", [r[0], 0], [], "L")
	constrain("distance", [r[1], 0], [], "L * 5 / 8")
	var p := feature("pad", {"sketch": s, "length": "30"})
	feature("fillet", {"body": p, "radius": "6", "edges": edges(p, func(e: Dictionary) -> bool: return absf(e.middle[2] - 15.0) < 1e-3)})
	feature("shell", {"body": p, "faces": [face(p, Vector3.BACK)], "thickness": "wall"})
	return p


func enclosure_volume(l: float, wall: float) -> float:
	var area := func(a: float, b: float, r: float) -> float: return a * b - (4.0 - PI) * r * r
	return area.call(l, l * 0.625, 6.0) * 30.0 - area.call(l - 2.0 * wall, l * 0.625 - 2.0 * wall, 6.0 - wall) * (30.0 - wall)


func t_enclosure() -> void:
	enclosure()
	for q: Array in [[80, 2], [120, 2], [120, 1], [60, 3], [300, 2], [80, 2]]:
		variable("L", str(q[0]))
		wait()
		variable("wall", str(q[1]))
		near(volume(), enclosure_volume(q[0], q[1]), "box with the length %d and the wall %d" % q, 0, 0.1)
		no_errors("box")


func t_pipe() -> void:
	var s := sketch()
	shape("circle", [[0, 0]], {"radius": "5"})
	shape("circle", [[0, 0]], {"radius": "4"})
	var p := sketch({"plane": "XZ"})
	shape("line", [[0, 0], [0, 30]])
	shape("arc_center", [[20, 30], [20, 50], [0, 30]])
	shape("line", [[20, 50], [50, 50]])
	feature("sweep", {"sketch": s, "path": p})
	near(volume(), PI * 9.0 * (60.0 + 10.0 * PI), "pipe", 0, 0.1)
	no_errors("pipe")


func t_two_solids() -> void:
	var a := feature("box", {"x": "20", "y": "20", "z": "20", "op": "new"})
	var b := feature("box", {"x": "20", "y": "20", "z": "20", "op": "new", "at": [10, 0, 0]})
	var s := sketch({"body": a, "face": face(a, Vector3.BACK)})
	shape("circle", [[-5, 0]], {"radius": "3"})
	feature("pocket", {"sketch": s, "length": "5", "body": a})
	near(volume(a), 8000.0 - PI * 45.0, "first solid")
	near(volume(b), 8000.0, "second solid")
	var j := feature("boolean", {"op": "add", "body": a, "body2": b})
	near(volume(), 12000.0 - PI * 45.0, "two solids after Join", 0, 0.1)
	check(cad.get_state().bodies.size() == 1, "one solid stays after Join")
	ok("feature.edit", {"feature": j, "op": "intersect"})
	near(volume(), 4000.0, "common part of two solids", 0, 30.0)


## A pattern of 80 holes. This also examines the triangles of the STL file.
func t_plate_with_holes() -> void:
	var b := feature("box", {"x": "200", "y": "200", "z": "5"})
	var s := sketch({"body": b, "face": face(b, Vector3.BACK)})
	for i in 8:
		shape("point", [[-70 + 20 * i, -90]])
	var h := feature("hole", {"sketch": s, "diameter": "6", "through": true})
	feature("linear", {"source": h, "axis": "Y", "count": "10", "step": "20"})
	near(volume(), 200000.0 - 80.0 * 45.0 * PI, "plate with 80 holes", 0, 0.1)
	no_errors("plate")
	ok("export_stl", {"path": path("plate.stl")})
	var f := FileAccess.open(path("plate.stl"), FileAccess.READ)
	f.seek(80)
	var n := f.get_32()
	check(f.get_length() == 84 + 50 * n, "length of the STL file")
	var open := {}
	var v := 0.0
	for i in n:
		f.seek(84 + 50 * i + 12)
		var q: Array[Vector3] = []
		for k in 3:
			q.append(Vector3(f.get_float(), f.get_float(), f.get_float()))
		v += q[0].dot(q[1].cross(q[2])) / 6.0
		for k in 3:
			var x := str(q[k].snappedf(0.001))
			var y := str(q[(k + 1) % 3].snappedf(0.001))
			if x == y:
				continue
			if open.get(y + x, 0) > 0:
				open[y + x] -= 1
			else:
				open[x + y] = open.get(x + y, 0) + 1
	near(v, volume(), "volume of the STL file", 0, 60.0)
	check(open.values().all(func(k: int) -> bool: return k == 0), "the STL file has no open edges")


# --- Undo, files and variables ---

func t_undo_all() -> void:
	var steps := [["var.set", {"name": "w", "expr": "50"}], ["sketch.begin", {"plane": "XY"}],
		["sketch.add", {"kind": "rect_center", "points": [[0, 0], [25, 15]], "refs": [{"geo": -1, "pos": 1, "kind": 1}, null]}],
		["sketch.constrain", {"type": "distance", "a": {"geo": 1, "pos": 0}, "expr": "w"}],
		["sketch.add", {"kind": "slot", "points": [[-15, 0], [-8, 0]], "radius": "2"}],
		["feature.add", {"type": "pad", "sketch": 1, "length": "w / 5"}], ["feature.add", {"type": "box", "x": "5", "y": "5", "z": "30", "at": [0, -10, 0]}],
		["feature.rename", {"feature": 2, "name": "Käfer \"x\""}], ["feature.suppress", {"feature": 3, "on": true}], ["feature.suppress", {"feature": 3, "on": false}],
		["var.rename", {"name": "w", "new_name": "width"}], ["feature.edit", {"feature": 2, "length": "width / 4"}],
		["feature.move", {"feature": 3, "before": 1}], ["feature.delete", {"feature": 3}], ["var.set", {"name": "width", "expr": "70"}]]
	wait()
	var states := [[data(), volume()]]
	for s: Array in steps:
		if s[0] == "feature.add" and s[1]["type"] == "pad":   # To close a sketch is not an undo step.
			ok("sketch.close")
			states[-1] = [data(), volume()]
		ok(s[0], s[1])
		var v := volume()
		states.append([data(), v])
	for i in range(steps.size() - 1, -1, -1):
		ok("undo")
		near(volume(), states[i][1], "volume after undo of " + steps[i][0])
		check(data() == states[i][0], "undo of %s gives the data from before" % steps[i][0])
	check(not ex("undo").ok, "there is nothing more to undo")
	for i in steps.size():
		ok("redo")
		near(volume(), states[i + 1][1], "volume after redo of " + steps[i][0])
		check(data() == states[i + 1][0], "redo of %s gives the data from after" % steps[i][0])


func t_files() -> void:
	bracket()
	var v := volume()
	var d := data()
	ok("save", {"path": path("ü part.vrcad")})
	for k: String in ["stl", "step", "3mf"]:
		ok("export_" + k, {"path": path("a." + k)})
		check(FileAccess.get_file_as_bytes(path("a." + k)).size() > 500, "file " + k)
	check(FileAccess.get_file_as_string(path("a.step")).count("MANIFOLD_SOLID_BREP") == 1, "the STEP file has one solid")
	ok("new")
	check(not ex("export_stl", {"path": path("b.stl")}).ok, "there is no export without a solid")
	ok("load", {"path": path("ü part.vrcad")})
	near(volume(), v, "volume after load")
	check(data() == d, "the data is the same after load")
	ok("undo")
	check(cad.get_state().features.is_empty(), "undo of load")


func t_variables() -> void:
	variable("a", "10")
	variable("b", "a * 2")
	var f := feature("box", {"x": "b", "y": "5", "z": "5"})
	check(not ex("var.delete", {"name": "a"}).ok, "a variable that is in use stays")
	check(not ex("var.rename", {"name": "a", "new_name": "b"}).ok, "two variables cannot have the same name")
	check(not variable("a", "b").ok, "a loop is an error")
	ok("var.rename", {"name": "b", "new_name": "size"})
	check(cad.get_state().features[0].x == "size", "a new name also changes the feature")
	near(volume(), 500.0, "box with a variable")
	variable("a", "-1")
	check(errors().size() == 1, "a negative size is an error")
	variable("a", "3")
	near(volume(), 150.0, "the box is correct again")
	ok("feature.delete", {"feature": f})
	ok("var.delete", {"name": "size"})


func t_incorrect_input() -> void:
	var b := feature("box", {"x": "20", "y": "20", "z": "20"})
	wait()
	var d := data()
	for c: Array in [["feature.add", {"type": "box", "x": "", "y": "1", "z": "1"}], ["feature.add", {"type": "box", "x": "abc", "y": "1", "z": "1"}],
			["feature.add", {"type": "cylinder", "radius": "5"}], ["feature.add", {"type": "fillet", "body": b, "edges": [999], "radius": "1"}],
			["feature.add", {"type": "fillet", "body": b, "edges": [], "radius": "1"}], ["feature.add", {"type": "polar", "source": 999, "count": "3"}],
			["feature.add", {"type": "pad", "sketch": 77, "length": "5"}], ["feature.edit", {"feature": b, "x": "1/0"}], ["feature.edit", {"feature": 99, "x": "1"}],
			["feature.delete", {"feature": 99}], ["feature.rename", {"feature": b, "name": ""}], ["var.set", {"name": "1a", "expr": "1"}], ["var.set", {"name": "a", "expr": ""}],
			["sketch.begin", {"plane": "AB"}], ["sketch.begin", {"body": b, "face": 99}], ["sketch.add", {"kind": "line", "points": [[0, 0], [1, 1]]}],
			["save", {"path": "/no_folder/a.vrcad"}], ["load", {"path": "/no_folder/a.vrcad"}], ["export_step", {"path": "/no_folder/a.step"}], ["no_command", {}]]:
		var r := ex(c[0], c[1])
		check(not r.ok and str(r.get("error", "")) != "", "%s %s gives an error with a text" % c)
		check(data() == d, "%s %s does not change the part" % c)
	near(volume(), 8000.0, "the box after incorrect commands")
	# These commands are accepted. The feature then shows an error, and the solid stays.
	for c: Dictionary in [{"type": "box", "x": "-5", "y": "1", "z": "1"}, {"type": "sphere", "radius": "0"}, {"type": "fillet", "body": b, "edges": [1], "radius": "50"},
			{"type": "torus", "radius": "5", "radius2": "6"}, {"type": "box", "x": "500", "y": "500", "z": "500", "op": "cut"}, {"type": "linear", "source": b, "axis": "X", "count": "1", "step": "5"}]:
		ok("feature.add", c)
		check(errors().size() == 1, "%s shows an error" % c)
		near(volume(), 8000.0, "the box after %s" % c)
		ok("undo")


# --- Bugs from the issues ---

func t_large_change() -> void:
	bracket()
	for w: float in [45, 30, 80, 200, 20, 60]:
		variable("w", str(w))
		near(volume(), 40.0 * (w * 6.0 + (w * 2.0 / 3.0 - 6.0) * 6.0), "bracket with w = %s" % w, 68)


func t_overlap() -> void:
	var s := sketch()
	shape("rect", [[0, 0], [10, 10]])
	shape("rect", [[5, 5], [15, 15]])
	feature("pad", {"sketch": s, "length": "1"})
	near(volume(), 175.0, "two boxes that overlap", 69)


func t_same_shape() -> void:
	for kind: String in ["rect", "circle"]:
		ok("new")
		var s := sketch()
		for i in 2:
			shape(kind, [[0, 0], [10, 0 if kind == "circle" else 10]])
		feature("pad", {"sketch": s, "length": "1"})
		near(volume(), PI * 100.0 if kind == "circle" else 100.0, "the same %s two times" % kind, 135)


func t_ellipse() -> void:
	variable("a", "15")
	var s := sketch()
	shape("rect", [[-40, -40], [40, 40]])
	var e: int = shape("ellipse", [[0, 0], [20, 0], [0, 10]])[0]
	constrain("distance", [e, 3], [e, 1], "a")
	constrain("distance", [e, 3], [e, 2], "a / 3")
	feature("pad", {"sketch": s, "length": "10"})
	near(volume(), 64000.0 - PI * 750.0, "plate with an elliptical hole")
	variable("a", "30")
	near(volume(), 64000.0 - PI * 3000.0, "plate with a larger elliptical hole")
	check(not variable("a", "0").ok, "an ellipse without a size gives an error")
	near(volume(), 64000.0 - PI * 3000.0, "the plate stays after the error")


func t_text() -> void:
	var b := feature("box", {"x": "60", "y": "60", "z": "10"})
	var s := sketch({"body": b, "face": face(b, Vector3.BACK)})
	var letter := [[[0, 0], [1, 0], [1, 1], [0, 1]], [[0.25, 0.25], [0.75, 0.25], [0.75, 0.75], [0.25, 0.75]]]
	var g: int = shape("text", [[0, 0], [10, 0]], {"text": "O", "outline": letter})[0]
	constrain("distance", [g, 0], [], "20")
	ok("sketch.close")
	feature("pocket", {"sketch": s, "length": "1"})
	near(volume(), 36000.0 - 300.0, "engraving")


## The two solids of the part must come back from each file, also with a different scale.
func t_other_files() -> void:
	feature("box", {"x": "30", "y": "20", "z": "10"})
	feature("cylinder", {"radius": "4", "height": "40", "op": "cut"})
	feature("cylinder", {"radius": "5", "height": "8", "at": [40, 0, 0], "op": "new"})
	wait()
	for f: String in ["step", "iges", "brep", "3mf", "stl", "obj", "ply"]:
		ok("export", {"path": path("part." + f)})
	var v := 6000.0 + PI * (200.0 - 160.0)
	for f: String in ["step", "iges", "brep", "3mf", "stl", "obj", "ply"]:
		ok("new")
		var i: int = ok("import", {"path": path("part." + f)}).get("feature", 0)
		var mesh := f in ["3mf", "stl", "obj", "ply"]   # Triangles are not exact on a round face.
		near(volume(), v, "import of " + f, 0, 2.0 if mesh else 0.01)
		DirAccess.remove_absolute(path("part." + f))   # The document must keep the solid.
		ok("feature.edit", {"feature": i, "scale": "2"})
		near(volume(), v * 8.0, "import of %s, two times larger" % f, 0, 16.0 if mesh else 0.1)
		no_errors("import of " + f)


## A drawing as one shape and as separate lines
func t_svg() -> void:
	var f := FileAccess.open(path("logo.svg"), FileAccess.WRITE)
	f.store_string('<svg width="40mm" viewBox="0 0 40 20"><path d="M0 0h40v20h-40z"/><circle cx="20" cy="10" r="5"/></svg>')
	f.close()
	check(load("res://vr/transfer.gd").type_of(path("logo.svg")) == "svg", "the type of a file without a name")
	for one: bool in [true, false]:
		ok("new")
		var r := ok("import", {"path": path("logo.svg"), "shape": one})
		check(r["ids"].size() == (1 if one else 5), "parts of the drawing: %s" % [r["ids"]])
		if one:
			ok("sketch.constrain", {"type": "distance", "a": {"geo": r["ids"][0], "pos": 0}, "expr": "80"})   # The width
		ok("sketch.close")
		feature("pad", {"sketch": r["sketch"], "length": "2"})
		near(volume(), (800.0 - PI * 25.0) * 2.0 * (4.0 if one else 1.0), "the pad of a drawing", 0, 0.5)
		no_errors("svg")


## Only the parts of the interface that the display of a picture uses
class Shell extends Node:
	var state := {}
	var cad: Node
	var part: Shell
	var sketches := {}


## A picture on the sketch plane: from the file to the display
func t_picture() -> void:
	var type: GDScript = load("res://vr/sketch_picture.gd")
	var i := Image.create(3000, 1500, false, Image.FORMAT_RGB8)
	i.fill(Color.RED)
	i.save_jpg(path("photo.jpg"))
	i.save_webp(path("photo.webp"))
	var clear := Image.create(50, 100, false, Image.FORMAT_RGBA8)
	clear.fill(Color(0, 1, 0, 0.5))
	clear.save_png(path("plan.png"))
	for f: String in ["photo.jpg", "photo.webp", "plan.png"]:
		check(load("res://vr/transfer.gd").type_of(path(f)) == f.get_extension(), "the type of " + f)
	var photo: Dictionary = type.read(path("photo.jpg"))
	check(photo["width"] == 2048 and photo["height"] == 1024, "a large picture becomes smaller: %d x %d" % [photo["width"], photo["height"]])
	check(type.read(path("logo.svg.jpg")).is_empty(), "a file that does not exist")
	var plan: Dictionary = type.read(path("plan.png"))
	var back: Image = type.image_of(plan["data"])
	check(back != null and back.get_size() == Vector2i(50, 100) and absf(back.get_pixel(20, 20).a - 0.5) < 0.05, "a picture with transparent areas")
	check(type.image_of("QUJD") == null, "data that is not a picture")

	var id := sketch({"plane": "XY"})
	ok("picture.set", type.command(id, photo, {}))
	var ui := Shell.new()
	ui.cad = cad
	ui.part = Shell.new()
	ui.part.sketches[id] = Node3D.new()
	var shown: RefCounted = type.new()
	shown.ui = ui
	ui.state = cad.get_state()
	shown.load_state(ui.state)
	var node: MeshInstance3D = ui.part.sketches[id].get_child(0)
	check(node.visible and (node.mesh as QuadMesh).size == Vector2(100, 50), "the display of the picture: %s" % (node.mesh as QuadMesh).size)
	ok("picture.fit", {"how": "size", "a": [0, 0], "b": [10, 0], "distance": "20"})
	ui.state = cad.get_state()
	ok("picture.set", type.command(id, plan, shown.of(id)))   # A different file keeps the width.
	ok("picture.set", {"strength": 0.25, "angle": 90.0})
	ui.state = cad.get_state()
	shown.load_state(ui.state)
	check((node.mesh as QuadMesh).size == Vector2(200, 400) and node.material_override.albedo_texture.get_width() == 50, "a different file: %s" % (node.mesh as QuadMesh).size)
	check(is_equal_approx(node.material_override.albedo_color.a, 0.25) and node.basis.x.is_equal_approx(Vector3.UP), "the strength and the direction")
	ok("picture.delete")
	ui.state = cad.get_state()
	shown.load_state(ui.state)
	check(node.is_queued_for_deletion() and shown.of(id).is_empty(), "the picture is gone")
	ui.part.sketches[id].free()
	ui.part.free()
	ui.free()


## The hand panel keeps "Shell" when "My tools" already has the other tools of the face (#278).
func t_panel_row() -> void:
	var editor: GDScript = load("res://vr/part_editor.gd")
	var mine: Array = load("res://vr/my_tools.gd").START["part"]
	var face: Array[String] = ["new_sketch", "hole", "shell", "edit_feature", "edit_sketch", "copy_feature", "hide_feature", "delete", "taper"]
	var row: Array = editor.PartOffers.fit_row(face, mine)
	check("shell" in row and not "new_sketch" in row and row.size() == 7, "the row for a face: %s" % [row])
	var few: Array[String] = ["new_sketch", "hole", "shell"]
	check(editor.PartOffers.fit_row(few, mine) == few, "a short row stays")
	var drawing: Array[String] = ["pad", "pocket", "hole", "revolve", "areas", "edit_sketch", "delete", "change_plane", "copy_sketch"]
	check("pad" in editor.PartOffers.fit_row(drawing, mine), "a sketch keeps Pad, because the lesson uses it")


func t_loft_hole() -> void:
	var ids := []
	for z: String in ["0", "20"]:
		ids.append(sketch({"plane": "XY", "offset": z}))
		shape("circle", [[0, 0]], {"radius": "10"})
		shape("circle", [[0, 0]], {"radius": "4"})
	feature("loft", {"sketch": ids[0], "sketch2": ids[1]})
	near(volume(), PI * 1680.0, "loft with a hole", 70)


func t_thick_shell() -> void:
	var b := feature("box", {"x": "20", "y": "20", "z": "20"})
	var s := feature("shell", {"body": b, "faces": [face(b, Vector3.BACK)], "thickness": "2"})
	near(volume(), 8000.0 - 16.0 * 16.0 * 18.0, "shell")
	for t: String in ["10", "11"]:
		ok("feature.edit", {"feature": s, "thickness": t})
		check(errors().size() == 1, "a wall of %s in a box of 20 shows an error" % t, 72)


func t_history_order() -> void:
	var a := feature("box", {"x": "10", "y": "10", "z": "10"})
	var h := feature("cylinder", {"radius": "2", "height": "50", "at": [0, 0, -10], "op": "cut"})
	var b := feature("box", {"x": "5", "y": "5", "z": "5", "at": [50, 0, 0], "op": "new"})
	near(volume(a), 1000.0 - 40.0 * PI, "box with a hole")
	ok("feature.move", {"feature": b, "before": h})
	near(volume(a), 1000.0 - 40.0 * PI, "box with a hole after a move in the history", 67)


func t_quick_changes() -> void:
	enclosure()
	wait()
	for i in 10:
		variable("L", str(90 + i * 5))
		OS.delay_msec(i)
		variable("L", "%d + 0" % (90 + i * 5))
		near(volume(), enclosure_volume(90 + i * 5, 2), "box after two changes with %d ms between them" % i, 75, 0.1)


func t_damaged_file() -> void:
	feature("box", {"x": "5", "y": "5", "z": "5"})
	ok("save", {"path": path("good.vrcad")})
	var good := FileAccess.get_file_as_string(path("good.vrcad"))
	var d := data()
	for t: String in ["", "{", "[]", "null", "{}", '{"format":"vrcad"}', good.left(100), good.replace('"box"', '"bo"')]:
		store(path("bad.vrcad"), t)
		check(not ex("load", {"path": path("bad.vrcad")}).ok, "a damaged file gives an error: " + t.left(40))
		check(data() == d, "a damaged file does not change the part: " + t.left(40))
	# These files can stop the program, at a time that is different in each run. Thus a second process loads them.
	for p: Variant in [null, [], "text"]:
		var bad: Dictionary = JSON.parse_string(good)
		bad["features"][0]["p"] = p
		store(path("bad.vrcad"), JSON.stringify(bad))
		var out := []
		var code := OS.execute(OS.get_executable_path(), ["--headless", "--path", ProjectSettings.globalize_path("res://"), "-s", "res://tests/part_test.gd", "--", "damaged", path("bad.vrcad")], out, true)
		check(code == 0 and "load refused" in "".join(out), "a file with p = %s gives an error and does not stop the program (exit code %d)" % [JSON.stringify(p), code], 71)


func store(file: String, text: String) -> void:
	var f := FileAccess.open(file, FileAccess.WRITE)
	f.store_string(text)
	f.close()


## The second process of t_damaged_file().
func load_damaged(file: String) -> void:
	cad = ClassDB.instantiate("VrCad")
	root.add_child(cad)
	var r := ex("load", {"path": file})
	cad.get_state()
	ex("export_stl", {"path": file + ".stl"})   # Waits for the calculation.
	print("load accepted" if r.ok else "load refused")
	quit(1 if r.ok else 0)
