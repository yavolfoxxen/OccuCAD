# SPDX-License-Identifier: LGPL-2.1-or-later
# The table "Files from the network": the saved servers (servers.gd), and the way to the table of this headset (share.gd).
extends RefCounted

const U := preload("res://vr/util.gd")
const Servers := preload("servers.gd")
const Share := preload("share.gd")
const Exchange := preload("res://vr/exchange.gd")

const BUTTONS := ["network"]

var ui: Node3D
var servers := Servers.new()
var share := Share.new()

func setup() -> void:
	servers.ui = ui
	servers.network = self
	servers.setup()
	share.ui = ui
	share.network = self
	share.setup()

## The name for a new file. It does not replace a file.
static func free_name(folder: String, n: String) -> String:
	var used := {}
	for f in DirAccess.get_files_at(folder):
		used[f.to_lower()] = true
	var out := n
	var i := 1
	while used.has(out.to_lower()):
		out = "%s_%d.%s" % [n.get_basename(), i, n.get_extension()]
		i += 1
	return out

func types() -> Array:
	ui.scan.setup()   # This gives the file types of the scans.
	var l: Array = ["vrcad"] + Exchange.IMPORTS
	for e: String in ui.scan.extensions:
		if not e in l:
			l.append(e)
	return l

func rows() -> Array:
	var out: Array = servers.rows()
	if out.is_empty():
		for l: String in ui.hand_panel._wrap("\"This headset\": a PC or a phone in your network sends files to the headset." + (" \"Add a server\": the headset gets files with SFTP, FTP, Samba or from a shared Windows folder." if Servers.available() else ""), 730.0, 28):
			out.append([{"text": l, "w": 1.0}])
	var foot := [{"id": "imports", "text": "Import", "w": 0.25, "align": 1},
		{"id": "share", "text": "This headset: On" if share.running() else "This headset", "w": 0.4, "align": 1, "bg": Color("20734a")}]
	if Servers.available():
		foot.append({"id": "net_add", "text": "Add a server", "w": 0.35, "align": 1, "bg": Color("20734a")})
	return ["Files from the network", out, foot]

func _button(n: String) -> Dictionary:
	var t := n.get_extension()
	var id := "import:" + n
	if t == "vrcad":
		id = "open:" + n.get_basename()
	elif not (t in Exchange.IMPORTS and (t != "ply" or Exchange._is_mesh(ui.part_files._path(n)))):
		id = "scan:" + n
	return {"id": id, "text": "Import" if id.begins_with("import") else "Open", "w": 0.3, "align": 1, "bg": Color("20734a")}

func press(_k: String, _a: String) -> void:
	ui._show_table("network")

## Call this in each frame.
func update() -> void:
	servers.update()
	share.update()
