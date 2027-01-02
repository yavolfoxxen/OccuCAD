# SPDX-License-Identifier: LGPL-2.1-or-later
## Tests the upload page with a direct connection to the server, and the table of the network.
## Run: godot --headless --path app -s res://tests/upload_test.gd
extends SceneTree

const Server := preload("res://net/upload_server.gd")
const Network := preload("res://net/network.gd")

var count := 0
var fails := 0
var folder := OS.get_user_data_dir().path_join("upload_test_%d" % OS.get_process_id())

func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: ", what)

func _initialize() -> void:
	run.call_deferred()

## Sends the bytes and gives the full answer. cut: closes the connection after the first answer, or after 0.3 s.
func ask(port: int, data: PackedByteArray, cut := false) -> String:
	var s := StreamPeerTCP.new()
	s.connect_to_host("127.0.0.1", port)
	var out := PackedByteArray()
	var end := Time.get_ticks_msec() + 5000
	while Time.get_ticks_msec() < end:
		s.poll()
		if s.get_status() == StreamPeerTCP.STATUS_CONNECTED:
			if not data.is_empty():
				data = data.slice(int(s.put_partial_data(data)[1]))
			elif cut and (not out.is_empty() or Time.get_ticks_msec() > end - 4700):
				break
			if s.get_available_bytes() > 0:
				out.append_array(s.get_partial_data(s.get_available_bytes())[1])
		elif s.get_status() != StreamPeerTCP.STATUS_CONNECTING:
			break
		OS.delay_msec(1)
	s.disconnect_from_host()
	return out.get_string_from_utf8()

var user := "me"
var password := "Secret pass,1\\"
var nonce := ""
var number := 0

## The field for the login (RFC 7616). The server gives the nonce.
func login(method: String, path: String, kind := "SHA-256") -> String:
	var h := func(t: String) -> String: return t.md5_text() if kind == "MD5" else t.sha256_text()
	number += 1
	var nc := "%08x" % number
	var r: String = h.call(":".join([h.call("%s:%s:%s" % [user, Server.REALM, password]), nonce, nc, "abc", "auth", h.call(method + ":" + path)]))
	return "Authorization: Digest username=\"%s\", realm=\"%s\", nonce=\"%s\", uri=\"%s\", algorithm=%s, qop=auth, nc=%s, cnonce=\"abc\", response=\"%s\"\r\n" % [user, Server.REALM, nonce, path, kind, nc, r]

func get_page(v: Object, path: String, more := "") -> String:
	return ask(v.port, ("GET %s HTTP/1.1\r\n%s\r\n" % [path, more]).to_utf8_buffer())

func new_nonce(v: Object) -> void:
	nonce = get_page(v, "/").get_slice("nonce=\"", 1).get_slice("\"", 0)

func put(v: Object, path: String, body: PackedByteArray, more := "", auth := true) -> String:
	var a := ("PUT %s HTTP/1.1\r\nHost: x\r\nContent-Length: %d\r\n%s%s\r\n" % [path, body.size(), login("PUT", path) if auth else "", more]).to_utf8_buffer()
	a.append_array(body)
	return ask(v.port, a)

func run() -> void:
	DirAccess.make_dir_recursive_absolute(folder)
	_names()
	_server()
	await _table()
	for f in DirAccess.get_files_at(folder):
		DirAccess.remove_absolute(folder.path_join(f))
	DirAccess.remove_absolute(folder)
	print("upload_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)

func _names() -> void:
	for l: Array in [["a b.STEP", "a b.step"], ["../../x/evil.stl", "evil.stl"], ["..\\..\\evil.stl", "evil.stl"], ["..stl", ""], [".hidden.stl", "hidden.stl"], ["no_type", ""], ["", ""],
			["a:b?.stl", "a_b_.stl"], ["a\u0001\n.stl", "a.stl"], ["Größe.stl", "Größe.stl"], ["x".repeat(300) + ".stl", "x".repeat(80) + ".stl"]]:
		check(Server.clean_name(l[0]) == l[1], "the name %s: %s" % [l[0].left(20), Server.clean_name(l[0])])
	for a: String in ["192.168.1.5", "10.0.0.1", "172.16.0.1", "172.31.9.9", "127.0.0.1", "::ffff:192.168.0.2"]:
		check(Server.is_local(a), a + " is local")
	for a: String in ["8.8.8.8", "172.32.0.1", "192.169.0.1", "100.64.0.1", "2001:db8::1", ""]:
		check(not Server.is_local(a), a + " is not local")

func _server() -> void:
	var v := Server.new()
	v.folder = folder
	v.types = ["stl", "step"]
	v.free_name = Network.free_name
	check(not v.start() and not v.running(), "no start without a login")
	v.user = user
	v.hashes = Server.hash_login(user, password)
	check(not str(v.hashes).contains(password) and v.start(), "the server starts")
	var body := Crypto.new().generate_random_bytes(3000000)
	var first := get_page(v, "/")
	check(first.begins_with("HTTP/1.1 401") and first.contains("algorithm=SHA-256") and first.contains("algorithm=MD5") and not first.contains("html"), "the page asks for the login")
	check(put(v, "/a.stl", body, "", false).begins_with("HTTP/1.1 401") and DirAccess.get_files_at(folder).is_empty(), "no file without the login")
	new_nonce(v)
	var page := get_page(v, "/", login("GET", "/"))
	check(page.begins_with("HTTP/1.1 200") and page.contains("\"stl,step\"") and page.strip_edges().ends_with("</html>"), "the page")
	check(get_page(v, "/", login("GET", "/", "MD5")).begins_with("HTTP/1.1 200"), "a browser that knows only MD5")
	var again := login("GET", "/")
	check(get_page(v, "/", again).begins_with("HTTP/1.1 200") and get_page(v, "/", again).contains("stale=true"), "a different computer cannot send the same login again")
	check(get_page(v, "/x", login("GET", "/")).begins_with("HTTP/1.1 401"), "a login for a different address")
	check(get_page(v, "/", "Authorization: Basic bWU6eA==\r\n").begins_with("HTTP/1.1 401"), "no login without protection of the password")
	check(put(v, "/a%20b.STL", body).begins_with("HTTP/1.1 201"), "a file")
	check(FileAccess.get_file_as_bytes(folder.path_join("a b.stl")) == body, "the file has the same bytes")
	check(put(v, "/A%20B.stl", "new".to_utf8_buffer(), "Expect: 100-continue\r\n").contains("100 Continue\r\n\r\nHTTP/1.1 201"), "the same name, and the answer that curl waits for")
	check(FileAccess.get_file_as_bytes(folder.path_join("a b.stl")) == body and FileAccess.get_file_as_string(folder.path_join("A B_1.stl")) == "new", "the first file stays")
	check(put(v, "/..%2F..%2Fout.stl", "x".to_utf8_buffer()).begins_with("HTTP/1.1 201") and FileAccess.file_exists(folder.path_join("out.stl")), "a name with folders stays in the folder")
	check(v.take_done() == (["a b.stl", "A B_1.stl", "out.stl"] as Array[String]), "the list of the files")
	check(put(v, "/a.exe", body).begins_with("HTTP/1.1 415"), "an unknown type")
	check(put(v, "/a.stl", PackedByteArray()).begins_with("HTTP/1.1 400"), "an empty file")
	check(ask(v.port, ("PUT /a.stl HTTP/1.1\r\n%sTransfer-Encoding: chunked\r\n\r\n" % login("PUT", "/a.stl")).to_utf8_buffer()).begins_with("HTTP/1.1 411"), "no size")
	check(ask(v.port, ("PUT /a.stl HTTP/1.1\r\n%sContent-Length: 9000000000000000\r\n\r\n" % login("PUT", "/a.stl")).to_utf8_buffer(), true).begins_with("HTTP/1.1 507"), "no space")
	check(ask(v.port, "OPTIONS /a.stl HTTP/1.1\r\n\r\n".to_utf8_buffer()).begins_with("HTTP/1.1 405"), "a page of a different server cannot send files")
	check(ask(v.port, "x".repeat(20000).to_utf8_buffer()).begins_with("HTTP/1.1 431"), "a long header")
	check(ask(v.port, "hello\r\n\r\n".to_utf8_buffer()).begins_with("HTTP/1.1 400"), "not HTTP")
	ask(v.port, ("PUT /cut.stl HTTP/1.1\r\n%sContent-Length: 1000\r\n\r\nabc" % login("PUT", "/cut.stl")).to_utf8_buffer(), true)
	OS.delay_msec(200)
	check(DirAccess.get_files_at(folder).size() == 3, "a copy that stops leaves no file: %s" % [DirAccess.get_files_at(folder)])
	check(get_page(v, "/favicon.ico", login("GET", "/favicon.ico")).begins_with("HTTP/1.1 404"), "no icon")
	password += "x"
	for i in Server.TRIES:
		get_page(v, "/", login("GET", "/"))
	password = password.trim_suffix("x")
	check(get_page(v, "/", login("GET", "/")).begins_with("HTTP/1.1 429"), "too many incorrect passwords")
	var p := v.port
	v.stop()
	check(not v.running() and ask(p, "GET / HTTP/1.1\r\n\r\n".to_utf8_buffer()) == "", "the server stops")
	check(v.start() and get_page(v, "/", login("GET", "/")).contains("stale=true"), "a login from before the new start")
	new_nonce(v)
	check(get_page(v, "/", login("GET", "/")).begins_with("HTTP/1.1 200"), "a new start after too many incorrect passwords")
	v.stop()

func type(v: Node, t: String) -> void:
	v.keypad.enter(t, true)
	v.keypad.key("ok")

func cell(v: Node, id: String) -> String:
	for r: Array in v.table.rows:
		for c: Dictionary in r:
			if c.get("id", "") == id:
				return c["text"]
	return ""

func _table() -> void:
	var cad := ClassDB.instantiate("VrCad") as Node
	root.add_child(cad)
	var v: Node = load("res://vr/vr_root.tscn").instantiate()
	v.simulated = true   # Do not read the controllers.
	root.add_child(v)
	v.set_process(false)
	v.setup(cad)
	v.files_dir = folder
	var h: RefCounted = v.network.share
	h.file = folder.path_join("share.cfg")
	h.key_file = folder.path_join("share_key")
	h.user = ""
	h.hashes = {}
	v._show_table("imports")
	check(v.table.footer.any(func(c: Dictionary) -> bool: return c.get("id", "") == "network"), "the button in the table of the imports")
	v._on_table("network")
	check(v.table.footer.any(func(c: Dictionary) -> bool: return c.get("id", "") == "share"), "the button for this headset")
	v._on_table("share")
	check(cell(v, "share_page") == "Off" and cell(v, "share_sftp") == "Off" and not h.running(), "the switches are off")
	v._on_table("share_page")
	check(v.keypad.visible and v.keypad.title.begins_with("User name") and not h.running(), "first a user name")
	type(v, "my name")
	check(h.user == "" and not h.running(), "a name with a space")
	v._on_table("share_page")
	type(v, "me")
	check(v.keypad.visible and v.keypad.title.begins_with("New password") and not h.running(), "then a password")
	type(v, "short")
	check(h.hashes.is_empty() and not h.running(), "a short password")
	v._on_table("share_page")
	type(v, password)
	var s: Object = h.page
	check(s.running() and cell(v, "share_page") == "On" and cell(v, "share_sftp") == "Off" and "stl" in s.types and "vrcad" in s.types, "the page starts")
	check(not FileAccess.get_file_as_string(h.file).contains("Secret"), "the file does not contain the password")
	new_nonce(s)
	put(s, "/table.brep", "text".to_utf8_buffer())
	v.network.update()
	check(v._toast.begins_with("table.brep"), "the message: " + v._toast)
	check(v.table.rows.any(func(r: Array) -> bool: return r[-1].get("id", "") == "import:table.brep"), "the button of the new file")
	check(v.network._button("x.vrcad")["id"] == "open:x" and v.network._button("x.las")["id"] == "scan:x.las", "the buttons for a part and a scan")
	if Server.own_address() != "":
		check(v.table.rows.any(func(r: Array) -> bool: return r[0]["text"].begins_with("http://")) and not str(v.table.rows).contains("Secret"), "the address: %s" % [v.table.rows])
	await _sftp(v, h)
	v._on_table("share_page")
	check(not s.running() and h._sftp.has("port"), "the switches are independent")
	v._on_table("share_password")
	type(v, "a different one")
	check(not h.running() and cell(v, "share_sftp") == "Off", "a new password stops the servers")
	var other: RefCounted = h.get_script().new()
	other.file = h.file
	other.setup()
	check(other.ready() and not other.running(), "after a new start of the app, the login stays and the switches are off")
	v._on_table("share_page")
	v._on_table("share_sftp")
	check(h.page.running() and not h._sftp.is_empty(), "the switches use the saved login")
	v.queue_free()   # The threads must also stop when the app closes.
	await process_frame

## The app connects to its own SFTP server.
func _sftp(v: Node, h: RefCounted) -> void:
	v._on_table("share_sftp")
	check(cell(v, "share_sftp") == "On" and h._sftp["key"].begins_with("SHA256:"), "the SFTP server starts: %s" % [h._sftp])
	var c: RefCounted = ClassDB.instantiate("VrNet")
	var o := {"cmd": "open", "type": "sftp", "host": "127.0.0.1", "port": h._sftp["port"], "user": "me", "password": password, "key": h._sftp["key"]}
	c.exec(o)
	c.exec({"cmd": "list", "path": "/"})
	c.exec({"cmd": "get", "path": "/table.brep", "to": folder.path_join("copy.brep")})
	while c.is_busy():
		await process_frame
	var l: Array = c.poll()
	check(l.size() == 3 and l[0]["ok"] and l[1]["ok"] and l[1]["list"].any(func(e: Dictionary) -> bool: return e["name"] == "table.brep"), "the list of the SFTP server: %s" % [l])
	check(FileAccess.get_file_as_string(folder.path_join("copy.brep")) == "text", "a copy from the SFTP server")
	v.network.update()
	check(h._sftp["clients"] == 1, "one client")
