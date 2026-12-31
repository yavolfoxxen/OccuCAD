# SPDX-License-Identifier: LGPL-2.1-or-later
# Tests of "Make surface" in the full interface: from a scan to clay, and from a scan to a mesh.
# Build the libraries first: scripts/build_core.sh host, cloud/build.sh host and sculpt/build.sh host.
# Run: godot --headless --path app -s res://cloud/test/scan_surface_test.gd    For pictures: -- --shots <folder>
extends "res://sculpt/test/sculpt_editor_test.gd"

const R := 20.0

func scan_ready() -> void:
	await wait_for(func() -> bool: return not ui.scan.state.get("busy", false), "the scan is ready")
	frames(2)

func run() -> void:
	var a := OS.get_cmdline_user_args()
	if a.has("--shots"):
		shots = a[a.find("--shots") + 1]
	create_timer(200.0).timeout.connect(func() -> void:
		print("FAIL: the test did not complete in 200 seconds")
		quit(1))
	if shots != "":
		root.size = Vector2i(1280, 960)
		cam = Camera3D.new()
		cam.fov = 55
		cam.near = 0.03
		root.add_child(cam)
	make()
	if cam != null:
		cam.make_current()
	ui.files_dir = OS.get_cache_dir().path_join("occucad_surface_%d" % OS.get_process_id())
	DirAccess.make_dir_recursive_absolute(ui.files_dir)
	# A ball that stood on a table. The bottom has no points.
	var rng := RandomNumberGenerator.new()
	rng.seed = 3
	var path: String = ui.files_dir.path_join("ball.xyz")
	var f := FileAccess.open(path, FileAccess.WRITE)
	var n := 0
	while n < 40000:
		var p := Vector3(rng.randfn(), rng.randfn(), rng.randfn()).normalized() * R
		if p.z > -14.0:
			f.store_line("%.4f %.4f %.4f" % [p.x + 100.0, p.y, p.z + 14.0])
			n += 1
	f.close()
	ui.open_scan(path)
	await scan_ready()
	check(ui.scan.suggestions().has("scan_surface") and not ui.scan.can("scan_clay"), "the hand panel has Make surface")
	ui.action("scan_surface")
	check(ui.scan.prompt().contains("Make the surface"), "the progress: " + ui.scan.prompt())
	check(ui.scan.back(), "B stops the calculation")
	await scan_ready()
	check(ui._toast.contains("stopped") and ui.scan.node.visible and not ui.scan.can("scan_clay"), "the points stay: " + ui._toast)
	ui.action("scan_surface")
	await scan_ready()
	var info: Dictionary = ui.scan._skin_info
	var full := BALL * pow(R, 3.0)
	check(ui.scan._skin.visible and not ui.scan.node.visible, "the surface is visible and the points are hidden")
	check(info["empty"] > 0.05 and info["empty"] < 0.25 and ui._toast.contains("Orange"), "the areas without points: %s, %s" % [info["empty"], ui._toast])
	check(info["volume"] > full * 0.9 and info["volume"] < full, "the volume: %.0f of %.0f" % [info["volume"], full])
	check(ui.scan.suggestions().slice(0, 2) == ["scan_clay", "scan_mesh"], "the next steps are on the hand panel")
	ui.view.turn = Basis(Vector3.RIGHT, deg_to_rad(70.0))   # From below
	frames()
	await shot("scan_surface")
	ui.action("scan_flat")
	await scan_ready()
	var low := 1e9
	for p: Vector3 in ui.scan._skin.mesh.get_faces():
		low = minf(low, p.z)
	check(absf(low) < 0.3 and ui.scan._skin_info["volume"] < info["volume"], "a flat bottom at %.2f" % low)
	await shot("scan_surface_flat")
	var count_was: int = ui.scan._skin.mesh.get_faces().size()
	ui.action("scan_detail")
	await scan_ready()
	check(ui.scan.prompt().contains("high") and ui._toast.contains("sufficient"), "too few points for more detail: " + ui._toast)
	ui.action("scan_detail")
	await scan_ready()
	check(ui.scan.prompt().contains("low") and ui.scan._skin.mesh.get_faces().size() < count_was, "less detail: " + ui.scan.prompt())
	ui.action("scan_detail")
	await scan_ready()
	check(ui.scan.back() and ui.scan.node.visible and not ui.scan._skin.visible and ui.scan.active, "B shows the points again")
	# Clay
	ui.action("scan_surface")
	await scan_ready()
	var v: float = ui.scan._skin_info["volume"]
	ui.action("scan_clay")
	check(ui.clay.active and not ui.scan.active and not ui.scan._skin.visible and not ui.scan.node.visible, "the sculpt mode: " + ui._toast)
	ready()
	near(clay_volume(), v, 0.02, "volume of the clay")
	await shot("scan_clay")
	ui.action("clay_done")
	ready()
	frames(2)
	check(clays().size() == 1 and str(clays()[0]["name"]) == "ball", "the sculpture has the name of the scan: %s" % [clays()])
	# The scan is still open. Now make a mesh.
	check(ui.scan.loaded(), "the scan stays open")
	ui.scan.resume()
	ui.action("scan_surface")
	await scan_ready()
	ui.action("scan_mesh")
	await wait_for(func() -> bool: return ui.mesh.active, "the mesh mode: " + ui._toast)
	var m: Dictionary = ui.mesh.node.call("get_state")
	check(m["closed"] and not m["crossing"] and int(m["triangles"]) <= 6000, "the mesh is closed: %s" % [m])
	await shot("scan_mesh")
	ui.mesh.finish()
	await wait_for(func() -> bool: return ui.part.bodies.size() == 1, "the mesh is a solid")
	near(cad.exec({"cmd": "measure", "body": ui.part.bodies.keys()[0]}).get("volume", 0.0), v, 0.03, "volume of the solid")
	for i in DirAccess.get_files_at(ui.files_dir):
		DirAccess.remove_absolute(ui.files_dir.path_join(i))
	DirAccess.remove_absolute(ui.files_dir)
	print("scan_surface_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)
