# SPDX-License-Identifier: LGPL-2.1-or-later
# The number of triangles that the headset draws for the sculptures. Far or small areas get fewer triangles. The clay does not change.
extends RefCounted

const AppLog := preload("res://app_log.gd")
const MOST := 250000            # Triangles of all sculptures in the view. From the log of a Quest 2: a much larger number gives 10 frames per second (#454). The exact limit is not known.
const LEAST := 50000
const EACH := 0.1               # Seconds between two selections
const SLOW := 45.0              # Frames per second. If the picture is slower for TEST seconds, the limit decreases.
const TEST := 2.0
const LOG := 30.0

var most := MOST
var shown := 0                  # Triangles in the view
var _at := 0
var _wait := 0.0
var _time := 0.0
var _frames := 0
var _log := 0.0

## Call in each frame. nodes: the VrClay nodes. active: the user shapes clay. Gives true if the picture was slow and the limit decreased.
func update(nodes: Array, eye: Vector3, forward: Vector3, active: bool) -> bool:
	var now := Time.get_ticks_usec()
	var dt := (now - _at) / 1.0e6 if _at > 0 else 0.0
	_at = now
	return step(nodes, eye, forward, active, dt)

func step(nodes: Array, eye: Vector3, forward: Vector3, active: bool, dt: float) -> bool:
	_wait -= dt
	if _wait <= 0.0:
		_wait = EACH
		_select(nodes, eye, forward)
	if active:
		_log += dt
		if _log >= LOG:
			write(nodes)
	if dt > 1.0 or shown <= LEAST:   # A pause of the app, or the clay is not the cause.
		_time = 0.0
		_frames = 0
		return false
	_time += dt
	_frames += 1
	if _time < TEST:
		return false
	var slow := _frames / _time < SLOW
	var rate := _frames / _time
	_time = 0.0
	_frames = 0
	if not slow or most <= LEAST:
		return false
	most = maxi(LEAST, int(mini(most, shown) * 0.6))
	_wait = 0.0
	AppLog.write("Clay: %d frames per second with %d triangles in the view. New limit: %d" % [roundi(rate), shown, most])
	return true

func _select(nodes: Array, eye: Vector3, forward: Vector3) -> void:
	var all := 0
	for n: Node3D in nodes:
		if n.is_visible_in_tree():
			all += int(n.call("get_state")["triangles"])
	shown = 0
	for n: Node3D in nodes:
		if n.is_visible_in_tree() and all > 0:   # Each sculpture gets its part of the limit.
			shown += int(n.call("look", eye, forward, int(float(most) * int(n.call("get_state")["triangles"]) / all)))

## Writes the sizes in the log.
func write(nodes: Array) -> void:
	_log = 0.0
	var all := PackedStringArray()
	for n: Node3D in nodes:
		if n.is_visible_in_tree():
			var s: Dictionary = n.call("get_state")
			all.append("%d triangles with a step of %.2f mm" % [s["triangles"], s["step"]])
	AppLog.write("Clay: %s, %d triangles in the view" % [", ".join(all) if not all.is_empty() else "none", shown])
