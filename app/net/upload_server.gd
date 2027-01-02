# SPDX-License-Identifier: LGPL-2.1-or-later
# A small web server in its own thread. A browser or curl on the same network sends files to it.
#   GET /              the page
#   GET /<code>/       200 if the code is correct
#   PUT /<code>/<name> one file
# It accepts only addresses of the local network. HTTP has no encryption, so each path needs the code that the headset shows.
extends RefCounted

const PAGE := "res://net/upload_page.html"
const PORTS := [8080, 8081, 8082, 8083, 8084]
const CLIENTS := 8
const HEADER := 16384          # Bytes
const BLOCK := 1 << 18
const IDLE := 30000            # Milliseconds without data. Then the connection ends.
const TRIES := 10              # Incorrect codes from one address. Then the server refuses it.
const SPARE := 200 << 20       # Bytes of storage that stay free
const TEMP := "upload_%d.part"

var folder := ""
var types: Array = []          # Permitted types, in small letters
var code := ""
var port := 0
## Gives the name for a new file: func(folder, name). It runs in the thread of the server.
var free_name: Callable

var _tcp := TCPServer.new()
var _thread: Thread
var _stop := false
var _lock := Mutex.new()
var _clients: Array[Dictionary] = []   # Only the thread uses these two.
var _wrong := {}
var _number := 0
var _done: Array[String] = []          # The lock protects these two.
var _now: Array[Dictionary] = []

func _init() -> void:
	_new_code()

func _new_code() -> void:
	_wrong.clear()
	var r := Crypto.new().generate_random_bytes(4)
	code = "%06d" % (r.decode_u32(0) % 1000000)

func running() -> bool:
	return _thread != null

## Gives false if no port is free, or if the app has no network.
func start() -> bool:
	if running():
		return true
	for p: int in PORTS:
		if _tcp.listen(p, "0.0.0.0") == OK:
			port = p
			break
	if not _tcp.is_listening():
		return false
	DirAccess.make_dir_recursive_absolute(folder)
	for f in DirAccess.get_files_at(folder):   # The app stopped during a copy.
		if f.begins_with("upload_") and f.get_extension() == "part":
			DirAccess.remove_absolute(folder.path_join(f))
	_stop = false
	_thread = Thread.new()
	_thread.start(_loop)
	return true

func stop() -> void:
	if not running():
		return
	_stop = true
	_thread.wait_to_finish()
	_thread = null
	_new_code()   # After too many incorrect codes, the user starts the page again.

## The names of the files that arrived since the last call
func take_done() -> Array[String]:
	_lock.lock()
	var l := _done
	_done = []
	_lock.unlock()
	return l

## The files that arrive now: {name, part: 0 to 1}
func progress() -> Array[Dictionary]:
	_lock.lock()
	var l := _now
	_lock.unlock()
	return l

static func is_local(address: String) -> bool:
	var a := address.trim_prefix("::ffff:").split(".")
	if a.size() != 4:
		return false
	var x := int(a[0])
	var y := int(a[1])
	return x == 10 or x == 127 or x == 192 and y == 168 or x == 172 and y >= 16 and y < 32 or x == 169 and y == 254

## The address of the headset on the local network, or ""
static func own_address() -> String:
	var found := ""
	for i: Dictionary in IP.get_local_interfaces():
		for a: String in i["addresses"]:
			if is_local(a) and not a.begins_with("127.") and not a.begins_with("169."):
				if str(i["name"]).begins_with("wlan"):
					return a
				if found == "":
					found = a
	return found

## A name without folders and special characters
static func clean_name(n: String) -> String:
	n = RegEx.create_from_string("[\\x00-\\x1f\\x7f]").sub(n.replace("\\", "/").get_file(), "", true).validate_filename().strip_edges()
	while n.begins_with("."):
		n = n.substr(1)
	return n.get_basename().left(80).strip_edges() + "." + n.get_extension().to_lower() if n.get_basename() != "" and n.get_extension() != "" else ""

func _loop() -> void:
	var shown := 0
	while not _stop:
		var work := false
		while _tcp.is_connection_available():
			var s := _tcp.take_connection()
			if _clients.size() >= CLIENTS or not is_local(s.get_connected_host()):
				s.disconnect_from_host()
				continue
			s.set_no_delay(true)
			_clients.append({"s": s, "from": s.get_connected_host(), "head": PackedByteArray(), "file": null, "temp": "", "name": "", "left": -1, "size": 0, "drop": false, "out": PackedByteArray(), "end": false, "t": Time.get_ticks_msec()})
			work = true
		for c in _clients:
			work = _step(c) or work
		for i in range(_clients.size() - 1, -1, -1):
			if _clients[i]["s"] == null:
				_clients.remove_at(i)
		if Time.get_ticks_msec() - shown > 200:
			shown = Time.get_ticks_msec()
			var l: Array[Dictionary] = []
			for c in _clients:
				if c["file"] != null:
					l.append({"name": c["name"], "part": 1.0 - float(c["left"]) / maxf(1.0, c["size"])})
			_lock.lock()
			_now = l
			_lock.unlock()
		if not work:
			OS.delay_msec(10)
	for c in _clients:
		_close(c)
	_clients.clear()
	_tcp.stop()
	_lock.lock()
	_now = []
	_lock.unlock()

## Gives true if the client sent or received data.
func _step(c: Dictionary) -> bool:
	var s: StreamPeerTCP = c["s"]
	s.poll()
	var open := s.get_status() == StreamPeerTCP.STATUS_CONNECTED
	var n := s.get_available_bytes() if open else 0
	var moved := false
	if n > 0:
		var r := s.get_partial_data(mini(n, BLOCK))
		if r[0] == OK and not (r[1] as PackedByteArray).is_empty():
			moved = true
			_read(c, r[1])
	var out: PackedByteArray = c["out"]
	if not out.is_empty() and open:
		var w := s.put_partial_data(out)
		if w[0] != OK:
			open = false
		elif int(w[1]) > 0:
			c["out"] = out.slice(int(w[1]))
			moved = true
	if moved:
		c["t"] = Time.get_ticks_msec()
	# After an error, the server reads the remaining data. If not, the browser can lose the answer.
	if c["end"] and (c["out"] as PackedByteArray).is_empty() and (not c["drop"] or c["left"] <= 0):
		_close(c)
	elif not open or Time.get_ticks_msec() - int(c["t"]) > IDLE:
		_close(c)
	return moved

func _close(c: Dictionary) -> void:
	if c["file"] != null:
		(c["file"] as FileAccess).close()
		c["file"] = null
		DirAccess.remove_absolute(c["temp"])
	if c["s"] != null:
		(c["s"] as StreamPeerTCP).disconnect_from_host()
		c["s"] = null

func _read(c: Dictionary, d: PackedByteArray) -> void:
	if c["end"] and not c["drop"]:
		return
	if c["left"] >= 0:
		_body(c, d)
		return
	var head: PackedByteArray = c["head"]
	head.append_array(d)
	c["head"] = head
	var at := -1
	var from := 0
	while true:   # The empty line after the header
		at = head.find(13, from)
		if at < 0 or at + 3 >= head.size():
			at = -1
			break
		if head[at + 1] == 10 and head[at + 2] == 13 and head[at + 3] == 10:
			break
		from = at + 1
	if at < 0:
		if head.size() > HEADER:
			_answer(c, 431, "The request is too long.")
		return
	_request(c, head.slice(0, at).get_string_from_utf8())
	if c["left"] >= 0:
		_body(c, head.slice(at + 4))
	c["head"] = PackedByteArray()

func _request(c: Dictionary, text: String) -> void:
	var lines := text.split("\r\n")
	var first := lines[0].split(" ")
	var fields := {}
	for l in lines.slice(1):
		var i := l.find(":")
		if i > 0:
			fields[l.left(i).strip_edges().to_lower()] = l.substr(i + 1).strip_edges()
	if first.size() != 3:
		_answer(c, 400, "The request is not correct.")
		return
	var length: String = fields.get("content-length", "")
	var path := first[1].get_slice("?", 0)
	if first[0] == "GET" and path == "/":
		_answer(c, 200, FileAccess.get_file_as_string(PAGE).replace("TYPES_OF_THE_APP", ",".join(types)), "text/html; charset=utf-8")
		return
	if not first[0] in ["GET", "PUT"]:
		_answer(c, 405, "Use PUT to send a file.")
		return
	if length.is_valid_int() and int(length) > 0:   # _answer() then reads the data and ignores it.
		c["left"] = int(length)
		c["drop"] = true
	var given := path.trim_prefix("/").get_slice("/", 0)
	if int(_wrong.get(c["from"], 0)) >= TRIES:
		_answer(c, 429, "Too many incorrect codes. Start the page again on the headset.")
		return
	if given != code:
		if given.is_valid_int():   # A browser also asks for favicon.ico.
			_wrong[c["from"]] = int(_wrong.get(c["from"], 0)) + 1
		_answer(c, 403 if given.is_valid_int() else 404, "The code is not correct.")
		return
	if first[0] == "GET":
		_answer(c, 200, "OK")
		return
	var n := clean_name(path.substr(path.find("/", 1) + 1).uri_decode())
	if n == "" or not n.get_extension() in types:
		_answer(c, 415, "The app cannot read this type of file.")
		return
	if not length.is_valid_int():
		_answer(c, 411, "The size of the file is necessary.")
		return
	if int(length) <= 0:
		_answer(c, 400, "The file is empty.")
		return
	var space := DirAccess.open(folder)
	if space == null or space.get_space_left() < int(length) + SPARE:
		_answer(c, 507, "The storage of the headset is full.")
		return
	_number += 1
	c["temp"] = folder.path_join(TEMP % _number)
	c["file"] = FileAccess.open(c["temp"], FileAccess.WRITE)
	if c["file"] == null:
		_answer(c, 500, "The headset cannot write the file.")
		return
	c["drop"] = false
	c["name"] = n
	c["size"] = int(length)
	if str(fields.get("expect", "")).to_lower() == "100-continue":
		c["out"] = "HTTP/1.1 100 Continue\r\n\r\n".to_ascii_buffer()

func _body(c: Dictionary, d: PackedByteArray) -> void:
	if d.size() > int(c["left"]):
		d = d.slice(0, c["left"])
	c["left"] = int(c["left"]) - d.size()
	if c["drop"]:
		return
	var f: FileAccess = c["file"]
	if not d.is_empty() and not f.store_buffer(d):
		f.close()
		c["file"] = null
		DirAccess.remove_absolute(c["temp"])
		c["drop"] = true
		_answer(c, 507, "The storage of the headset is full.")
		return
	if c["left"] > 0:
		return
	f.close()
	var ok := FileAccess.get_size(c["temp"]) == int(c["size"])
	c["file"] = null
	var n: String = free_name.call(folder, c["name"])
	if not ok or DirAccess.rename_absolute(c["temp"], folder.path_join(n)) != OK:
		DirAccess.remove_absolute(c["temp"])
		_answer(c, 500, "The headset cannot write the file.")
		return
	_lock.lock()
	_done.append(n)
	_lock.unlock()
	_answer(c, 201, n)

func _answer(c: Dictionary, status: int, text: String, type := "text/plain; charset=utf-8") -> void:
	var b := text.to_utf8_buffer()
	if type.begins_with("text/plain"):
		b.append(10)
	var h := "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %d\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\nConnection: close\r\n\r\n" % [status, "OK" if status < 300 else "Error", type, b.size()]
	var out: PackedByteArray = c["out"]   # Possibly "100 Continue"
	out.append_array(h.to_ascii_buffer())
	out.append_array(b)
	c["out"] = out
	c["end"] = true
