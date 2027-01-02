# SPDX-License-Identifier: LGPL-2.1-or-later
## Starts each tool for solids, gives it elements and sizes, and compares the features with the file part_tools.json.
## It calls the functions directly, with the core. It does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/part_tools_test.gd
## After a correct change of a tool, write the file again: add "-- --write". Then examine the differences in the file.
## "-- --log <file>" writes all steps with the instructions and the elements. Use it to compare two versions.
## "-- --part 0/3" does only each third tool.
extends SceneTree

const FILE := "res://tests/part_tools.json"
## Lines for the function that finds an element: a point of the line, and its direction
const LINES := [
	[[20, 15, 300], [0, 0, -1]], [[70, 10, 300], [0, 0, -1]], [[10, -50, 300], [0, 0, -1]], [[10, -100, 300], [0, 0, -1]], [[20, 60, 300], [0, 0, -1]],
	[[300, 15, 10], [-1, 0, 0]], [[20, -300, 10], [0, 1, 0]], [[40.2, 15, 300], [0, 0, -1]], [[40, 30, 300], [0, 0, -1]], [[0, 0, 300], [0, 0, -1]], [[40, 0, 300], [0, 0, -1]],
	[[-10, -10, 300], [0, 0, -1]], [[0, -50, 300], [0, 0, -1]], [[120, 0, 300], [0, 0, -1]], [[130, 0, 300], [0, 0, -1]], [[200, 200, 200], [-1, -1, -1]], [[15, 200, 10], [0, -1, 0]],
	[[86, -50, 300], [0, 0, -1]], [[95, -50, 300], [0, 0, -1]], [[35, -75, 300], [0, 0, -1]], [[-300, 15, 10], [1, 0, 0]], [[35, -50, 300], [0, 0, -1]],
]

var v: Node
var part: Variant
var log_: Array[String] = []
var ids := {}


func _initialize() -> void:
	run.call_deferred()


func ex(c: Dictionary) -> Dictionary:
	var r: Dictionary = v.exec(c)
	if not r.get("ok", false):
		print("FAIL: %s: %s" % [c, r])
		quit(1)
	return r


func settle() -> void:
	for i in 600:
		await process_frame
		if v.cad.calculating() == 0:
			break
	await process_frame
	await process_frame


func sketch(plane: Dictionary, parts: Array) -> int:
	var id := int(ex({"cmd": "sketch.begin"}.merged(plane))["sketch"])
	for p: Dictionary in parts:
		ex({"cmd": "sketch.add"}.merged(p))
	ex({"cmd": "sketch.close"})
	return id


func scene() -> void:
	v.exec({"cmd": "new"})
	ids = {"box": int(ex({"cmd": "feature.add", "type": "box", "x": "40", "y": "30", "z": "20", "at": [20, 15, 0], "op": "new"})["feature"])}
	ids["second"] = int(ex({"cmd": "feature.add", "type": "box", "x": "20", "y": "20", "z": "30", "at": [70, 10, 0], "op": "new"})["feature"])
	ids["round"] = int(ex({"cmd": "feature.add", "type": "cylinder", "radius": "10", "height": "25", "at": [120, 0, 0], "op": "new"})["feature"])
	ids["shape"] = sketch({"plane": "XY"}, [{"kind": "rect", "points": [[0, -60], [20, -45]]}])
	ids["line"] = sketch({"plane": "XY"}, [{"kind": "line", "points": [[0, -100], [40, -100]]}])
	ids["points"] = sketch({"plane": "XY"}, [{"kind": "point", "points": [[10, 60]]}, {"kind": "point", "points": [[20, 60]]}, {"kind": "point", "points": [[40, 70]]}])
	ids["upper"] = sketch({"plane": "XY", "offset": "40"}, [{"kind": "circle", "points": [[35, -52]], "radius": "6"}])
	await settle()


## A text with rounded numbers. The numbers of two computers can have a small difference.
static func text(x: Variant) -> String:
	if x is Dictionary:
		var l := (x as Dictionary).keys().map(func(k: Variant) -> String: return "%s: %s" % [k, text(x[k])])
		l.sort()
		return "{%s}" % ", ".join(l)
	if x is Array or x is PackedVector3Array or x is PackedInt32Array:
		return "[%s]" % ", ".join(Array(x).map(text))
	if x is Vector3:
		return "(%s, %s, %s)" % [text(x.x), text(x.y), text(x.z)]
	if x is float:
		return str(snappedf(x, 0.01) + 0.0)
	return str(x) if not x is Object else (x as Object).get_class()


static func key(h: Dictionary) -> String:
	return "%s %s %s %s %s" % [h["kind"], h.get("body", ""), h.get("n", ""), h.get("id", ""), h.get("geo", h.get("axis", h.get("plane", text(h.get("p", "")) if h["kind"] in ["at", "corner"] else "")))]


## Does all steps of the open tool. Gives the questions for sizes.
func steps(taken: Dictionary) -> Array:
	var asked := []
	for i in 16:
		await settle()
		var w: String = part.want()
		log_.append("  %s | %s | %s" % [w, part.prompt(), v._toast])
		if v.keypad.visible:
			var question := "%s = %s" % [v.keypad.title, v.keypad.text]
			asked.append(question)
			v.keypad.key("ok")
			if v.keypad.visible and question == "%s = %s" % [v.keypad.title, v.keypad.text]:
				v.keypad.cancel()
				asked.append("not accepted")
				break
			continue
		if w == "":
			break
		if w == "way":
			for p: Vector3 in [Vector3(0, 100, 0), Vector3(40, 100, 0), Vector3(40, 140, 0)]:
				part.pipe.take(part.PipeTool.at(p).merged({"kind": "pipe"}), Vector3.ZERO, Vector3.RIGHT)
			part.next()
			continue
		if w == "pull":
			part.length = 12.0
			part._pull_done("12")
			continue
		if w == "fill" and "Depth" in str(asked[-1]):
			part._finish()   # The trigger
			break
		if w == "pin" or w == "fill" or w == "place?":
			part.next()
			continue
		var found: Variant = null
		for l: Array in LINES:
			var h: Variant = part.pick._find(Vector3(l[0][0], l[0][1], l[0][2]), Vector3(l[1][0], l[1][1], l[1][2]).normalized())
			log_.append("    %s %s" % [l, text(h) if h != null else "-"])
			if found == null and h != null and not taken.has(key(h)) and (not part.changing() or not w in ["edge?", "face?"] or h["body"] == part.data["body"]):
				found = h
		if found != null:
			taken[key(found)] = true
			part.hover = found
			part.preview._draw(Vector3(20, 15, 300), Vector3.FORWARD, Vector3(0, 0, 300))
			log_.append("    drawn: %s %s" % [[part.preview._over, part.preview._face_mesh].map(func(m: ArrayMesh) -> Array: return [m.get_surface_count(), text(m.get_aabb().position), text(m.get_aabb().size), range(m.get_surface_count()).map(func(i: int) -> int: return hash(m.surface_get_arrays(i)))]), part.preview._ghost.visible])
			part._click()
		if w.ends_with("?") and part.want() == w and (w != "sketches?" or part.picks.size() > 1 or found == null) or found == null:
			part.next()
			if part.want() == w and found == null and not v.keypad.visible:
				asked.append("stopped at " + w)
				break
		if v.table.visible and v._table_kind == "message":
			asked.append("question: " + v._message["title"])
			v.table.visible = false
			break
	part.cancel()
	v.keypad.visible = false
	v.table.visible = false
	return asked


## A feature without the values that the core calculates
static func sent(f: Dictionary) -> String:
	var c := f.duplicate(true)
	for k: String in ["face_count", "mesh_id", "error"]:
		c.erase(k)
	return text(c)


func result(before: Dictionary, asked: Array, id: int) -> Dictionary:
	await settle()
	var l := []
	for f: Dictionary in v.state["features"]:
		if before.get(int(f["id"]), "") != sent(f) or f["id"] == id:
			l.append(sent(f))
			if f["type"] in part.EDITS:   # The state does not have the edges and the faces.
				var c: Dictionary = v.cad.exec({"cmd": "feature.show_before", "feature": f["id"]})
				l.append(text({"body": c.get("body", 0), "edges": c.get("edges", []), "faces": c.get("faces", []), "path_edges": c.get("path_edges", [])}))
				v.cad.exec({"cmd": "feature.show_before", "feature": 0})
	return {"asked": asked, "features": l}


func one(t: String, id := 0) -> Dictionary:
	await scene()
	if t.begins_with("edit_"):
		match t:
			"edit_edges":
				id = int(ex({"cmd": "feature.add", "type": "fillet", "body": ids["box"], "edges": [1], "radius": "2"})["feature"])
			"edit_faces":
				id = int(ex({"cmd": "feature.add", "type": "shell", "body": ids["box"], "faces": [6], "thickness": "2"})["feature"])
			"edit_body":
				id = int(ex({"cmd": "feature.add", "type": "cylinder", "radius": "5", "height": "25", "at": [20, 15, 0], "body": ids["box"], "op": "cut"})["feature"])
			"edit_corner":
				id = int(ex({"cmd": "feature.add", "type": "scale", "body": ids["box"], "factor": "2"})["feature"])
			"edit_plane":
				id = int(ex({"cmd": "feature.add", "type": "split", "body": ids["box"], "plane": "YZ", "distance": "20"})["feature"])
			"edit_axis":
				id = int(ex({"cmd": "feature.add", "type": "linear", "source": ids["second"], "axis": "X", "count": "2", "step": "50"})["feature"])
			"edit_sections":
				sketch({"plane": "XY", "offset": "60"}, [{"kind": "circle", "points": [[35, -75]], "radius": "6"}])
				id = int(ex({"cmd": "feature.add", "type": "loft", "sketches": [ids["shape"], ids["upper"]], "op": "new"})["feature"])
			"edit_path":
				id = int(ex({"cmd": "feature.add", "type": "sweep", "sketch": ids["shape"], "path_body": ids["box"], "path_edges": [1], "op": "new"})["feature"])
			"edit_points":
				id = int(ex({"cmd": "feature.add", "type": "pipe", "points": [[0, 90, 0], [40, 90, 0]], "diameter": "6", "bend": "0", "wall": "0", "op": "new"})["feature"])
		await settle()
	if t == "leave_out":   # The last feature is the target.
		ex({"cmd": "feature.add", "type": "linear", "source": ids["second"], "axis": "X", "count": "2", "step": "50"})
		await settle()
	if t == "areas":
		part.select_sketch(sketch({"plane": "XY"}, [{"kind": "rect", "points": [[80, -60], [100, -40]]}, {"kind": "circle", "points": [[86, -50]], "radius": "3"}]))
	if t == "printed_hinge":
		ex({"cmd": "feature.add", "type": "split", "body": ids["box"], "plane": "YZ", "distance": "20", "keep": "both"})
		await settle()
	if t == "pins":
		ex({"cmd": "feature.add", "type": "split", "body": ids["box"], "plane": "YZ", "distance": "20", "keep": "both"})
		await settle()
		part.sel.assign([part.pick._find(Vector3(10, 15, 300), Vector3.FORWARD)])
	var taken := {}   # The test does not select these elements.
	if t == "edit_body":
		taken["body 1   "] = true
	if t == "edit_sections":
		for s: String in ["shape", "line", "points", "upper"]:
			taken["sketch   %d " % ids[s]] = true
	var before := {}
	for f: Dictionary in v.state["features"]:
		before[int(f["id"])] = sent(f)
	v._toast = ""
	if id != 0:
		part.change_elements(id, t)
	else:
		part.action(t)
	if t == "areas":   # One shape of a sketch with two shapes, and then a pad
		part.hover = part.pick._find(Vector3(95, -50, 300), Vector3.FORWARD)
		part._click()
		part.action("pad")
	var active: int = v.active
	var asked := await steps(taken)
	if v.active != active:
		ex({"cmd": "sketch.close"})
	return await result(before, asked, id)


## Writes what the user sees of the solids, and the tools that fit each selection.
func display() -> void:
	await scene()
	var b: Array = part.bodies.keys()
	ex({"cmd": "solid.set", "body": b[0], "color": "#ff0000", "name": "red"})
	ex({"cmd": "solid.set", "body": b[1], "hidden": true})
	await settle()
	for active: int in [0, ids["shape"], -1, 0]:
		part.show_mode(active)
		for id: int in b:
			var n: MeshInstance3D = part.bodies[id]["node"]
			log_.append("solid %d: %s %s %s %s %s %s" % [id, n.visible, part.solid_name(id), part.is_hidden(id), part.bodies[id]["solid"], part.color_of(id), [n.material_override.albedo_color, n.material_override.transparency]])
		log_.append("sketches %s, hidden %d, edges %s %s, size %s" % [part.sketches.keys().map(func(s: int) -> bool: return part.sketches[s].visible), part.hidden_solids(), part.display._edges.visible, text(part.display._edges.mesh.get_aabb().size), text(part.bounds())])
	part.hide_solids([b[2]] as Array[int])
	log_.append("%s %d" % [v._toast, part.hidden_solids()])
	part.cancel()
	for l: Array in LINES:
		var o := Vector3(l[0][0], l[0][1], l[0][2])
		var d := Vector3(l[1][0], l[1][1], l[1][2]).normalized()
		var h: Variant = part.pick._find(o, d)
		log_.append("%s: %s" % [l, text(h) if h != null else "-"])
		part.sel.clear()
		part.hover = h
		part.preview._draw(o, d, o)
		log_.append("  drawn %s" % [[part.preview._over, part.preview._face_mesh].map(func(m: ArrayMesh) -> Array: return range(m.get_surface_count()).map(func(i: int) -> int: return hash(m.surface_get_arrays(i))))])
		part._click()
		log_.append("  %s | %s | %s | %s" % [part.prompt(), part.facts(), part.suggestions(), v.Actions.LIST.keys().filter(part.can)])


func run() -> void:
	var cad := ClassDB.instantiate("VrCad") as Node
	root.add_child(cad)
	v = load("res://vr/vr_root.tscn").instantiate()
	v.simulated = true   # Do not read the controllers.
	root.add_child(v)
	v.set_process(false)
	v.setup(cad)
	part = v.part
	var a := OS.get_cmdline_user_args()
	var some := a[a.find("--part") + 1].split("/") if "--part" in a else PackedStringArray(["0", "1"])
	var good: Dictionary = {} if "--write" in a else JSON.parse_string(FileAccess.get_file_as_string(FILE))
	var out := {}
	var fails := 0
	if "--log" in a:
		await display()
	var tools: Array = part.STEPS.keys()
	for i in tools.size():
		if i % int(some[1]) != int(some[0]):
			continue
		var t: String = tools[i]
		log_.append(t)
		out[t] = await one(t)
		if not "--write" in a and good.get(t) != JSON.parse_string(JSON.stringify(out[t])):
			fails += 1
			print("FAIL: %s\n  file: %s\n  now:  %s" % [t, good.get(t), out[t]])
	if "--write" in a:
		FileAccess.open(FILE, FileAccess.WRITE).store_string(JSON.stringify(out, "\t") + "\n")
	if "--log" in a:
		FileAccess.open(a[a.find("--log") + 1], FileAccess.WRITE).store_string("\n".join(log_))
	print("part_tools_test: %d tools, %d failures" % [out.size(), fails])
	quit(1 if fails > 0 else 0)
