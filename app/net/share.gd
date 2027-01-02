# SPDX-License-Identifier: LGPL-2.1-or-later
# The table "This headset": the page for a browser (upload_server.gd) and the SFTP server of the library VrNet.
# Both are off when the app starts. They start only if the user set a user name and a password.
extends RefCounted

const U := preload("res://vr/util.gd")
const UploadServer := preload("upload_server.gd")

const BUTTONS := ["share", "share_user", "share_password", "share_page", "share_sftp"]
const LENGTH := 8             # Characters of a password
const PORT := 2222            # Android does not permit port 22.

var ui: Node3D
var network: RefCounted       # network.gd
var file := "user://share.cfg"
var key_file := "user://share_key"
var page := UploadServer.new()
var user := ""
var hashes := {}              # See UploadServer.hash_login(). The password itself is not saved.
var _sftp := {}               # The state of the SFTP server. {}: off
var _got: Array[String] = []  # The files that arrived. The newest is first.
var _drawn := 0
var _text := ""               # The progress in the table

func setup() -> void:
	var c := ConfigFile.new()
	if c.load(file) == OK:
		user = c.get_value("login", "user", "")
		hashes = c.get_value("login", "hashes", {})

func ready() -> bool:
	return user != "" and not hashes.is_empty()

func running() -> bool:
	return page.running() or not _sftp.is_empty()

func stop() -> void:
	page.stop()
	if not _sftp.is_empty():
		network.servers.node().share_stop()
		_sftp = {}

## The address of the headset, or ""
func address() -> String:
	var n: RefCounted = network.servers.node()
	var a: String = n.address() if n != null else ""   # The network that the headset uses now
	return a if UploadServer.is_local(a) and not a.begins_with("127.") else UploadServer.own_address()

func rows() -> Array:
	var out: Array = []
	var line := func(t: String, col: Color = U.C_TEXT) -> void:
		for l: String in ui.hand_panel._wrap(t, 730.0, 28):
			out.append([{"text": l, "w": 1.0, "col": col}])
	out.append([{"text": "User name", "w": 0.3, "col": U.C_DIM}, {"id": "share_user", "text": user if user != "" else "Set a name", "w": 0.7}])
	out.append([{"text": "Password", "w": 0.3, "col": U.C_DIM}, {"id": "share_password", "text": "••••••" if not hashes.is_empty() else "Set a password", "w": 0.7}])
	var switch := func(id: String, t: String, on: bool) -> void:
		out.append([{"text": t, "w": 0.7}, {"id": id, "text": "On" if on else "Off", "w": 0.3, "align": 1, "bg": Color("20734a") if on else U.C_KEY}])
	var a := address() if running() else ""
	switch.call("share_page", "Page for a browser", page.running())
	if page.running() and a != "":
		out.append([{"text": "http://%s:%d" % [a, page.port], "w": 1.0, "col": U.C_ACCENT}])
	if network.servers.available():
		switch.call("share_sftp", "SFTP server", not _sftp.is_empty())
		if not _sftp.is_empty() and a != "":
			out.append([{"text": "sftp://%s@%s:%d" % [user, a, _sftp["port"]], "w": 1.0, "col": U.C_ACCENT}])
			line.call("Fingerprint: " + str(_sftp["key"]), U.C_DIM)
	if not running():
		line.call("Other devices in your network can then copy files to this headset." if ready() else "Set a user name and a password first. Then you can set a switch to On.", U.C_DIM)
	elif a == "":
		line.call("The headset has no address. Connect it to your Wi-Fi network.", U.C_ACCENT)
	else:
		line.call("Do not take the headset off during a copy.", U.C_DIM)
	for p in page.progress():
		out.append([{"text": p["name"], "w": 0.75}, {"text": "%d %%" % int(100.0 * p["part"]), "w": 0.25, "align": 1}])
	for p: Dictionary in _sftp.get("now", []):
		out.append([{"text": p["name"], "w": 0.75}, {"text": String.humanize_size(p["bytes"]), "w": 0.25, "align": 1}])
	for n in _got:
		if FileAccess.file_exists(ui.part_files._path(n)):
			out.append([{"text": n, "w": 0.7}, network._button(n)])
	return ["This headset as a server", out, [{"id": "network", "text": "Network", "w": 0.4, "align": 1}]]

func press(k: String, _a: String) -> void:
	match k:
		"share_user":
			_ask_user(_show)
			return
		"share_password":
			_ask_password(_show)
			return
		"share_page":
			if page.running():
				page.stop()
			else:
				_with_login(_start_page)
				return
		"share_sftp":
			if not _sftp.is_empty():
				network.servers.node().share_stop()
				_sftp = {}
			else:
				_with_login(_start_sftp)
				return
	ui._show_table("share", k == "share")

func _show() -> void:
	ui._show_table("share", not ui.table.visible or ui._table_kind != "share")

## Asks for the missing parts of the login, and then does the command.
func _with_login(done: Callable) -> void:
	if user == "":
		_ask_user(func() -> void: _with_login(done))
	elif hashes.is_empty():
		_ask_password(func() -> void: _with_login(done))
	else:
		done.call()
		_show()

func _ask_user(done: Callable) -> void:
	ui.ask_text("User name for this headset", user, func(t: String) -> void:
		t = t.strip_edges()
		if RegEx.create_from_string("^[A-Za-z0-9._-]{1,32}$").search(t) == null:
			ui.toast("Use 1 to 32 letters, digits, points or lines, without spaces.", true)
			return
		if t != user:   # The saved data of the password contains the name.
			user = t
			hashes = {}
			_changed()
		done.call())
	ui.keypad.shift = false
	ui.keypad.refresh_keys()

func _ask_password(done: Callable) -> void:
	if user == "":
		_ask_user(func() -> void: _ask_password(done))
		return
	ui.ask_text("New password, %d characters or more" % LENGTH, "", func(t: String) -> void:
		if t.length() < LENGTH or RegEx.create_from_string("^[\\x20-\\x7e]+$").search(t) == null or t.to_lower() == user.to_lower():
			ui.toast("Use %d or more letters, digits or signs, and not the user name." % LENGTH, true)
			return
		hashes = UploadServer.hash_login(user, t)
		_changed()
		done.call())
	ui.keypad.shift = false
	ui.keypad.refresh_keys()

## A new login is valid immediately, so the servers stop.
func _changed() -> void:
	if running():
		stop()
		ui.toast("The switches are off, because the login changed.")
	var c := ConfigFile.new()
	c.set_value("login", "user", user)
	c.set_value("login", "hashes", hashes)
	if c.save(file) != OK:
		ui.toast("The app cannot save the login.", true)

func _start_page() -> void:
	page.folder = ProjectSettings.globalize_path(ui.files_dir)
	page.types = network.types()
	page.free_name = network.free_name
	page.user = user
	page.hashes = hashes
	if not page.start():
		ui.toast("The page did not start. Connect the headset to your Wi-Fi network, and try again.", true)

func _start_sftp() -> void:
	DirAccess.make_dir_recursive_absolute(ui.files_dir)
	var n: RefCounted = network.servers.node()
	var e: String = n.share_start({"folder": ProjectSettings.globalize_path(ui.files_dir), "key_file": ProjectSettings.globalize_path(key_file), "user": user, "realm": UploadServer.REALM,
		"hash": hashes["SHA-256"], "types": PackedStringArray(network.types()), "spare": UploadServer.SPARE, "port": PORT})
	if e != "":
		ui.toast(e + ".", true)
		return
	_sftp = n.share_state()

## Call this in each frame.
func update() -> void:
	if not running():
		return
	var new := page.take_done()
	if not _sftp.is_empty():
		_sftp = network.servers.node().share_state()
		new.append_array(_sftp["done"])
	for n in new:
		_got.push_front(n)
		ui.toast("%s is in the headset." % n)
		_drawn = 0
		_text = ""
	var now := Time.get_ticks_msec()
	if ui.table.visible and ui._table_kind == "share" and now - _drawn > 250:
		_drawn = now
		var t := str([page.progress().map(func(p: Dictionary) -> String: return "%s %d" % [p["name"], int(100.0 * p["part"])]), _sftp.get("now", []), _got.size()])
		if t != _text:
			_text = t
			ui._show_table("share", false)
