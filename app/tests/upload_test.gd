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

func put(v: Object, path: String, body: PackedByteArray, more := "") -> String:
	var a := ("PUT %s HTTP/1.1\r\nHost: x\r\nContent-Length: %d\r\n%s\r\n" % [path, body.size(), more]).to_utf8_buffer()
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
	check(v.code.length() == 6 and v.start(), "the server starts")
	var c := "/" + v.code + "/"
	var body := Crypto.new().generate_random_bytes(3000000)
	var page := ask(v.port, "GET / HTTP/1.1\r\n\r\n".to_utf8_buffer())
	check(page.begins_with("HTTP/1.1 200") and page.contains("\"stl,step\"") and page.strip_edges().ends_with("</html>"), "the page")
	check(not page.contains(v.code), "the page does not tell the code")
	check(ask(v.port, ("GET %s HTTP/1.1\r\n\r\n" % c).to_utf8_buffer()).begins_with("HTTP/1.1 200"), "the code")
	check(put(v, c + "a%20b.STL", body).begins_with("HTTP/1.1 201"), "a file")
	check(FileAccess.get_file_as_bytes(folder.path_join("a b.stl")) == body, "the file has the same bytes")
	check(put(v, c + "A%20B.stl", "new".to_utf8_buffer(), "Expect: 100-continue\r\n").contains("100 Continue\r\n\r\nHTTP/1.1 201"), "the same name, and the answer that curl waits for")
	check(FileAccess.get_file_as_bytes(folder.path_join("a b.stl")) == body and FileAccess.get_file_as_string(folder.path_join("A B_1.stl")) == "new", "the first file stays")
	check(put(v, c + "..%2F..%2Fout.stl", "x".to_utf8_buffer()).begins_with("HTTP/1.1 201") and FileAccess.file_exists(folder.path_join("out.stl")), "a name with folders stays in the folder")
	check(v.take_done() == (["a b.stl", "A B_1.stl", "out.stl"] as Array[String]), "the list of the files")
	check(put(v, c + "a.exe", body).begins_with("HTTP/1.1 415"), "an unknown type")
	check(put(v, c + "a.stl", PackedByteArray()).begins_with("HTTP/1.1 400"), "an empty file")
	check(ask(v.port, ("PUT %sa.stl HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n" % c).to_utf8_buffer()).begins_with("HTTP/1.1 411"), "no size")
	check(ask(v.port, ("PUT %sa.stl HTTP/1.1\r\nContent-Length: 9000000000000000\r\n\r\n" % c).to_utf8_buffer(), true).begins_with("HTTP/1.1 507"), "no space")
	check(ask(v.port, ("OPTIONS %sa.stl HTTP/1.1\r\n\r\n" % c).to_utf8_buffer()).begins_with("HTTP/1.1 405"), "a page of a different server cannot send files")
	check(ask(v.port, "x".repeat(20000).to_utf8_buffer()).begins_with("HTTP/1.1 431"), "a long header")
	check(ask(v.port, "hello\r\n\r\n".to_utf8_buffer()).begins_with("HTTP/1.1 400"), "not HTTP")
	ask(v.port, ("PUT %scut.stl HTTP/1.1\r\nContent-Length: 1000\r\n\r\nabc" % c).to_utf8_buffer(), true)
	OS.delay_msec(200)
	check(DirAccess.get_files_at(folder).size() == 3, "a copy that stops leaves no file: %s" % [DirAccess.get_files_at(folder)])
	check(ask(v.port, "GET /favicon.ico HTTP/1.1\r\n\r\n".to_utf8_buffer()).begins_with("HTTP/1.1 404"), "no icon")
	var wrong := "/%06d/" % ((int(v.code) + 1) % 1000000)
	for i in Server.TRIES:
		check(put(v, wrong + "a.stl", "x".to_utf8_buffer()).begins_with("HTTP/1.1 403"), "an incorrect code")
	check(put(v, c + "a.stl", "x".to_utf8_buffer()).begins_with("HTTP/1.1 429"), "too many incorrect codes")
	var p := v.port
	v.stop()
	check(not v.running() and ask(p, "GET / HTTP/1.1\r\n\r\n".to_utf8_buffer()) == "", "the server stops")
	check(v.start() and "/" + v.code + "/" != c, "a new start gives a new code")
	check(ask(v.port, ("GET /%s/ HTTP/1.1\r\n\r\n" % v.code).to_utf8_buffer()).begins_with("HTTP/1.1 200"), "a new start after too many incorrect codes")
	v.stop()

func _table() -> void:
	var cad := ClassDB.instantiate("VrCad") as Node
	root.add_child(cad)
	var v: Node = load("res://vr/vr_root.tscn").instantiate()
	v.simulated = true   # Do not read the controllers.
	root.add_child(v)
	v.set_process(false)
	v.setup(cad)
	v.files_dir = folder
	v._show_table("imports")
	check(v.table.footer.any(func(c: Dictionary) -> bool: return c.get("id", "") == "network"), "the button in the table of the imports")
	v._on_table("network")
	check(v._table_kind == "network" and not v.network.server.running(), "the page does not start without a command")
	v._on_table("net_page")
	var s: Object = v.network.server
	check(s.running() and "stl" in s.types and "vrcad" in s.types, "the page starts")
	put(s, "/%s/table.brep" % s.code, "text".to_utf8_buffer())
	v.network.update()
	check(v._toast.begins_with("table.brep"), "the message: " + v._toast)
	check(v.network.server.running(), "the page continues")
	if Server.own_address() != "":
		check(v.table.rows[1][0]["text"].begins_with("http://") and v.table.rows[1][1]["text"] == "Code: " + s.code, "the address: %s" % [v.table.rows])
	check(v.table.rows.any(func(r: Array) -> bool: return r[-1].get("id", "") == "import:table.brep"), "the button of the new file")
	check(v.network._button("x.vrcad")["id"] == "open:x" and v.network._button("x.las")["id"] == "scan:x.las", "the buttons for a part and a scan")
	v.table.visible = false
	v.network.update()
	check(s.running(), "the page stays for a short time")
	v.network._seen -= Network.AFTER + 1
	v.network.update()
	check(not s.running(), "the page stops after the table closes")
	v._on_table("net_page")
	v.queue_free()   # The thread must also stop when the app closes.
	await process_frame
