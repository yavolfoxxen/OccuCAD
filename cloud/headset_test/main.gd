# SPDX-License-Identifier: LGPL-2.1-or-later
## Measures how many points the headset can draw at 72 frames each second (issue 37).
## The test needs no controller. It starts automatically and shows a table at the end.
## On a PC: godot --path cloud/headset_test -- --fast
extends Node3D

const COUNTS := [100000, 250000, 500000, 1000000, 2000000]
const SIZES := [2.0, 4.0, 0.0]     # Pixels. 0 = the size that the app uses: it fills the gaps between the points.
const WARM := 1.5                  # Seconds before the measurement starts
const TIME := 5.0                  # Seconds of measurement for each case
const SLOW := 1000.0 / 72.0 * 1.25 # A frame longer than this missed its time.

var cloud: Node3D
var label: Label3D
var lines: PackedStringArray = []
var fast := false

func _ready() -> void:
	fast = OS.get_cmdline_user_args().has("--fast")
	var xr := XRServer.find_interface("OpenXR")
	if xr != null and (xr.is_initialized() or xr.initialize()):
		DisplayServer.window_set_vsync_mode(DisplayServer.VSYNC_DISABLED)
		get_viewport().use_xr = true
		if "display_refresh_rate" in xr:
			xr.set("display_refresh_rate", 72.0)
	label = Label3D.new()
	label.font_size = 40
	label.pixel_size = 0.0011
	label.outline_size = 12
	label.position = Vector3(0, 1.45, -1.6)
	label.horizontal_alignment = HORIZONTAL_ALIGNMENT_LEFT
	add_child(label)
	cloud = ClassDB.instantiate("VrCloud")
	if cloud == null:
		label.text = "The point cloud library is not in this app."
		return
	cloud.shader = load("res://cloud/points.gdshader")
	# A ball with a diameter of 0.5 m at 0.8 m. This is the usual size of a part in the app.
	cloud.position = Vector3(0, 1.3, -0.8)
	cloud.scale = Vector3.ONE * 0.0025
	add_child(cloud)
	run.call_deferred()

func say(t: String) -> void:
	label.text = "OccuCAD point test\n" + "\n".join(lines) + "\n" + t

func record(t: String) -> void:
	lines.append(t)
	print("POINTTEST ", t)
	say("")

func slow(cmd: Dictionary) -> Dictionary:
	var t := Time.get_ticks_msec()
	var r: Dictionary = cloud.exec(cmd)
	if r.get("started", false):
		r = (await cloud.finished)[1]
	r["ms"] = Time.get_ticks_msec() - t
	return r

func run() -> void:
	await get_tree().create_timer(0.5 if fast else 3.0).timeout
	record("Points      2 px          4 px          app size")
	for n: int in COUNTS:
		say("Make %d points..." % n)
		cloud.budget = n
		var r: Dictionary = await slow({"cmd": "test.make", "count": n})
		if not r.get("ok", false):
			record("%d: %s" % [n, r.get("error", "error")])
			break
		while not cloud.is_display_ready():
			await get_tree().process_frame
		var row := "%-9s" % _short(n)
		var bad := false
		for s: float in SIZES:
			cloud.set_param("min_px", 1.5 if s == 0.0 else s)
			cloud.set_param("max_px", 14.0 if s == 0.0 else s)
			var m := await _measure(n)
			row += "  %2.0f fps %3.0f%%" % [m[0], m[1]]
			bad = bad or m[0] < 30.0
		record(row)
		if bad:
			break    # More points give no new data, and the view is not comfortable.
	# Calculation speed with 1 million points
	cloud.budget = 250000
	cloud.set_param("min_px", 1.5)
	cloud.set_param("max_px", 14.0)
	var r: Dictionary = await slow({"cmd": "test.make", "count": 1000000})
	record("Make 1 000 000 points: %.1f s" % (r.ms / 1000.0))
	r = await slow({"cmd": "mark.clean"})
	record("Clean: %.1f s" % (r.ms / 1000.0))
	var t := Time.get_ticks_usec()
	for i in 20:
		cloud.exec({"cmd": "select.sphere", "center": Vector3(0, 0, 100), "to": Vector3(i, 0, 100), "radius": 20.0, "mode": "add" if i % 2 == 0 else "remove"})
	record("Sphere tool: %.1f ms" % ((Time.get_ticks_usec() - t) / 20000.0))
	r = await slow({"cmd": "save", "path": OS.get_user_data_dir().path_join("test.ply")})
	record("Save: %.1f s" % (r.ms / 1000.0))
	record("% = frames that were late. The test is complete.")
	var f := FileAccess.open(_result_path(), FileAccess.WRITE)
	if f != null:
		f.store_string("\n".join(lines) + "\n")
		f.close()
	if fast:
		get_tree().quit()

func _result_path() -> String:
	if OS.has_feature("android"):
		var dir := "/storage/emulated/0/Android/data/io.github.occucad.cloudtest/files"
		if DirAccess.make_dir_recursive_absolute(dir) == OK:
			return dir.path_join("point_test.txt")
	return OS.get_user_data_dir().path_join("point_test.txt")

func _short(n: int) -> String:
	return "%.1f M" % (n / 1000000.0) if n >= 1000000 else "%d k" % (n / 1000)

## Gives [frames each second, percent of late frames]. The ball turns, so all points move on the display.
func _measure(n: int) -> Array:
	var frames := 0
	var late := 0
	var t0 := 0
	var last := Time.get_ticks_usec()
	var start := last
	var warm := 0.3 if fast else WARM
	var time := 0.6 if fast else TIME
	while true:
		await get_tree().process_frame
		var now := Time.get_ticks_usec()
		var dt := (now - last) / 1000.0
		last = now
		cloud.rotate_y(dt * 0.0006)
		var run_s := (now - start) / 1000000.0
		say("%s points: %d on the display" % [_short(n), cloud.get_drawn()])
		if run_s < warm:
			continue
		if t0 == 0:
			t0 = now
			continue
		frames += 1
		if dt > SLOW:
			late += 1
		if run_s > warm + time:
			break
	return [frames * 1000000.0 / maxf(1.0, last - t0), 100.0 * late / maxi(1, frames)]
