# SPDX-License-Identifier: LGPL-2.1-or-later
# Finds why the app gets no position of a controller. Without a controller, no panel shows, so a text in front of the user tells the reason.
extends RefCounted

const WAIT := 4.0          # Seconds without a controller. Then the text shows.
const POSES := ["default", "aim", "grip"]   # The names of Godot. The action map adds "_pose" to them.

var ui: Node3D
var text := ""             # Empty: the app has a controller.
var _time := 0.0
var _seen := ""            # The last state in the log
var _rested: Array[String] = []   # Hands with a touch of the flat pad, and hands with a button
var _next := 0.0           # Time to the next line of the log

## valid: one controller or more has a position.
func update(valid: bool, dt: float) -> void:
	_time = 0.0 if valid else _time + dt
	_next -= dt
	if not valid and _time < WAIT:
		return
	var l := read("left_hand")
	var r := read("right_hand")
	text = "" if valid else reason(l, r)
	var state := "%s %s %s" % [valid, l, r]
	if state != _seen and _next <= 0.0:
		_seen = state
		_next = WAIT
		_note("Controllers: %s. Left: %s. Right: %s" % ["found" if valid else "no position", line(l), line(r)])

## The state of one controller: {on, profile, poses}
static func read(tracker: StringName) -> Dictionary:
	var t := XRServer.get_tracker(tracker) as XRPositionalTracker
	if t == null:
		return {"on": false, "profile": "", "poses": []}
	return {"on": true, "profile": t.profile.get_file(), "poses": POSES.filter(func(n: String) -> bool: return t.has_pose(n) and t.get_pose(n).has_tracking_data)}

static func line(h: Dictionary) -> String:
	return "no controller" if not h["on"] else "type \"%s\", positions \"%s\"" % [h["profile"], " ".join(h["poses"])]

static func reason(left: Dictionary, right: Dictionary) -> String:
	var all := [left, right]
	if all.any(func(h: Dictionary) -> bool: return "hand" in str(h["profile"])):
		return "The headset follows your hands. OccuCAD needs the controllers.\nHold the two controllers, and push a button on each one."
	if all.any(func(h: Dictionary) -> bool: return not (h["poses"] as Array).is_empty()):   # This is a fault of the app.
		return "The controllers operate, but OccuCAD does not get their position.\nThis is an error in the app. Send the log file."
	if all.any(func(h: Dictionary) -> bool: return h["on"] and not str(h["profile"]) in ["", "none"]):
		return "The headset does not see the controllers.\nHold them in front of you, in a room with sufficient light."
	return "OccuCAD does not find the controllers.\nHold the two controllers, and push a button on each one. Examine their batteries."

## Writes the first touch of each flat pad to the log. Thus a report shows that the headset gives this input.
func note_rest(left: bool, right: bool) -> void:
	for h: Array in [["left", left], ["right", right]]:
		if h[1] and not h[0] in _rested:
			_rested.append(h[0])
			_note("Thumb pad: first touch, %s hand" % h[0])

## Writes the first touch of each button to the log, for the same reason. touched: refer to hand.gd
func note_touch(hand: String, touched: Dictionary) -> void:
	for b: String in touched:
		if b != "rest" and not touched[b] and not (hand + b) in _rested:
			_rested.append(hand + b)
			_note("Button: first touch without a push, %s %s" % [hand, b])

func _note(t: String) -> void:
	var start := ui.get_node_or_null("/root/Main")
	if start != null and start.has_method("note"):
		start.note(t)
