# SPDX-License-Identifier: LGPL-2.1-or-later
# Examines the names of the controller inputs in the scene and the code. A name that Godot does not know gives no error, only a controller that does nothing.
# It reads the files only. It does not simulate a headset or a controller.
extends SceneTree

# Godot 4.8 (modules/openxr/openxr_interface.cpp, create_action) renames the pose actions.
# "grip" is a pose and also a button, so this test writes "pose:" before each pose.
const POSES := {"default_pose": "pose:default", "aim_pose": "pose:aim", "grip_pose": "pose:grip"}
const TYPES := {"is_button_pressed": OpenXRAction.OPENXR_ACTION_BOOL, "get_float": OpenXRAction.OPENXR_ACTION_FLOAT, "get_vector2": OpenXRAction.OPENXR_ACTION_VECTOR2, "trigger_haptic_pulse": 4}   # Godot gives no name to 4, the vibration.
var _n := 0
var _bad := 0

func check(ok: bool, what: String) -> void:
	_n += 1
	if not ok:
		_bad += 1
		print("FAIL ", what)

func _init() -> void:
	var map: OpenXRActionMap = load("res://openxr_action_map.tres")
	var types := {}     # Name in Godot -> type
	for s: OpenXRActionSet in map.action_sets:
		for a: OpenXRAction in s.actions:
			types[POSES.get(a.resource_name, a.resource_name)] = a.action_type
	var bound := {}     # Name in Godot -> the hands that the Touch controllers have
	for p: OpenXRInteractionProfile in map.interaction_profiles:
		if p.interaction_profile_path == "/interaction_profiles/oculus/touch_controller":
			for b: OpenXRIPBinding in p.bindings:
				var k: String = POSES.get(b.action.resource_name, b.action.resource_name)
				bound[k] = bound.get(k, []) + [b.binding_path.get_slice("/", 3)]
	check(not bound.is_empty(), "bindings for the Touch controllers")
	var scene: SceneState = (load("res://vr/vr_root.tscn") as PackedScene).get_state()
	var hands := []
	for i in scene.get_node_count():
		if scene.get_node_type(i) != "XRController3D":
			continue
		var v := {}
		for j in scene.get_node_property_count(i):
			v[str(scene.get_node_property_name(i, j))] = str(scene.get_node_property_value(i, j))
		var hand: String = v.get("tracker", "").trim_suffix("_hand")
		hands.append(hand + " " + v.get("pose", "default"))
		check(types.get("pose:" + v.get("pose", "default"), -1) == OpenXRAction.OPENXR_ACTION_POSE, "Godot has no pose with the name \"%s\"" % v.get("pose"))
		check(hand in bound.get("pose:" + v.get("pose", "default"), []), "the pose %s of the %s Touch controller" % [v.get("pose"), hand])
	for h: String in ["left aim", "left grip", "right aim", "right grip"]:
		check(h in hands, "a node for " + h)
	var code := FileAccess.get_file_as_string("res://vr/vr_root.gd")
	var found := 0
	for f: String in TYPES:
		for m in RegEx.create_from_string(f + "\\(\"(\\w+)\"").search_all(code):
			found += 1
			var k := m.get_string(1)
			check(types.get(k, -1) == TYPES[f], "%s(\"%s\"): the action map does not have this name with this type" % [f, k])
			check("left" in bound.get(k, []) and "right" in bound.get(k, []), "%s on the two Touch controllers" % k)
	check(found >= 13, "the names in vr_root.gd")
	# The plug-in for the headset does not use this extension without the setting. "Real room" then shows nothing.
	check(ProjectSettings.get_setting("xr/openxr/extensions/meta/passthrough", false), "the setting for the real room")
	print("input_names_test: %d checks, %d failures" % [_n, _bad])
	quit(1 if _bad else 0)
