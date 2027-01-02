# SPDX-License-Identifier: LGPL-2.1-or-later
# The table "Files from the network": the upload page, and the saved servers (servers.gd).
extends RefCounted

const U := preload("res://vr/util.gd")
const UploadServer := preload("upload_server.gd")
const Servers := preload("servers.gd")
const Exchange := preload("res://vr/exchange.gd")

const BUTTONS := ["network", "net_page"]
const AFTER := 60000   # Milliseconds. The page stays active for this time after the user closes the table.

var ui: Node3D
var server := UploadServer.new()
var servers := Servers.new()
var _got: Array[String] = []   # The files of this session. The newest is first.
var _seen := 0                 # Time when the table was last open
var _drawn := 0
var _text := ""                # The progress in the table

func setup() -> void:
	servers.ui = ui
	servers.network = self
	servers.setup()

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
	var out: Array = []
	var lines := func(t: String) -> void:
		for l: String in ui.hand_panel._wrap(t, 730.0, 28):
			out.append([{"text": l, "w": 1.0}])
	if server.running():
		var a: String = servers.node().address() if Servers.available() else ""   # The network that the headset uses now
		if not UploadServer.is_local(a) or a.begins_with("127."):
			a = UploadServer.own_address()
		if a == "":
			lines.call("The headset has no address. Connect it to your Wi-Fi network.")
		else:
			out.append([{"text": "Open this page on a PC or a phone in the same network:", "w": 1.0, "col": U.C_DIM}])
			out.append([{"text": "http://%s:%d" % [a, server.port], "w": 0.66, "col": U.C_ACCENT}, {"text": "Code: " + server.code, "w": 0.34, "col": U.C_ACCENT}])
			out.append([{"text": "Do not take the headset off during the copy.", "w": 1.0, "col": U.C_DIM}])
		for p in server.progress():
			out.append([{"text": p["name"], "w": 0.8}, {"text": "%d %%" % int(100.0 * p["part"]), "w": 0.2, "align": 1}])
		for n in _got:
			if FileAccess.file_exists(ui.part_files._path(n)):
				out.append([{"text": n, "w": 0.7}, _button(n)])
	elif servers.list.is_empty():
		lines.call("A PC or a phone in the same network can send files to this headset with its browser. Push \"Start the page\"." + (" Or add a server: SFTP, FTP, Samba or a shared Windows folder." if Servers.available() else ""))
	out.append_array(servers.rows())
	var foot := [{"id": "imports", "text": "Import", "w": 0.25, "align": 1},
		{"id": "net_page", "text": "Stop the page" if server.running() else "Start the page", "w": 0.4, "align": 1, "bg": U.C_KEY if server.running() else Color("20734a")}]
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

func press(k: String, _a: String) -> void:
	if k == "net_page":
		if server.running():
			server.stop()
		else:
			_start()
	ui._show_table("network", k == "network")

func _start() -> void:
	server.folder = ProjectSettings.globalize_path(ui.files_dir)
	server.types = types()
	server.free_name = free_name
	_seen = Time.get_ticks_msec()
	if not server.start():
		ui.toast("The page did not start. Connect the headset to your Wi-Fi network, and try again.", true)

## Call this in each frame.
func update() -> void:
	servers.update()
	if not server.running():
		return
	var now := Time.get_ticks_msec()
	var shown: bool = ui.table.visible and ui._table_kind == "network"
	var l := server.progress()
	for n in server.take_done():
		_got.push_front(n)
		ui.toast("%s is in the headset." % n)
		_drawn = 0
		_text = ""
	if shown or not l.is_empty():
		_seen = now
	elif now - _seen > AFTER:
		server.stop()
		return
	if shown and now - _drawn > 250:
		_drawn = now
		var t := "%s %s" % [l.map(func(p: Dictionary) -> String: return "%s %d" % [p["name"], int(100.0 * p["part"])]), _got.size()]
		if t != _text:
			_text = t
			ui._show_table("network", false)
