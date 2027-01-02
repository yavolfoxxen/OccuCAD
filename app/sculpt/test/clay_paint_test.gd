# SPDX-License-Identifier: LGPL-2.1-or-later
## The colors of a sculpture: the tools of paint_tools.gd, the display, the part file and the exports. This test calls the functions and has no hands.
## Run: godot --headless --path app -s sculpt/test/clay_paint_test.gd
extends SceneTree

const Base := preload("clay_mask_test.gd")
const Editor := preload("res://sculpt/sculpt_editor.gd")
const RED := Color("c8352b")
const BLUE := Color("2f5fc4")

var fails := 0
var ui: Base.Ui
var e: Object
var picked := {}

func check(ok: bool, text: String) -> void:
	if not ok:
		fails += 1
		printerr("FAIL ", text)

func wait(n: Node = null) -> void:
	for i in 3:
		(n if n != null else e.node).call("wait")
	if e.node != null:
		e._read()

func stroke(tool: String, at: Vector3, r: float, more := {}) -> void:
	var c: Dictionary = e.paint.fields(e.more.fields({"cmd": "stroke.begin", "tool": tool}))
	c.merge(more, true)
	check(e.node.call("exec", c)["ok"], "start of %s" % tool)
	for i in 3:
		e.node.call("exec", {"cmd": "stroke.move", "pose": Transform3D(Basis.IDENTITY, at), "radius": r, "strength": 0.05})
	e.node.call("exec", {"cmd": "stroke.end"})
	wait()

## The paint at a point, or null
func color(at: Vector3, n: Node = null) -> Variant:
	var node: Node = n if n != null else e.node
	picked = {}
	var f := func(c: String, r: Dictionary) -> void:
		if c == "paint.pick":
			picked = r
	node.connect("finished", f)
	node.call("exec", {"cmd": "paint.pick", "point": at})
	wait(node)
	node.disconnect("finished", f)
	return picked.get("color", null)

func near(a: Variant, b: Color) -> bool:
	return a is Color and absf(a.r - b.r) + absf(a.g - b.g) + absf(a.b - b.b) < 0.04

func _initialize() -> void:
	run.call_deferred()

func run() -> void:
	ui = Base.Ui.new()
	ui.cad = ClassDB.instantiate("VrCad")
	ui.model = Node3D.new()
	root.add_child(ui)
	for n: Node in [ui.cad, ui.model, ui.table]:
		ui.add_child(n)
	e = Editor.new()
	e.ui = ui
	ui.editor = e
	e._new(1.0)
	e.node.call("exec", {"cmd": "ball", "center": Vector3.ZERO, "radius": 30.0})
	e.node.call("wait")
	e._enter()
	wait()
	e.action("clay_paint")
	check(e.tool != "clay_paint" and ui.buttons.size() == e.Paint.COLORS.size() + 1, "without a color, Paint opens the palette")
	(ui.buttons[0][1] as Callable).call()
	check(e.tool == "clay_paint" and near(e.paint.ink, RED) and "Hold the trigger to paint" in e.prompt() and e.labels("A").size() >= 4, "the tool Paint: " + e.prompt())
	stroke("paint", Vector3(30, 0, 0), 10.0)
	check(near(color(Vector3(30, 0, 0)), RED), "the brush paints")
	check(color(Vector3(0, 30, 0)) == null, "no paint beside it")
	e.undo()
	check(color(Vector3(30, 0, 0)) == null, "undo")
	e.redo()
	e.action("say_blue")
	check(e.tool == "clay_paint" and near(e.paint.ink, BLUE), "a spoken color")
	e.action("say_no_paint")
	check(e.reverse and e.tool == "clay_paint", "remove paint")
	e.action("clay_pick")
	check("Point to a color" in e.prompt() and e.labels("A").size() == 1, "the tool to pick a color")
	e.node.call("exec", {"cmd": "paint.pick", "point": Vector3(30, 0, 0)})
	wait()
	check(near(e.paint.ink, RED) and e.tool == "clay_paint", "the color of the clay")
	e.action("clay_ink")
	check(ui.buttons.size() == e.Paint.COLORS.size() + 3 and "Lighter" in ui.buttons[-3][0], "lighter and darker")
	(ui.buttons[-3][1] as Callable).call()
	check(e.paint.ink.get_luminance() > RED.get_luminance(), "a lighter color")
	# New clay
	e.action("say_blue")
	stroke("clay", Vector3(0, 0, 34), 8.0)
	check(near(color(Vector3(0, 0, 42)), BLUE), "new clay has the color")
	e.more.put_line(Transform3D(Basis.IDENTITY, Vector3(0, 28, 0)), 6.0, Transform3D(Basis.IDENTITY, Vector3(0, 60, 0)), 6.0)
	wait()
	check(near(color(Vector3(0, 66, 0)), BLUE), "a line has the color")
	e.undo()
	e.action("clay_blend")
	check(e.BRUSH.has(e.tool) and "Hold the trigger" in e.prompt(), "soften colors: " + e.prompt())
	stroke("blend", Vector3(30, 0, 0), 10.0)
	# The display: the meshes have the color in COLOR and its opacity in UV.
	e.node.call("exec", {"cmd": "inside", "most": 0})
	# The part keeps the colors, and the file has version 19.
	e.finish()
	check(not e.active, "the mode is closed")
	var id := int(ui.cad.get_state()["sculptures"][0]["id"])
	var path := OS.get_cache_dir().path_join("paint_%d.vrcad" % OS.get_process_id())
	check(ui.cad.exec({"cmd": "save", "path": path})["ok"], "save")
	var j: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(path))
	check(int(j["version"]) == 19 and int(j["sculptures"][0]["format"]) == 4, "version of the file: %s" % j["version"])
	ui.cad.exec({"cmd": "load", "path": path})
	DirAccess.remove_absolute(path)
	ui.sync()
	var n: Node = e.views[id]["node"]
	check(near(color(Vector3(0, 0, 42), n), BLUE), "the colors are in the file")
	# The exports
	var got := {}
	e.final(true, func(r: Dictionary) -> void: got.merge({"r": r, "glb": _export(r, "glb"), "ply": _export(r, "ply")}))
	while e.working:
		await process_frame
	check(got.has("r") and not got["r"].is_empty(), "the final part: " + ui.said)
	if got.has("r") and not got["r"].is_empty():
		var a: Array = got["r"]["objects"][0]["mesh"]
		var uv := a[Mesh.ARRAY_TEX_UV] as PackedVector2Array
		check(not uv.is_empty() and uv.has(Vector2(1, 0)), "the display of the final part has paint")
		check("property uchar red" in got["ply"], "colors in the PLY file")
		check("COLOR_0" in got["glb"], "colors in the GLB file")
	print("clay_paint_test: ", "OK" if fails == 0 else "%d failures" % fails)
	quit(1 if fails > 0 else 0)

func _export(r: Dictionary, format: String) -> String:
	var path := OS.get_cache_dir().path_join("paint_%d.%s" % [OS.get_process_id(), format])
	var meshes := []
	for o: Dictionary in r.get("objects", []):
		if o["path"] != "":
			meshes.append({"path": o["path"], "name": o["name"], "color": o["color"], "id": o["parts"][0]})
	var a: Dictionary = ui.cad.exec({"cmd": "export", "path": path, "meshes": meshes})
	check(a["ok"], "export %s: %s" % [format, a.get("error", "")])
	var s := FileAccess.get_file_as_bytes(path).slice(0, 4000).get_string_from_ascii() if format == "ply" else FileAccess.get_file_as_bytes(path).slice(20, 6000).get_string_from_ascii()
	DirAccess.remove_absolute(path)
	return s
