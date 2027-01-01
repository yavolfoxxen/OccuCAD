# SPDX-License-Identifier: LGPL-2.1-or-later
# The links between the part and the added modes: meshes, sculptures and the scan that belongs to the part.
# The modes do their own work. This file starts them, and it operates their rows in the history.
# Other files use ui.import_clay(), ui.open_scan(), ui.link_scan() and ui.scan_saved().
extends RefCounted

const U := preload("util.gd")
const SculptEditor := preload("res://sculpt/sculpt_editor.gd")
const MeshEditor := preload("res://mesh/mesh_editor.gd")

const BUTTONS := ["mesh_edit", "mesh_from", "mesh_new", "clay_edit", "clay_how", "clay_hide", "clay_kill", "clay_name",
	"scan_show", "scan_drop", "scan_edit", "scan"]

var ui: Node3D

## The choices for a mesh: [title, rows, the buttons at the bottom]
func mesh_rows() -> Array:
	var rows: Array = []
	var foot: Array = []
	var title := ""
	title = "Mesh"
	for f: Dictionary in ui.state.get("features", []):
		if f.get("type") == "mesh" and not f.get("suppressed", false):
			rows.append([{"id": "mesh_edit:%d" % int(f["id"]), "text": "Edit %s" % f["name"], "w": 1.0}])
	if _solid_for_mesh() != 0:
		rows.append([{"id": "mesh_from", "text": "Change %s into a mesh" % ui.part.solid_name(_solid_for_mesh()), "w": 1.0}])
	elif not ui.part.bodies.is_empty():
		rows.append([{"text": "To change a solid into a mesh, select one of its faces first.", "w": 1.0, "col": U.C_DIM}])
	rows.append([{"text": "New mesh:", "w": 1.0, "col": U.C_ACCENT}])
	for n: String in MeshEditor.SHAPES:
		if rows[-1].size() == 3 or rows[-1][0].has("col"):
			rows.append([])
		rows[-1].append({"id": "mesh_new:" + n, "text": n, "w": 1.0 / 3.0, "align": 1})
	return [title, rows, foot]

## The buttons of these tables. k: the first part of the id, a: the rest
func press(k: String, a: String) -> void:
	match k:
		"mesh_edit":
			_edit_mesh(int(a))
		"mesh_from":
			if _solid_for_mesh() != 0:
				_sculpt(ui.mesh.start_from.bind(_solid_for_mesh()))
		"mesh_new":
			ui.table.visible = false
			ui.ask("Size of the mesh", U.start_value("20", "mm"), func(e: String) -> void:
				var v := float(ui.cad.exec({"cmd": "eval", "expr": e}).get("value", 0.0))
				if v > 0.0:
					_sculpt(ui.mesh.start.bind(MeshEditor.SHAPES[a], v))
				else:
					ui.toast("The value must be more than 0.", true))
		"clay_edit", "clay_how", "clay_hide", "clay_kill", "clay_name":
			_on_clay_row(k, int(a))
		"scan_show":
			ui.scan.shown = not ui.scan.shown
			if ui.scan.shown:
				ui.view.least = 0.0002
				link_scan()
			ui._show_table("history", false)
		"scan_drop":
			ui.exec({"cmd": "scan.set", "file": ""})
		"scan_edit":
			if ui.active != 0:
				ui.toast("Complete the sketch first.", true)
			else:
				ui.mesh.finish()
				ui.clay.finish()
				ui.part.cancel()
				ui.section.stop()
				ui.table.visible = false
				ui.view.least = 0.0002
				ui.scan.resume()
				ui._mode_changed()
		"scan":
			open_scan(ProjectSettings.globalize_path(ui.files_dir.path_join(a)))

## A mesh to edit: the selected mesh, a new shape, or a copy of a solid.
func _ask_mesh() -> void:
	if ui.active != 0:
		ui.toast("Complete the sketch first.", true)
	elif ui._feature(ui.part.selected_feature()).get("type") == "mesh":
		_edit_mesh(ui.part.selected_feature())
	else:
		ui._show_table("new_mesh")

func _edit_mesh(id: int) -> void:
	if ui.active != 0 or ui.scan.active or ui.clay.active:
		ui.toast("Complete the sketch first." if ui.active != 0 else "Close the scan first." if ui.scan.active else "Select Finish sculpture first.", true)
	else:
		_sculpt(ui.mesh.edit.bind(id))

## The solid that a mesh can replace: the solid of the selection, or the only solid. 0: there is none.
func _solid_for_mesh() -> int:
	var full: Array = ui.part.bodies.keys().filter(func(b: int) -> bool: return ui.part.bodies[b]["solid"])
	return ui._selected_body() if ui._selected_body() != 0 else int(full[0]) if full.size() == 1 else 0

## A new sculpture: a ball of clay, or a copy of a solid.
func _ask_sculpture() -> void:
	if ui.active != 0:
		ui.toast("Complete the sketch first.", true)
		return
	var full: Array = ui.part.bodies.keys().filter(func(b: int) -> bool: return ui.part.bodies[b]["solid"])
	if full.is_empty():
		_sculpt(ui.clay.start)
		return
	var b: int = ui._selected_body() if ui._selected_body() != 0 else int(full[0]) if full.size() == 1 else 0
	var l := [["Ball of clay", _sculpt.bind(ui.clay.start), Color("20734a")], ["Copy of %s" % ui.part.solid_name(b) if b != 0 else "Copy of all solids", _sculpt.bind(ui.clay.start_from.bind([b] if b != 0 else full))], ["Cancel", func() -> void: ui.table.visible = false]]
	ui.message("New sculpture", "Start with a ball of clay, or with clay that has the shape of a solid. The solid does not change. To change an old sculpture, open the history.", l)

func _sculpt(start: Callable) -> void:
	ui.mesh.finish()
	if ui.lesson.on and ui.lesson.id != "sculpture":
		ui.lesson.stop(false)
	ui.part.cancel()
	ui.part.sel.clear()
	ui.part._no_arrows()
	ui.section.stop()
	ui.table.visible = false
	start.call()

## The clay becomes a solid with flat faces. The sculpture stays in the part, but it is hidden.
func import_clay(path: String) -> void:
	if ui.importing != 0:   # The sculpture stays open.
		ui.toast("The app still reads the last file.", true)
		return
	ui.clay.finish(true)
	ui.save_needed.emit()
	var r: Dictionary = ui.exec({"cmd": "import", "path": path})
	if r.get("ok", false):
		ui.exchange._import_type = "clay"
		ui.exchange._clay_file = path   # The worker of the core reads the file later. _import_end() deletes it.
		ui.importing = int(r["feature"])

func _on_clay_row(k: String, i: int) -> void:
	var s: Dictionary = ui.clay._data(i)
	if s.is_empty():
		return
	match k:
		"clay_edit":
			if ui.active != 0 or ui.scan.active:
				ui.toast("Complete the sketch first." if ui.active != 0 else "Close the scan first.", true)
			else:
				_sculpt(ui.clay.edit.bind(i))
		"clay_how":
			var all: Array = SculptEditor.HOW.keys()
			ui.exec({"cmd": "sculpture.set", "sculpture": i, "how": all[(all.find(s["how"]) + 1) % all.size()]})
			ui._show_table("history", false)
		"clay_hide":
			ui.exec({"cmd": "sculpture.set", "sculpture": i, "hidden": not s["hidden"]})
			ui._show_table("history", false)
		"clay_kill":
			ui.exec({"cmd": "sculpture.delete", "sculpture": i})
			ui.toast("Delete: complete. Push X to undo.")
			ui._show_table("history", false)
		"clay_name":
			ui.ask_text("Name of the sculpture", s["name"], func(n: String) -> void:
				ui.exec({"cmd": "sculpture.set", "sculpture": i, "name": n})
				ui._show_table("history", false))

## Opens a point cloud. The part stays open, but it is not visible.
func open_scan(path: String) -> void:
	ui.mesh.finish()
	ui.clay.finish()
	if ui.active != 0:
		ui.toast("Complete the sketch first.", true)
		return
	ui.view.least = 0.0002   # A landscape of 1 km must fit in front of the user.
	if not ui.scan.open(path):
		if not ui.scan.active:
			ui.view.least = ui.view.SMALLEST
		return
	if ui.lesson.on:
		ui.lesson.stop(false)
	ui.part.cancel()
	ui.part.sel.clear()
	ui.part._no_arrows()
	ui.section.stop()
	ui.table.visible = false
	ui._mode_changed()

## The scan that belongs to the part: {file, unit, origin}, or empty.
func _linked() -> Dictionary:
	return ui.state.get("scan", {})

## The part file keeps the name of the visible scan.
func link_scan() -> void:
	var l: Dictionary = ui.scan.link()
	if ui.state.has("scan") and not l.is_empty() and l != _linked():
		ui.exec(l.merged({"cmd": "scan.set"}))

## The user saved the scan in a new file.
func scan_saved() -> void:
	if ui.scan.shown or not _linked().is_empty():
		link_scan()
