# SPDX-License-Identifier: LGPL-2.1-or-later
# Import and export: the files of other programs, pictures, saved parts that go into this part, and the folder Download of the headset.
# vr_root.gd keeps "importing", because the start scene reads it.
extends RefCounted

const U := preload("util.gd")
const PartEditor := preload("part_editor.gd")
const Actions := preload("actions.gd")
const Advice := preload("advice.gd")
const SketchPicture := preload("sketch_picture.gd")
const Transfer := preload("transfer.gd")
const SculptEditor := preload("res://sculpt/sculpt_editor.gd")
const PartFiles := preload("part_files.gd")
const QuarterTurn := preload("quarter_turn.gd")

const WHICH := ["All solids", "Selected solid", "One file for each"]
## The files that the app makes, and their use.
const EXPORTS := {"step": "Exact solids, for other CAD programs", "stl": "Triangles, for a 3D printer", "3mf": "Triangles with a unit, for a 3D printer", "iges": "Exact solids, for old CAD programs",
	"brep": "Exact solids, for FreeCAD", "obj": "Triangles, for 3D programs", "ply": "Triangles, for scan programs", "glb": "Triangles, for viewers and web pages", "dxf": "Lines of one sketch, for a laser cutter"}
const EXACT := ["step", "iges", "brep"]   # These files cannot contain a sculpture.
const IMPORTS := ["step", "stp", "iges", "igs", "brep", "brp", "3mf", "stl", "obj", "ply", "dxf", "svg", "jpg", "jpeg", "png", "webp"]
const DRAWINGS := ["dxf", "svg"]   # These files go into a sketch.
const MESHES := ["stl", "obj", "ply"]   # These files have no unit.

const BUTTONS := ["to_zero", "fsend", "pick", "imports", "exports", "import", "export", "again", "which"]

var ui: Node3D
var _clay_file := ""        # The triangles of the clay that become a solid.
var _import_type := ""
var _fit_next := false      # Show the full part after the next calculation.
var _exported := {}         # Files that this session made. The app can replace them without a question.
var _again := {}            # The last export that the user copied to Download: {part, type, which}
var _copy := false          # The next export also goes to Download.
var _which := 0           # The solids of an export: see WHICH.

## The files for an import, or the saved parts: [title, rows, the buttons at the bottom]
func import_rows(kind: String) -> Array:
	var rows: Array = []
	var foot: Array = []
	var title := ""
	title = "Import a file" if kind == "imports" else "Insert a saved part"
	for f in _import_files().filter(func(f: Dictionary) -> bool: return kind == "imports" or f["type"] == "vrcad"):
		var saved: bool = f["type"] == "vrcad"
		rows.append([{"picture": f["name"], "w": 0.11} if saved else {"text": str(f["type"]).to_upper(), "w": 0.11, "col": U.C_DIM}, {"id": "import:" + f["name"], "text": f["name"].get_basename() if saved else f["name"], "w": 0.61}, {"text": PartFiles._date(f["time"]), "w": 0.28, "col": U.C_DIM}])
	if rows.is_empty():
		for l: String in ui.hand_panel._wrap("There is no saved part. Save a part, and make a new part. Then you can insert the saved part." if kind == "parts" else "There is no file to import. Save a part to use it again in a different part. Or copy a STEP, IGES, BREP, 3MF, STL, OBJ, PLY, DXF, SVG, JPG or PNG file to the folder of the parts on the headset.", 730.0, 28):
			rows.append([{"text": l, "w": 1.0}])
	foot = [{"id": "files", "text": "Files", "w": 0.2, "align": 1}, {"id": "network", "text": "From network", "w": 0.4, "align": 1, "bg": Color("20734a")}]
	if ui.transfer.available():
		foot.append({"id": "pick", "text": "From Download", "w": 0.4, "align": 1, "bg": Color("20734a"), "off": ui.transfer.busy})
	return [title, rows, foot]

## The types of an export
func export_rows() -> Array:
	var rows: Array = []
	var foot: Array = []
	var title := ""
	title = "Export the part" if ui.active == 0 else "Export the sketch"
	var info := _part_info() if ui.active == 0 else {}
	var types := EXPORTS.keys() if ui.active == 0 else ["dxf"]   # In a sketch, the user wants the sketch.
	if not _export_face().is_empty():
		types.erase("dxf")
		types.push_front("dxf")
	for t: String in types:
		var face: bool = t == "dxf" and not _export_face().is_empty()
		var off: bool = t == "dxf" and _export_sketch() == 0 and not face
		rows.append([{"id": "export:" + t, "text": t.to_upper(), "w": 0.16, "align": 1, "off": off}, {"text": "Outline and holes of the selected face" if face else EXPORTS[t] + (". Without the sculptures" if t in EXACT and not ui.clay.listed().is_empty() else "") if not off else "Select a sketch or a flat face first.", "w": 0.84, "col": U.C_DIM if off else U.C_TEXT}])
	if ui.active == 0:   # The print side is important at this step.
		var with_side: Array = ui.part.bodies.keys().filter(func(b: int) -> bool: return ui.part.look(b).has("print_face"))
		if ui.part.can("print_side"):
			var down: bool = ui.part.is_print_side()
			rows.push_front([{"text": "Selected face at the bottom, for a printer" if ui.part.sel.size() == 1 else "Selected faces at the bottom, for a printer", "w": 0.7}, {"id": "bside", "text": "Yes" if down else "No", "w": 0.3, "align": 1, "bg": Color("20734a") if down else U.C_KEY}])
		elif not with_side.is_empty() and not _plate_used():
			rows.push_front([{"text": "STL, 3MF and OBJ: the print side is at the bottom.", "w": 0.7, "col": U.C_ACCENT}, {"id": "solids", "text": "Solids", "w": 0.3, "align": 1}])
		if not ui.state.get("plate", {}).is_empty():
			rows.push_front([{"text": "STL, 3MF and OBJ: places and copies of the print plate" if _which_now() == 0 else "The places of the print plate are only for a file with all solids.", "w": 0.7, "col": U.C_ACCENT}, {"id": "plate_use", "text": "Yes" if _plate_used() else "No", "w": 0.3, "align": 1, "bg": Color("20734a") if _plate_used() else U.C_KEY, "off": _which_now() != 0}])
		elif ui.part.bodies.size() + ui.clay.listed().size() > 1:
			rows.push_front([{"text": "Put the solids on the plate of your printer first", "w": 0.7}, {"id": "print_plate", "text": "Print plate", "w": 0.3, "align": 1, "off": ui.added_mode() != null}])
		if ui.plate.chosen and not _plate_used() and int(info.get("solids", 0)) == 1 and too_large(info["box"], ui.plate.size):
			var l: Array = ui.hand_panel._wrap("This solid is larger than your printer: %s x %s x %s. \"Split solid\" makes two parts." % [U.length(ui.plate.size.x, 0), U.length(ui.plate.size.y, 0), U.length(ui.plate.size.z, 0)], 730.0, 28)
			l.reverse()
			for t: String in l:
				rows.push_front([{"text": t, "w": 1.0, "col": U.C_BAD}])
	if ui.active == 0 and not _again.is_empty() and _again["part"] == ui.part_files._file and _again["which"] == _which_now():
		rows.push_front([{"text": "Same export as before, with the copy to Download", "w": 0.7}, {"id": "again", "text": "%s again" % str(_again["type"]).to_upper(), "w": 0.3, "align": 1, "bg": Color("20734a"), "off": ui.transfer.busy}])
	foot = [{"id": "files", "text": "Files", "w": 0.15, "align": 1}]
	if ui.active == 0 and ui.part.bodies.size() + ui.clay.listed().size() > 1:
		foot.append({"id": "which", "text": WHICH[_which_now()], "w": 0.28, "align": 1, "bg": Color("20734a")})
	if not info.is_empty():
		foot.append({"text": "%s, %s" % [info["size"], _solids_text(info["solids"])], "w": 0.56, "col": U.C_TEXT if info["solids"] == 1 else U.C_ACCENT})
	return [title, rows, foot]

## The buttons of these tables. k: the first part of the id, a: the rest
func press(k: String, a: String) -> void:
	match k:
		"fsend":
			_send_files([ui.part_files._shown_file + ".vrcad"])
		"pick":
			_pick_file()
		"imports", "exports":
			ui._show_table(k)
		"to_zero":
			to_zero(ui._shown)
		"import":
			_import(a)
		"export":
			_copy = false
			_export(a)
		"again":
			_copy = true
			_export(_again["type"])
		"which":
			_which = posmod(_which_now() + 1, 3)
			if _which == 1 and ui._selected_body() == 0:
				_which = 2
			ui._show_table("exports", false)

## A PLY file can contain points (a scan) or triangles (a solid). The start of the file tells it.
static func _is_mesh(path: String) -> bool:
	if path.get_extension().to_lower() != "ply":
		return false
	var f := FileAccess.open(path, FileAccess.READ)
	var head_ := f.get_buffer(4096).get_string_from_ascii() if f != null else ""
	var i := head_.find("element face ")
	return i >= 0 and head_.substr(i + 13).to_int() > 0

## The files that the core can import, and the saved parts without the open part: {name, type, time}. The newest file is first.
func _import_files() -> Array[Dictionary]:
	var out: Array[Dictionary] = []
	DirAccess.make_dir_recursive_absolute(ui.files_dir)
	for f in DirAccess.get_files_at(ui.files_dir):
		var t := f.get_extension().to_lower()
		if t == "vrcad" and f.get_basename() != ui.part_files._file or t in IMPORTS and (t != "ply" or _is_mesh(ui.files_dir.path_join(f))):
			out.append({"name": f, "type": t, "time": FileAccess.get_modified_time(ui.files_dir.path_join(f))})
	out.sort_custom(func(a: Dictionary, b: Dictionary) -> bool:
		return a["name"].naturalnocasecmp_to(b["name"]) < 0 if a["time"] == b["time"] else a["time"] > b["time"])
	return out

## The core reads the file later. A file with incorrect data can stop the app, so the start scene saves the part first.
## shape is only for an SVG file: one object (true) or separate lines (false). Without it, the app asks.
func _import(f: String, shape: Variant = null) -> void:
	var t := f.get_extension().to_lower()
	if ui.importing != 0:
		ui.toast("The app still reads the last file.", true)
		return
	if t in SketchPicture.TYPES:
		_import_picture(f)
		return
	if ui.active != 0 and not t in DRAWINGS:
		ui.toast("Complete the sketch first.", true)
		return
	if t == "svg" and shape == null:
		ui.message("How do you want to use %s?" % f, "\"One shape\" is best for a logo. You move it and change its size as one object. \"Separate lines\" lets you change each line, but a drawing can have 500 lines or less.",
			[["One shape", _import.bind(f, true), Color("20734a")], ["Separate lines", _import.bind(f, false)], ["Cancel", func() -> void: ui.table.visible = false]])
		return
	if not ui._leave_mode():   # The user must see the import. A sketch cannot be open together with a scan, a sculpture or a mesh.
		return
	var place := _place_on_face() if t == "vrcad" else {}
	ui.part.cancel()
	ui.save_needed.emit()
	var was_open: bool = ui.active != 0
	var r: Dictionary = ui.exec({"cmd": "import", "path": ui.part_files._path(f), "shape": shape == true}.merged(place))
	if not r.get("ok", false):
		return
	ui.table.visible = false
	if t in DRAWINGS:
		ui.fit()
		var skipped := int(r.get("skipped", 0))
		ui.toast(("The curves of %s are in the sketch." % f if was_open else "%s is a new sketch." % f) + ("" if skipped == 0 else " The app did not import %d curve%s." % [skipped, "" if skipped == 1 else "s"]), skipped > 0)
		if shape == true:
			ui.sketch.size_of_drawing(int(r["ids"][0]))
		return
	_import_type = t
	ui.importing = int(r["feature"])

## The place for a saved part if one flat face is selected, or {}
func _place_on_face() -> Dictionary:
	var l: Array = ui.part.sel
	if l.size() != 1 or l[0]["kind"] != "face":
		return {}
	var r: Dictionary = ui.cad.exec({"cmd": "face_info", "body": l[0]["body"], "face": l[0]["n"]})
	return QuarterTurn.on_face(r) if r.get("planar", false) else {}

## Puts a picture on the plane of the open sketch, or on a new sketch.
func _import_picture(f: String) -> void:
	var file: Dictionary = SketchPicture.read(ui.part_files._path(f), ui.photo.direction_of(ui.part_files._path(f)))
	if file.is_empty():
		ui.message("The app cannot read this picture", "The file \"%s\" is damaged, or it has a different type than its name. Save it as a JPG or PNG file." % f, [["Close", func() -> void: ui.table.visible = false]])
		return
	if not ui._leave_mode():
		return
	ui.part.cancel()
	ui.exec({"cmd": "group.begin", "name": "Picture"}, true)
	if ui.active == 0:
		ui.exec({"cmd": "sketch.begin", "plane": "XY"})
		ui.sync()
	var cmd: Dictionary = SketchPicture.command(ui.active, file, ui.pictures.of(ui.active))
	cmd["camera"] = ui.photo.camera_of(ui.part_files._path(f), file["width"], file["height"])
	var ok: bool = ui.active != 0 and ui.exec(cmd).get("ok", false)
	ui.exec({"cmd": "group.end"}, true)
	if ok:
		ui.sync()
		ui.fit()
		ui._show_table("picture")

## Copies files of the app to Download/OccuCAD.
func _send_files(names: Array) -> void:
	ui.table.visible = false
	ui.toast("The app copies the file. Wait.")
	ui.transfer.send(names.map(ui.part_files._path), func(bad: Array) -> void:
		if bad.is_empty():
			ui.message("The copy is complete", "%s: Files app of the headset, folder Download, then OccuCAD. The browser can also select it there." % (names[0] if names.size() == 1 else "%d files" % names.size()),
				[["Close", func() -> void: ui.table.visible = false, Color("20734a")], ["Files", func() -> void: ui._show_table("files", false)]])
		else:
			ui.message("The copy did not work", "The app cannot write to the folder Download: %s. The storage is possibly full. The file is still in the folder of the app. With a USB cable, you can copy it to a PC." % ", ".join(bad.slice(0, 3)),
				[["Try again", _send_files.bind(bad), Color("20734a")], ["Close", func() -> void: ui.table.visible = false]]))

## The user selects a file of a different app, for example from the browser.
func _pick_file() -> void:
	if ui.transfer.busy:
		ui.toast("The app still copies the last file.", true)
		return
	ui.table.visible = false
	ui.save_needed.emit()
	if ui.transfer.pick(_receive_file):
		ui.toast("Select the file. If the app stays dark after that, push the Meta button.")
	else:
		ui.message("The file selector does not open", "This headset does not let the app open the file selector. Connect the USB cable, and copy the file to the folder of the parts.", [["Close", func() -> void: ui.table.visible = false]])

func _receive_file(uri: String) -> void:
	if uri == "":
		ui.toast("No file is selected.")
		return
	var n: String = Transfer.name_of(uri)
	var t := n.get_extension().to_lower()
	ui.scan.setup()   # This gives the file types.
	if not (t == "vrcad" or t in IMPORTS or t in ui.scan.extensions):
		ui.message("The app cannot read this file", "The name of the file is \"%s\". The app reads parts, CAD files and scans: %s." % [n, ", ".join(["vrcad"] + IMPORTS + Array(ui.scan.extensions).filter(func(e: String) -> bool: return not e in IMPORTS))],
			[["Select a different file", _pick_file, Color("20734a")], ["Close", func() -> void: ui.table.visible = false]])
		return
	var base := n.get_basename()
	if ui.part_files._in_use(base, [t]):
		base = ui.part_files._free_name(base, [t])
	n = "%s.%s" % [base, t]
	ui.toast("The app copies %s. Wait." % n)
	ui.transfer.receive(uri, ui.part_files._path(n), func(ok: bool) -> void:
		if not ok:
			ui.message("The copy did not work", "The app cannot read the file, or the storage is full.", [["Try again", _pick_file, Color("20734a")], ["Close", func() -> void: ui.table.visible = false]])
		elif t in IMPORTS and (t != "ply" or _is_mesh(ui.part_files._path(n))):
			ui._show_table("imports")
			_import(n)
		else:   # A part or a scan
			ui._show_table("files")
			ui.toast("%s is in the list. Select it to open it." % n))

## Reads the file of an import again, because the file changed. The later features stay.
func _read_again(id: int) -> void:
	var f := str(ui._feature(id).get("file", ""))
	if not FileAccess.file_exists(ui.part_files._path(f)):
		ui.toast("The file %s is not in the folder of the parts." % f, true)
		return
	ui.save_needed.emit()
	if ui.exec({"cmd": "import.reload", "feature": id, "path": ui.part_files._path(f)}).get("ok", false):
		ui.toast("The app reads %s again." % f)

## True if the mesh tools can open the file of an import that did not work.
func can_repair(id: int, error: String) -> bool:
	return "mesh tools" in Advice.of(error) and ui._feature(id).get("type") == "import" and FileAccess.file_exists(ui.part_files._path(str(ui._feature(id).get("file", ""))))

## The triangles of the file take the place of the import, so that the user can correct them.
func _repair_mesh(id: int) -> void:
	if ui.active != 0 or ui.scan.active or ui.clay.active:
		ui.toast("Complete the sketch first." if ui.active != 0 else "Close the scan first." if ui.scan.active else "Select Finish sculpture first.", true)
		return
	var f := str(ui._feature(id).get("file", ""))
	var r: Dictionary = ui.exec({"cmd": "mesh.read", "path": ui.part_files._path(f)})
	if not r.get("ok", false):
		return
	var open := func(k: float) -> void:
		r["points"] = r["points"].map(func(p: Array) -> Array: return [p[0] * k, p[1] * k, p[2] * k])
		ui.links._sculpt(ui.mesh.start_file.bind(id, f.get_basename(), r))
	if not f.get_extension().to_lower() in MESHES:
		open.call(1.0)
		return
	var box := AABB(U.v3(r["points"][0]), Vector3.ZERO)
	for p: Array in r["points"]:
		box = box.expand(U.v3(p))
	ui.message("Select the unit of the file", "This type of file has no unit. With millimetres, the size is %s x %s x %s mm." % [U.num(box.size.x), U.num(box.size.y), U.num(box.size.z)],
		[["Millimetre", open.bind(1.0), Color("20734a")], ["Inch", open.bind(25.4)], ["Metre", open.bind(1000.0)]])

## The core has the solid of the file, or an error.
func _import_end(error: String) -> void:
	var id: int = ui.importing
	ui.importing = 0
	if _clay_file != "":
		DirAccess.remove_absolute(_clay_file)
		_clay_file = ""
	if error != "":
		ui._toast_t = 0.0
		var l := [["Repair the mesh", _repair_mesh.bind(id), Color("20734a")]] if can_repair(id, error) else []
		ui.message("The import did not work", Advice.of(error), l + [["Remove the import", func() -> void: ui.exec({"cmd": "feature.delete", "feature": id}), Color("20734a") if l.is_empty() else U.C_KEY], ["Keep it", func() -> void: ui.table.visible = false]])
		ui.tick(0.9, 0.12)
		return
	ui.fit()
	ui.toast("The solid is in the part. The sculpture is hidden." if _import_type == "clay" else "The import is complete." + (" To put it on the origin, select it and push \"Edit sizes\"." if _is_far(id) else ""))
	if _import_type == "vrcad":   # Here the user types the position and the sizes.
		ui._shown = id
		ui._show_table("feature")
	if _import_type in MESHES:
		var m: Dictionary = ui.cad.exec({"cmd": "measure", "body": id})
		var size := (U.v3(m["max"]) - U.v3(m["min"])) if m.get("ok", false) else Vector3.ZERO
		var set_ := func(k: String) -> void:
			ui.table.visible = false
			if ui.exec({"cmd": "feature.edit", "feature": id, "scale": k}).get("ok", false):
				_fit_next = true
		ui.message("Select the unit of the file", "This type of file has no unit. With millimetres, the size is %s x %s x %s mm. You can change the scale later in the history." % [U.num(size.x), U.num(size.y), U.num(size.z)],
			[["Millimetre", func() -> void: ui.table.visible = false, Color("20734a")], ["Inch", set_.bind("25.4")], ["Metre", set_.bind("1000")]])

## The selected flat face of this import, or 0
func _bottom(id: int) -> int:
	var l: Array = ui.part.sel
	return int(l[0]["n"]) if l.size() == 1 and l[0]["kind"] == "face" and int(l[0]["body"]) == id and ui.part.pick._is_flat(id, l[0]["n"]) else 0

## The row that puts an import on the origin: its middle on the Z axis, and its lowest point on the XY plane
func zero_row(id: int) -> Array:
	return [{"text": "Put on the origin", "w": 0.5}, {"id": "to_zero", "text": "The selected face down" if _bottom(id) != 0 else "The lowest point down", "w": 0.5, "align": 1}]

func to_zero(id: int) -> void:
	var face := _bottom(id)
	if ui.exec({"cmd": "import.zero", "feature": id}.merged({"body": id, "face": face} if face != 0 else {})).get("ok", false):
		ui.toast("The solid is on the origin.")
		_fit_next = true

## True: the import is not near the origin.
func _is_far(id: int) -> bool:
	var m: Dictionary = ui.cad.exec({"cmd": "measure", "body": id})
	if not m.get("ok", false):
		return false
	var lo := U.v3(m["min"])
	var hi := U.v3(m["max"])
	var c := (lo + hi) * 0.5
	return Vector3(c.x, c.y, lo.z).length() > (hi - lo).length()

## The sketch for a DXF file: the open sketch or the selected one. 0: there is no such sketch.
func _export_sketch() -> int:
	return ui.active if ui.active != 0 else ui.part._selected_sketch()

## The selected flat face for a DXF file: {body, face}, or {}.
func _export_face() -> Dictionary:
	return {"body": ui.part.sel[0]["body"], "face": ui.part.sel[0]["n"]} if ui.active == 0 and ui.part.sel.size() == 1 and ui.part.can("print_side") else {}

## The full size and the number of separate solids in the next file, or {} without a solid.
func _part_info(without: Array = []) -> Dictionary:
	var cmd := {"cmd": "part_info", "skip": without}
	if _which_now() == 1:
		cmd["body"] = ui._selected_body()
	var r: Dictionary = ui.cad.exec(cmd) if not ui.part.bodies.is_empty() else {}
	if int(r.get("solids", 0)) < 1:
		return {}
	var box := U.v3(r["max"]) - U.v3(r["min"])
	return {"solids": int(r["solids"]), "box": box, "size": U.box_size(box)}

## True if a box of this size does not go into the printer, with each of its sides at the bottom.
static func too_large(box: Vector3, printer: Vector3) -> bool:
	for up in 3:
		var a := box[(up + 1) % 3]
		var b := box[(up + 2) % 3]
		if box[up] <= printer.z + 0.01 and minf(a, b) <= minf(printer.x, printer.y) + 0.01 and maxf(a, b) <= maxf(printer.x, printer.y) + 0.01:
			return false
	return true

## The selected type of export. The app exports all solids if there is only one, or if no solid is selected.
func _which_now() -> int:
	return 0 if ui.part.bodies.size() + ui.clay.listed().size() < 2 or (_which == 1 and ui._selected_body() == 0) else _which

## The next STL, 3MF or OBJ file uses the places of the print plate.
func _plate_used() -> bool:
	return ui.plate.use and _which_now() == 0 and not ui.state.get("plate", {}).is_empty()

## The files of one export: [name, solid]. Solid 0 is all solids.
func _export_files(n: String, type: String) -> Array:
	var w := _which_now() if type != "dxf" else 0
	if w == 0:
		return [["%s.%s" % [n, type], 0]]
	var out: Array = []
	var used := {}
	for b: int in ([ui._selected_body()] if w == 1 else ui.part.bodies.keys()):
		var name_ := "%s_%s" % [n, ui.part.solid_name(b).validate_filename().replace(" ", "_")]
		if used.has(name_.to_lower()):
			name_ += "_%d" % b
		used[name_.to_lower()] = true
		out.append(["%s.%s" % [name_, type], b])
	return out

## The same, for the objects of the final part: [name, number of the object from 1]
func _object_files(n: String, type: String, objects: Array) -> Array:
	var w := _which_now()
	if w == 0:
		return [["%s.%s" % [n, type], 0]]
	var out: Array = []
	var used := {}
	for i in objects.size():
		if w == 1 and not ui._selected_body() in objects[i]["parts"].map(func(p: Variant) -> int: return int(p)):
			continue
		var name_ := "%s_%s" % [n, str(objects[i]["name"]).validate_filename().replace(" ", "_")]
		if used.has(name_.to_lower()):
			name_ += "_%d" % (i + 1)
		used[name_.to_lower()] = true
		out.append(["%s.%s" % [name_, type], i + 1])
	return out

## The core writes the solids that did not change. The other objects are in files with triangles.
func _objects_for(cmd: Dictionary, objects: Array, only: int) -> void:
	var skip: Array = ui.part.bodies.keys()
	var meshes: Array = []
	for i in objects.size():
		var o: Dictionary = objects[i]
		if only != 0 and only != i + 1:
			continue
		if o["path"] == "":
			skip.erase(int(o["body"]))
		else:
			meshes.append({"path": o["path"], "name": o["name"], "color": o["color"], "body": o["body"], "id": int(o["parts"][0])})
	cmd.merge({"skip": skip, "meshes": meshes})

## The objects of the final part without those that the user hides. An object that contains a visible solid stays.
static func _without(objects: Array, away: Array) -> Array:
	return objects.filter(func(o: Dictionary) -> bool: return not (o["parts"] as Array).all(func(p: Variant) -> bool: return int(p) in away))

static func _solids_text(n: int) -> String:
	return "1 solid" if n == 1 else "%d solids" % n

## The visible features that have an error. The file does not contain them.
func _failed() -> Array:
	var out: Array = []
	for f: Dictionary in ui.state.get("features", []):
		if str(f.get("error", "")) != "" and not f.get("suppressed", false):
			out.append(f)
		if int(f["id"]) == int(ui.state.get("marker", 0)):
			break
	return out

## all_: the user knows that the marker hides some features. wrong: the user knows that some features have an error.
## hidden: 1 writes the hidden solids too, -1 leaves them out, 0 asks the user.
func _export(type: String, all_ := false, wrong := false, hidden := 0) -> void:
	ui.clay.keep_copy()   # The file must have the last changes of the clay.
	var n: String = ui.part_files._file if ui.part_files._file != "" else ui.part_files._free_name("part")
	var files := _export_files(n, type)
	var away: Array = [] if type == "dxf" or _which_now() == 1 or _plate_used() and type in ["stl", "3mf", "obj"] else ui.part.bodies.keys().filter(func(id: int) -> bool: return ui.part.is_hidden(id) and not ui.part.look(id).get("frame", false))
	if away.size() == ui.part.bodies.size():
		away = []
	if hidden != 0:
		if hidden > 0:
			away = []
		files = files.filter(func(f: Array) -> bool: return not f[1] in away)
	var face := _export_face()
	var write := func(r: Dictionary) -> void:   # r: the final part with the sculptures, or {}
		for f: Array in files:
			var cmd := {"cmd": "export", "path": ui.part_files._path(f[0])}
			if _plate_used() and type in ["stl", "3mf", "obj"]:   # Only the objects that the plate shows
				cmd["plate"] = true
				cmd.merge(ui.plate.command(r))
			elif not r.is_empty():
				_objects_for(cmd, _without(r["objects"], away), f[1])
			elif type == "dxf" and _export_sketch() != 0:
				cmd["sketch"] = _export_sketch()
			elif type == "dxf":
				cmd.merge(face)
			elif f[1] != 0:
				cmd["body"] = f[1]
			elif not away.is_empty():
				cmd["skip"] = away
			if not ui.exec(cmd).get("ok", false):
				return
			_exported[f[0]] = true
		if files.size() > 1:
			ui.toast("%d files are ready: %s, ..." % [files.size(), files[0][0]])
		elif not r.is_empty():
			ui.toast("The file is ready: %s.%s" % [files[0][0], SculptEditor.unused_text(r)])
		else:
			var info := _part_info(away) if type != "dxf" else {}
			ui.toast("The file is ready: %s%s" % [files[0][0], ". It has %d separate solids." % info["solids"] if int(info.get("solids", 1)) > 1 else ""])
		ui._show_table("files", false)
		if ui.transfer.available():
			var names := files.map(func(f: Array) -> String: return f[0])
			if _copy:
				_send_files(names)
				return
			var send := func() -> void:
				if type != "dxf":   # The user can do this again with one push.
					_again = {"part": ui.part_files._file, "type": type, "which": _which_now()}
				_send_files(names)
			ui.message("The file is ready" if files.size() == 1 else "%d files are ready" % files.size(), "%s. To send it with the browser of the headset, or to open it in a different app, copy it to the folder Download." % ", ".join(names.slice(0, 3)) if files.size() == 1 else "%s. To send them with the browser of the headset, copy them to the folder Download." % (", ".join(names.slice(0, 3)) + (", ..." if files.size() > 3 else "")),
				[["Copy to Download", send, Color("20734a")], ["Files", func() -> void: ui._show_table("files", false)]])
	if not type in EXACT and type != "dxf" and not ui.clay.listed().is_empty():
		var only := write
		write = func(_r: Dictionary) -> void:
			ui.table.visible = false
			ui.toast("The app calculates the final part.")
			ui.clay.final(false, func(r: Dictionary) -> void:
				if not r.is_empty():
					files.assign(_object_files(n, type, _without(r["objects"], away)))
					only.call(r))
	var there := files.filter(func(f: Array) -> bool: return ui.part_files._in_use((f[0] as String).get_basename(), [type]) and not _exported.has(f[0]))
	if int(ui.state.get("marker", 0)) != 0 and not all_ and type != "dxf":
		ui.message("Some features are hidden", "The marker is not at the end of the history. The file will contain only the part that you see.",
			[["Export all", func() -> void:
				ui.history_table._move_marker("mark_end")
				_export(type, true, wrong, hidden), Color("20734a")],
			["Export this part", func() -> void: _export(type, true, wrong, hidden)], ["Cancel", func() -> void: ui._show_table("files", false)]])
	elif type != "dxf" and not wrong and not _failed().is_empty():
		var bad := _failed()
		var names := ", ".join(bad.slice(0, 3).map(func(f: Dictionary) -> String: return str(f["name"]))) + (", ..." if bad.size() > 3 else "")
		ui.message("The part has an error" if bad.size() == 1 else "The part has %d errors" % bad.size(), "The file will not contain: %s. %s" % [names, str(bad[0]["error"]).trim_suffix(".") + "."],
			[["Show the feature", func() -> void:
				ui._shown = int(bad[0]["id"])
				ui._show_table("feature"), Color("20734a")],
			["Export without it" if bad.size() == 1 else "Export without them", func() -> void: _export(type, all_, true, hidden)], ["Cancel", func() -> void: ui._show_table("files", false)]])
	elif hidden == 0 and not away.is_empty():
		ui.message("1 solid is hidden" if away.size() == 1 else "%d solids are hidden" % away.size(), "Hidden: %s. Select the solids for the file." % (", ".join(away.slice(0, 3).map(ui.part.solid_name)) + (", ..." if away.size() > 3 else "")),
			[["Visible solids", func() -> void: _export(type, all_, wrong, -1), Color("20734a")],
			["All solids", func() -> void: _export(type, all_, wrong, 1)], ["Cancel", func() -> void: ui._show_table("files", false)]])
	elif not there.is_empty():   # The file can be from a different program.
		ui.part_files._ask_replace(there[0][0], write.bind({}), func() -> void: ui._show_table("files", false))
	else:
		write.call({})
