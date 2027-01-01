# SPDX-License-Identifier: LGPL-2.1-or-later
## Tests the number pad that shows a value before OK, for each size of each feature.
## Cancel must bring back the same part. OK must make exactly one undo step.
## Run: godot --headless --path app -s res://tests/number_pad_test.gd
extends "res://vr/test/run_core_test.gd"

const TYPED := [[], ["7"], ["7", "9"], ["7", "old"], ["abc"], ["7", "abc"], ["0"], ["-5"], ["7", "0"], ["1/0"], ["w"], ["old + 0"], ["1e9"], ["7", ""]]


func run() -> void:
	make()
	ex({"cmd": "var.set", "name": "w", "expr": "40"})
	var s: int = ex({"cmd": "sketch.begin", "plane": "XY"})["sketch"]
	ex({"cmd": "sketch.add", "kind": "rect", "points": [[0, 0], [40, 30]]})
	ex({"cmd": "sketch.close"})
	ex({"cmd": "feature.add", "type": "pad", "sketch": s, "length": "w / 4"})
	ex({"cmd": "feature.add", "type": "box", "x": "10", "y": "8", "z": "30", "op": "add"})
	ex({"cmd": "feature.add", "type": "cylinder", "radius": "3", "height": "60", "op": "cut"})
	await solid("a part with four features")
	ex({"cmd": "feature.add", "type": "fillet", "body": int(ui.part.bodies.keys()[0]), "edges": [1], "radius": "0.5"})
	await solid("the fillet")
	for f: Dictionary in st()["features"]:
		for k: String in ui.feature_table.SIZES:
			if f.has(k):
				for t: Array in TYPED:
					for ok: bool in [false, true]:
						one(f, k, t, ok)
						await process_frame
	print("%d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)


func ex(c: Dictionary) -> Dictionary:
	var r: Dictionary = cad.exec(c)
	check(r["ok"], "%s: %s" % [c, r])
	return r


## The document without the undo state and the solids. The solids come later from a different thread.
func document() -> String:
	var d := st().duplicate()
	for k: String in ["can_undo", "can_redo", "undo_name", "redo_name", "bodies"]:
		d.erase(k)
	for f: Dictionary in d["features"]:
		f.erase("error")
	return JSON.stringify(d)


func one(f: Dictionary, k: String, typed: Array, ok: bool) -> void:
	var what := "%s, %s, typed %s, %s" % [f["name"], k, typed, "OK" if ok else "Cancel"]
	ex({"cmd": "var.set", "name": "mark", "expr": str(count)})   # Undo must not remove this step.
	frames()
	var before := document()
	ui._shown = int(f["id"])
	ui._show_table("feature", false)
	ui._on_table("size:" + k)
	for t: String in typed:
		ui.keypad.enter(t.replace("old", str(f[k])), true)
		for i in 3:   # The model shows the value when it does not change for 0.3 seconds.
			ui.questions._live_update(0.2, false)
	if ok:
		ui.keypad.key("ok")
		frames()
	if ui.keypad.visible:   # Cancel, or the pad does not accept the value.
		ui.keypad.cancel()
	elif document() != before:
		ui.action("undo")
	frames()
	check(document() == before, what + ": the part is not the same")
