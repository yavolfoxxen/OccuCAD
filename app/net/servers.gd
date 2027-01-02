# SPDX-License-Identifier: LGPL-2.1-or-later
# The saved servers and their folders: SFTP, SSH shell, FTP, FTPS and Samba. The library VrNet does the connection (docs/NETWORK.md).
# The app saves a password only if the user asks for it, with a key of the Android Keystore. Passwords do not go into the log.
extends RefCounted

const U := preload("res://vr/util.gd")
const UploadServer := preload("upload_server.gd")

const TYPES := {"smb": "Samba, Windows", "sftp": "SFTP", "shell": "SSH shell", "ftps": "FTP with TLS", "ftp": "FTP"}
const PORTS := {"smb": 445, "sftp": 22, "shell": 22, "ftps": 21, "ftp": 21}
const FIELDS := {"name": "Name", "type": "Type", "host": "Address", "port": "Port", "user": "User name", "password": "Password"}
const SAVED := ["name", "type", "host", "port", "user", "secret", "key", "path"]   # "secret": the encrypted password. "password" stays only in the memory.
const BUTTONS := ["net_add", "net_open", "net_edit", "net_set", "net_clear", "net_delete", "net_dir", "net_get", "net_up", "net_stop", "net_keep"]
const AFTER := 60000   # Milliseconds. The connection stays for this time after the user closes the table.
const TEMP := "server_%d.part"

var ui: Node3D
var network: RefCounted        # network.gd
var file := "user://servers.cfg"
var list: Array[Dictionary] = []
var seal := _seal              # The tests replace these two functions, because a PC has no Android Keystore.
var unseal := _unseal
var _net: RefCounted           # VrNet. Its thread starts with the first connection.
var _edit := -1                # Index of the server in the table "server"
var _now := -1                 # Index of the open server
var _home := "/"
var _path := "/"
var _want := ""                # The folder that the app waits for
var _items: Array = []         # The content of the folder
var _others := 0               # Files that the app cannot read
var _copies := {}              # Copies that wait or operate: number -> name on the server
var _ready := {}               # Path on the server -> name in the app
var _number := 0
var _oldest := 0               # The app ignores older results.
var _seen := 0
var _drawn := 0

static func available() -> bool:
	return ClassDB.class_exists("VrNet")

func setup() -> void:
	var c := ConfigFile.new()
	if c.load(file) != OK:
		return
	for s in c.get_sections():
		var d := {"password": ""}
		for k: String in SAVED:
			d[k] = c.get_value(s, k, 0 if k == "port" else "")
		if TYPES.has(d["type"]):
			list.append(d)

func _save() -> void:
	var c := ConfigFile.new()
	for i in list.size():
		for k: String in SAVED:
			c.set_value("server_%d" % i, k, list[i][k])
	if c.save(file) != OK:
		ui.toast("The app cannot save the server.", true)

func node() -> RefCounted:
	if _net == null and available():
		_net = ClassDB.instantiate("VrNet")
		for f in DirAccess.get_files_at(ui.files_dir):   # The app stopped during a copy.
			if f.begins_with("server_") and f.get_extension() == "part":
				DirAccess.remove_absolute(ui.files_dir.path_join(f))
	return _net

## The rows of the saved servers, for the table of the network
func rows() -> Array:
	var out: Array = []
	for i in list.size():
		out.append([{"id": "net_open:%d" % i, "text": _name(list[i]), "w": 0.5}, {"text": TYPES[list[i]["type"]], "w": 0.3, "col": U.C_DIM}, {"id": "net_edit:%d" % i, "text": "Edit", "w": 0.2, "align": 1}])
	return out

static func _name(s: Dictionary) -> String:
	return s["name"] if s["name"] != "" else s["host"] if s["host"] != "" else "New server"

## The table of one server
func server_rows() -> Array:
	var back := {"id": "network", "text": "Network", "w": 0.3, "align": 1}
	if _edit < 0 or _edit >= list.size():
		return ["Server", [], [back]]
	var s := list[_edit]
	var out: Array = []
	for k: String in FIELDS:
		var t := str(s[k])
		if k == "type":
			t = TYPES[t]
		elif k == "port" and int(s[k]) == 0:
			t = "%d (usual)" % PORTS[s["type"]]
		elif k == "password":
			t = "•••••• saved" if s["secret"] != "" else "•••••• until the app closes" if t != "" else "Ask each time" if s["user"] != "" else ""
		elif k == "user" and t == "":
			t = "No name (guest)"
		var row := [{"text": FIELDS[k], "w": 0.28, "col": U.C_DIM}, {"id": "net_set:" + k, "text": t, "w": 0.72}]
		if k == "user" and s["user"] != "" or k == "password" and (s["password"] != "" or s["secret"] != "") or k == "port" and int(s[k]) != 0:
			row[1]["w"] = 0.52
			row.append({"id": "net_clear:" + k, "text": "Clear", "w": 0.2, "align": 1})
		out.append(row)
	if s["user"] != "":
		var on: bool = s["secret"] != ""
		out.append([{"text": "Save the password", "w": 0.7, "col": U.C_DIM}, {"id": "net_keep:%d" % _edit, "text": "On" if on else "Off", "w": 0.3, "align": 1, "bg": Color("20734a") if on else U.C_KEY}])
	if s["type"] == "ftp":
		out.append([{"text": "No encryption: others can read the password.", "w": 1.0, "col": U.C_ACCENT}])
	return ["Server: " + _name(s), out, [back, {"id": "net_delete", "text": "Delete", "w": 0.3, "align": 1, "bg": Color("4a3340")},
		{"id": "net_open:%d" % _edit, "text": "Connect", "w": 0.4, "align": 1, "bg": Color("20734a"), "off": s["host"] == ""}]]

## The table of a folder on the server
func folder_rows() -> Array:
	var out: Array = []
	var busy := not _copies.is_empty() or _want != ""
	if not _copies.is_empty():
		var p: float = node().progress()
		var t := "Copy of %s" % str(_copies.values()[0]).get_file()
		out.append([{"text": t, "w": 0.75, "col": U.C_ACCENT}, {"text": "%d %%" % int(p * 100.0) if p >= 0.0 else "...", "w": 0.25, "align": 1, "col": U.C_ACCENT}])
	elif _want != "":
		out.append([{"text": "The app reads the folder. Wait.", "w": 1.0, "col": U.C_ACCENT}])
	if _now >= 0 and _now < list.size() and _want == "" and list[_now]["password"] != "" and list[_now]["secret"] == "" and not _no_keep:
		out.append([{"text": "Save the password of this server?", "w": 0.7}, {"id": "net_keep:%d" % _now, "text": "Save", "w": 0.3, "align": 1, "bg": Color("20734a")}])
	if _now >= 0 and _path != "/":
		out.append([{"id": "net_up", "text": "Folder above", "w": 1.0}])
	for i in _items.size():
		var e: Dictionary = _items[i]
		if e["folder"]:
			out.append([{"text": "Folder", "w": 0.16, "col": U.C_DIM}, {"id": "net_dir:%d" % i, "text": e["name"], "w": 0.84}])
			continue
		var p := _path.path_join(e["name"])
		var here: String = _ready.get(p, "")
		if here != "" and FileAccess.file_exists(ui.part_files._path(here)):
			out.append([{"text": e["name"], "w": 0.7}, network._button(here)])
		else:
			out.append([{"id": "net_get:%d" % i, "text": e["name"], "w": 0.7, "off": p in _copies.values()}, {"text": "Waits" if p in _copies.values() else String.humanize_size(int(e["size"])) if int(e["size"]) >= 0 else "", "w": 0.3, "col": U.C_DIM}])
	if _others > 0:
		out.append([{"text": "1 other file, not for this app" if _others == 1 else "%d other files, not for this app" % _others, "w": 1.0, "col": U.C_DIM}])
	elif _items.is_empty() and not busy:
		out.append([{"text": "The folder is empty.", "w": 1.0, "col": U.C_DIM}])
	var title := _path.trim_suffix("/").get_file()
	return [title if title != "" else _name(list[_now]) if _now >= 0 and _now < list.size() else "Folder", out,
		[{"id": "network", "text": "Network", "w": 0.3, "align": 1}, {"id": "net_stop", "text": "Stop", "w": 0.3, "align": 1, "off": not busy}]]

func press(k: String, a: String) -> void:
	match k:
		"net_add":
			list.append({"name": "", "type": "smb", "host": "", "port": 0, "user": "", "password": "", "secret": "", "key": "", "path": ""})
			_edit = list.size() - 1
			ui._show_table("server", false)
			_ask_field("host")
		"net_edit":
			_edit = int(a)
			ui._show_table("server", false)
		"net_set":
			_ask_field(a)
		"net_clear":
			_change(a, 0 if a == "port" else "")
		"net_delete":
			_delete()
		"net_open":
			_open(int(a))
		"net_dir":
			_go(_path.path_join(_items[int(a)]["name"]))
		"net_up":
			_go(_path.trim_suffix("/").get_base_dir())
		"net_get":
			_get_file(_items[int(a)])
		"net_keep":
			_keep(int(a))
		"net_stop":
			_forget()
			_net.exec({"cmd": "stop"})
			ui._show_table("folder", false)

## Saves the password with encryption, or removes the saved password.
func _keep(i: int) -> void:
	var s := list[i]
	var kind: String = ui._table_kind
	if s["secret"] != "":
		s["password"] = unseal.call(s["secret"])
		s["secret"] = ""
	elif s["password"] == "":
		ui.ask_text("Password of %s" % _name(s), "", func(p: String) -> void:
			s["password"] = p
			if p != "":
				_keep(i))
		ui.keypad.shift = false
		ui.keypad.refresh_keys()
		return
	else:
		s["secret"] = seal.call(s["password"])
		if s["secret"] == "":
			_no_keep = true
			ui.toast("This device cannot encrypt the password, so the app does not save it.", true)
	_save()
	ui._show_table(kind, false)

func _seal(text: String) -> String:
	var n := node()
	return Marshalls.raw_to_base64(n.seal(text.to_utf8_buffer())) if n != null else ""

func _unseal(text: String) -> String:
	var n := node()
	return (n.unseal(Marshalls.base64_to_raw(text)) as PackedByteArray).get_string_from_utf8() if n != null else ""

func _ask_field(k: String) -> void:
	var s := list[_edit]
	if k == "type":
		var l := TYPES.keys()
		_change(k, l[(l.find(s[k]) + 1) % l.size()])
		return
	var t := "" if k == "password" or k == "port" and int(s[k]) == 0 else str(s[k])
	ui.ask_text({"name": "Name of the server", "host": "Address of the server, for example 192.168.1.10", "port": "Port", "user": "User name", "password": "Password"}[k], t, func(v: String) -> void:
		if k == "port" and not (v.is_valid_int() and int(v) > 0 and int(v) < 65536):
			ui.toast("The port is a number from 1 to 65535.", true)
			return
		_change(k, int(v) if k == "port" else v))
	ui.keypad.shift = false
	ui.keypad.signs = k in ["host", "port"] and t == ""   # These keys have the numbers and the point.
	ui.keypad.refresh_keys()

func _change(k: String, v: Variant) -> void:
	var s := list[_edit]
	if k == "password" and s["secret"] != "":   # The switch stays on for a new password.
		s["secret"] = seal.call(v) if v != "" else ""
		s["password"] = "" if s["secret"] != "" else v
		_save()
	elif s[k] != v:
		s[k] = v
		if k in ["host", "user"]:   # A password must not go to a different server.
			s["password"] = ""
			s["secret"] = ""
		if k in ["type", "host", "port"]:   # This is possibly a different server.
			s["key"] = ""
			s["path"] = ""
		if k == "host":   # A shared address, for example \\192.168.1.10\parts
			var h := str(v).replace("\\", "/").trim_prefix("smb:").trim_prefix("sftp:").trim_prefix("ftps:").trim_prefix("ftp:").lstrip("/").rstrip("/")
			s["host"] = h.get_slice("/", 0)
			s["path"] = h.substr(h.find("/")) if "/" in h else ""
		_save()
	ui._show_table("server", false)

func _delete() -> void:
	var n := _edit
	ui.message("Delete the server", "The app forgets \"%s\" and its password. The files on the server stay." % _name(list[n]),
		[["Do not delete", func() -> void: ui._show_table("server", false)], ["Delete", func() -> void:
			close()
			list.remove_at(n)
			_edit = -1
			_save()
			ui._show_table("network", false), Color("7a2f3a")]])

func _open(i: int) -> void:
	var s := list[i]
	if s["host"] == "":
		press("net_edit", str(i))
		return
	var password: String = s["password"]
	if password == "" and s["secret"] != "":
		password = unseal.call(s["secret"])
		if password == "":
			s["secret"] = ""
			_save()
			ui.toast("The app cannot read the saved password. Type it again.", true)
	if s["user"] != "" and password == "":
		ui.ask_text("Password of %s" % _name(s), "", func(p: String) -> void:
			s["password"] = p
			if p != "":
				_open(i))
		ui.keypad.shift = false
		ui.keypad.refresh_keys()
		return
	if node() == null:
		return
	_forget()
	_now = i
	_items = []
	_others = 0
	_path = "/"
	_want = "/"
	_ready = {}
	_send({"cmd": "open", "type": s["type"], "host": s["host"], "port": int(s["port"]), "user": s["user"], "password": password, "key": s["key"]})
	ui._show_table("folder", ui._table_kind != "folder")

var _no_keep := false   # The device cannot encrypt a password.

func _send(c: Dictionary) -> int:
	_number += 1
	c["id"] = _number
	_seen = Time.get_ticks_msec()
	_net.exec(c)
	return _number

func _go(path: String) -> void:
	_want = path if path != "" else "/"
	_send({"cmd": "list", "path": _want})
	ui._show_table("folder", false)

func _get_file(e: Dictionary) -> void:
	var space := DirAccess.open(ui.files_dir)
	if space == null or space.get_space_left() < int(e["size"]) + UploadServer.SPARE:
		ui.toast("The storage of the headset is full.", true)
		return
	var p := _path.path_join(e["name"])
	if p in _copies.values():
		return
	var n := _send({"cmd": "get", "path": p, "to": ProjectSettings.globalize_path(ui.files_dir.path_join(TEMP % (_number + 1)))})
	_copies[n] = p
	ui._show_table("folder", false)

## The results of the old commands are not useful now.
func _forget() -> void:
	_oldest = _number + 1
	_copies.clear()
	_want = ""

func close() -> void:
	_forget()
	_now = -1
	_items = []
	if _net != null:
		_net.exec({"cmd": "close"})

## Call this in each frame.
func update() -> void:
	if _net == null:
		return
	for r: Dictionary in _net.poll():
		_result(r)
	var now := Time.get_ticks_msec()
	var shown: bool = ui.table.visible and ui._table_kind == "folder"
	if shown or not _copies.is_empty() or ui.table.visible and ui._table_kind == "message":
		_seen = now
	elif _now >= 0 and now - _seen > AFTER:
		close()
	if shown and not _copies.is_empty() and now - _drawn > 250:
		_drawn = now
		ui._show_table("folder", false)

func _result(r: Dictionary) -> void:
	var ok: bool = r["ok"]
	if int(r["id"]) < _oldest:
		if ok and r["cmd"] == "get":
			DirAccess.remove_absolute(r["to"])
		return
	match r["cmd"]:
		"open":
			if r.has("key"):
				_ask_key(r["key"])
			elif not ok:
				_failed(r["error"])
			else:
				_home = r["home"]
				var p: String = list[_now]["path"]
				_want = p if p != "" else _home
				_send({"cmd": "list", "path": _want})
		"list":
			if not ok:
				if _items.is_empty() and r["path"] != _home and _path == "/":   # The last folder does not exist now.
					_want = _home
					_send({"cmd": "list", "path": _home})
					return
				_want = ""
				ui.toast(r["error"] + ".", true)
			else:
				_want = ""
				_path = r["path"]
				var types: Array = network.types()
				var all: Array = r["list"]
				_items = all.filter(func(e: Dictionary) -> bool: return not str(e["name"]).begins_with(".") and (e["folder"] or str(e["name"]).get_extension().to_lower() in types))
				_others = all.filter(func(e: Dictionary) -> bool: return not e["folder"] and not str(e["name"]).get_extension().to_lower() in types).size()
				if list[_now]["path"] != _path:
					list[_now]["path"] = _path
					_save()
				ui.table.top = 0
			_refresh()
		"get":
			_copies.erase(int(r["id"]))
			if ok:
				_take(r["path"], r["to"])
			else:
				ui.toast("%s: %s." % [str(r["path"]).get_file(), r["error"]], true)
			_refresh()

func _refresh() -> void:
	if ui.table.visible and ui._table_kind == "folder":
		ui._show_table("folder", false)

## The file is complete. It gets a free name.
func _take(path: String, temp: String) -> void:
	var folder := ProjectSettings.globalize_path(ui.files_dir)
	var n: String = network.free_name(folder, UploadServer.clean_name(path))
	if DirAccess.rename_absolute(temp, folder.path_join(n)) != OK:
		DirAccess.remove_absolute(temp)
		ui.toast("The headset cannot write the file.", true)
		return
	_ready[path] = n
	ui.toast("%s is in the headset." % n)

func _failed(error: String) -> void:
	var i := _now
	close()
	if "password is not correct" in error:   # The app asks again.
		list[i]["password"] = ""
	ui.message("The connection did not work", "%s: %s." % [_name(list[i]), error], [["Edit the server", press.bind("net_edit", str(i)), Color("20734a")], ["Try again", _open.bind(i)], ["Close", func() -> void: ui.table.visible = false]])

func _ask_key(key: String) -> void:
	var i := _now
	var s := list[i]
	close()
	var yes := func() -> void:
		s["key"] = key
		_save()
		_open(i)
	var no := func() -> void: ui._show_table("network", false)
	if s["key"] == "":
		ui.message("This server is new", "The app connects to \"%s\" for the first time. Its fingerprint is %s. If you are in your own network, this is usually correct. The app did not send the password." % [_name(s), key], [["Trust this server", yes, Color("20734a")], ["Cancel", no]])
	else:
		ui.message("CAUTION: the server changed", "The fingerprint of \"%s\" is different: %s. If nobody installed the server again, a different computer possibly uses its address. The app did not send the password." % [_name(s), key], [["Cancel", no, Color("20734a")], ["Trust it", yes, Color("7a2f3a")]])
