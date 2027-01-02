# SPDX-License-Identifier: LGPL-2.1-or-later
## Tests the tables of the saved servers with direct calls. net/tests/servers.sh starts real servers and gives their data in OCCUNET_TEST.
## Run: godot --headless --path app -s res://tests/servers_test.gd
extends SceneTree

var count := 0
var fails := 0
var folder := OS.get_user_data_dir().path_join("servers_test_%d" % OS.get_process_id())
var v: Node
var s: RefCounted

func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: ", what)

func _initialize() -> void:
	run.call_deferred()

func type(t: String) -> void:
	v.keypad.enter(t, true)
	v.keypad.key("ok")

## Waits for the result of the last command.
func done() -> void:
	for i in 2000:
		await process_frame
		s.update()
		if not s._net.is_busy() and s._want == "" and s._copies.is_empty():
			s.update()
			if not s._net.is_busy():
				return
		OS.delay_msec(5)
	check(false, "the server needs too much time")

func has(id: String) -> bool:
	return v.table.rows.any(func(r: Array) -> bool: return r.any(func(c: Dictionary) -> bool: return c.get("id", "") == id))

func row_of(name_: String) -> Array:
	for r: Array in v.table.rows:
		if r.any(func(c: Dictionary) -> bool: return c.get("text", "") == name_):
			return r
	return [{}]

func run() -> void:
	DirAccess.make_dir_recursive_absolute(folder)
	var cad := ClassDB.instantiate("VrCad") as Node
	root.add_child(cad)
	v = load("res://vr/vr_root.tscn").instantiate()
	v.simulated = true   # Do not read the controllers.
	root.add_child(v)
	v.set_process(false)
	v.setup(cad)
	v.files_dir = folder
	s = v.network.servers
	s.file = folder.path_join("servers.cfg")
	s.list.clear()
	s.seal = func(t: String) -> String: return "x" + t.reverse()   # A PC has no Android Keystore.
	s.unseal = func(t: String) -> String: return t.substr(1).reverse()
	check(ClassDB.class_exists("VrNet"), "the library")
	await _tables()
	var live := OS.get_environment("OCCUNET_TEST").split("\n")
	if live.size() == 3:
		for k: Array in [["sftp", 2222, live[2]], ["shell", 2222, live[2]], ["ftp", 2121, live[2]], ["ftps", 2122, live[2]], ["smb", 4450, "/parts"]]:
			await _live(k[0], k[1], live[0], live[1], k[2])
	else:
		print("No real server: net/tests/servers.sh starts them.")
	for f in DirAccess.get_files_at(folder):
		DirAccess.remove_absolute(folder.path_join(f))
	DirAccess.remove_absolute(folder)
	print("servers_test: %d checks, %d failures" % [count, fails])
	v.queue_free()
	await process_frame
	quit(1 if fails > 0 else 0)

func _tables() -> void:
	v._show_table("network")
	check(v.table.footer.any(func(c: Dictionary) -> bool: return c.get("id", "") == "net_add"), "the button for a new server")
	v._on_table("net_add")
	check(v.keypad.visible and v.keypad.signs, "the address is the first question")
	type("\\\\127.0.0.1\\parts\\new")
	check(s.list[0]["host"] == "127.0.0.1" and s.list[0]["path"] == "/parts/new", "a Windows address: %s" % [s.list[0]])
	for k: String in ["sftp", "shell", "ftps", "ftp"]:
		v._on_table("net_set:type")
		check(s.list[0]["type"] == k and s.list[0]["path"] == "", "the next type: %s" % [s.list[0]])
	check(str(v.table.rows).contains("No encryption"), "the warning for FTP")
	v._on_table("net_set:port")
	type("99999")
	check(int(s.list[0]["port"]) == 0, "an incorrect port")
	v._on_table("net_set:port")
	type("1")
	v._on_table("net_set:user")
	type("me")
	v._on_table("net_set:password")
	type("Secret 1")
	check(not v.table.rows.any(func(r: Array) -> bool: return r.any(func(c: Dictionary) -> bool: return "Secret" in str(c.get("text", "")))), "the table hides the password")
	var again: RefCounted = s.get_script().new()
	again.file = s.file
	again.setup()
	check(again.list[0]["host"] == "127.0.0.1" and again.list[0]["user"] == "me" and again.list[0]["password"] == "" and not FileAccess.get_file_as_string(s.file).contains("Secret"), "the file keeps the server without the password: %s" % [again.list])
	v._on_table("net_keep:0")
	again.list.clear()
	again.setup()
	check(again.list[0]["secret"] == "x1 terceS" and not FileAccess.get_file_as_string(s.file).contains("Secret 1"), "the encrypted password")
	s.list[0]["password"] = ""
	v._on_table("net_keep:0")
	check(s.list[0]["secret"] == "" and s.list[0]["password"] == "Secret 1" and not FileAccess.get_file_as_string(s.file).contains("terceS"), "the switch removes the saved password")
	s.seal = func(_t: String) -> String: return ""
	v._on_table("net_keep:0")
	check(s.list[0]["secret"] == "" and v._toast_bad and not FileAccess.get_file_as_string(s.file).contains("Secret"), "no encryption: the app does not save the password")
	s._no_keep = false
	s.seal = func(t: String) -> String: return "x" + t.reverse()
	v._on_table("net_keep:0")
	v._on_table("net_set:host")
	type("127.0.0.2")
	check(s.list[0]["secret"] == "" and s.list[0]["password"] == "", "a password does not go to a different server")
	v._on_table("net_set:host")
	type("127.0.0.1")
	v._on_table("net_set:password")
	type("Secret 1")
	v._on_table("net_open:0")
	check(v._table_kind == "folder", "the table of the folder")
	await done()
	check(v._table_kind == "message" and not v._table_kind == "folder", "no server at this port: " + v._table_kind)
	v._on_table("answer:0")
	check(v._table_kind == "server", "the way back to the data of the server")
	v._on_table("net_clear:password")
	v._on_table("net_open:0")
	check(v.keypad.visible and v.keypad.title.begins_with("Password"), "the question for the password")
	v.keypad.cancel()
	v._on_table("net_delete")
	v._on_table("answer:1")
	check(s.list.is_empty() and v._table_kind == "network", "the server is deleted")

## The full way with a real server: a new key, the folder, a copy, and the message after a change of the key.
func _live(kind: String, port: int, user: String, password: String, path: String) -> void:
	s.list.assign([{"name": kind, "type": kind, "host": "127.0.0.1", "port": port, "user": user, "password": "", "secret": "", "key": "", "path": path + "/old"}])
	v._on_table("net_open:0")
	type(password)
	await done()
	if kind in ["sftp", "shell", "ftps"]:
		check(v._table_kind == "message" and "SHA256:" in str(v.questions._message["text"]), kind + ": the question about the key")
		v._on_table("answer:0")
		await done()
		check(s.list[0]["key"].begins_with("SHA256:"), kind + ": the key is saved")
	check(s.list[0]["secret"] == "" and not FileAccess.get_file_as_string(s.file).contains(password), kind + ": the app does not save the typed password")
	check(has("net_keep:0"), kind + ": the question to save the password")
	v._on_table("net_keep:0")
	check(s.list[0]["secret"] != "" and not has("net_keep:0"), kind + ": the app saves the password")
	s.list[0]["password"] = ""
	check(v._table_kind == "folder" and s._path == s._home, "%s: the first folder, because the last one does not exist: %s" % [kind, s._path])
	s._go(path)
	await done()
	check(row_of("my parts")[0].get("text") == "Folder" and s._others == 1, "%s: the folder: %s" % [kind, s._items])
	v._on_table(row_of("my parts")[1].get("id", ""))
	await done()
	check(s._path == path + "/my parts" and s._items.size() == 1, kind + ": the folder below")
	v._on_table("net_get:0")
	await done()
	var n := "c.stl" if kind == "sftp" else "c_%d.stl" % ["sftp", "shell", "ftp", "ftps", "smb"].find(kind)
	check(FileAccess.get_file_as_string(folder.path_join(n)) == "c\n" and has("import:" + n), "%s: the copy %s: %s" % [kind, n, v.table.rows])
	v._on_table("net_up")
	await done()
	check(s._path == path and s.list[0]["path"] == path, kind + ": the folder above")
	v._on_table(row_of("big.stl")[0].get("id", ""))
	check(not s._copies.is_empty(), kind + ": a copy waits")
	v._on_table("net_stop")
	await done()
	check(not FileAccess.file_exists(folder.path_join("big.stl")) and Array(DirAccess.get_files_at(folder)).all(func(f: String) -> bool: return not f.ends_with(".part")), kind + ": a stopped copy leaves no file")
	v._on_table(row_of("big.stl")[0].get("id", ""))
	await done()
	check(FileAccess.get_size(folder.path_join("big.stl")) == 30000000, kind + ": a copy after the stop")
	DirAccess.remove_absolute(folder.path_join("big.stl"))
	if s.list[0]["key"] != "":
		s.list[0]["key"] = "SHA256:other"
		v._on_table("net_open:0")
		check(not v.keypad.visible, kind + ": the saved password")
		await done()
		check(str(v.questions._message["title"]).begins_with("CAUTION"), kind + ": a different key")
	s.close()
