# SPDX-License-Identifier: LGPL-2.1-or-later
# Writes tools.json: the spoken phrases and the description of each tool, from the app.
# godot --headless --path app -s "$PWD/scripts/meaning/tools.gd" -- "$PWD/scripts/meaning/tools.json"
extends SceneTree

const Training := preload("res://vr/voice_training.gd")

func _initialize() -> void:
	var lists := {"part": [Training.Actions.phrases(false), Training.Actions.phrases(true)], "clay": [Training.SculptEditor.phrases()], "mesh": [Training.MeshEditor.phrases()],
		"scan": [Training.ScanEditor.phrases()], "joint": [Training.JointEditor.phrases()], "plate": [Training.PlateEditor.phrases()], "apart": [Training.ApartEditor.phrases()]}
	var out := {}
	for mode: String in lists:
		out[mode] = {}
		for l: Dictionary in lists[mode]:
			for p: String in l:
				var t: Dictionary = out[mode].get_or_add(l[p], {"about": Training.about(l[p]), "phrases": []})
				if not p in t["phrases"]:
					t["phrases"].append(p)
	var f := FileAccess.open(OS.get_cmdline_user_args()[0], FileAccess.WRITE)
	f.store_string(JSON.stringify(out, " ", true) + "\n")
	f.close()
	quit()
