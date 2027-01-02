# SPDX-License-Identifier: LGPL-2.1-or-later
## "Examine surface": the smallest radius from the triangles and the normals of a solid. Only calculations.
## Run: godot --headless --path app -s tests/surface_test.gd
extends SceneTree

const Surface := preload("res://vr/surface_check.gd")
var fails := 0

func _initialize() -> void:
	run.call_deferred()

func run() -> void:
	var cad := ClassDB.instantiate("VrCad") as Node
	root.add_child(cad)
	var all := [[{"type": "sphere", "radius": "18"}, 18.0], [{"type": "cylinder", "radius": "5", "height": "20"}, 5.0], [{"type": "box", "x": "10", "y": "20", "z": "30"}, 1e6],
		[{"type": "torus", "radius": "20", "radius2": "4"}, 4.0]]
	for a: Array in all:
		cad.exec({"cmd": "new"})
		var b := int(cad.exec({"cmd": "feature.add", "op": "new"}.merged(a[0])).get("feature", 0))
		for i in 400:
			await process_frame
			if i > 2 and cad.calculating() == 0.0:
				break
			OS.delay_msec(5)
		var m: ArrayMesh = cad.body_mesh(b)
		var l := m.surface_get_arrays(0)
		var n: int = l[Mesh.ARRAY_INDEX].size() / 3
		var list: Array = []   # Without the flat sides
		for t in n:
			var i: Array = [0, 1, 2].map(func(k: int) -> int: return l[Mesh.ARRAY_INDEX][t * 3 + k])
			var r := Surface.radius_of(i.map(func(k: int) -> Vector3: return l[Mesh.ARRAY_VERTEX][k]), i.map(func(k: int) -> Vector3: return l[Mesh.ARRAY_NORMAL][k]))
			if r > 0.0 and (r < 1e5 or a[1] > 1e5):
				list.append(r)
		list.sort()
		var ok: bool = not list.is_empty() and absf(list[list.size() / 2] / a[1] - 1.0) < 0.05
		print("%s: %s, middle of %d triangles" % [a[0]["type"], list[list.size() / 2] if not list.is_empty() else "none", list.size()])
		if not ok:
			fails += 1
			printerr("FAIL ", a)
	print("surface_test: %d solids, %d failures" % [all.size(), fails])
	quit(1 if fails else 0)
