# SPDX-License-Identifier: LGPL-2.1-or-later
## Examines the calculations of posture.gd and view_control.gd with fixed numbers. It does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/posture_test.gd
extends SceneTree

const Posture := preload("res://vr/posture.gd")
const View := preload("res://vr/view_control.gd")

var bad := 0
var n := 0

func check(ok: bool, text: String) -> void:
	n += 1
	if not ok:
		bad += 1
		print("FAILURE: ", text)

static func turned(yaw: float, pitch: float, roll: float, at := Vector3(0.4, 0.2, -1.1)) -> Transform3D:
	return Transform3D(Basis.from_euler(Vector3(deg_to_rad(pitch), deg_to_rad(yaw), deg_to_rad(roll))), at)

func _initialize() -> void:
	directions()
	times()
	model()
	print("posture_test: ", "OK, %d checks" % n if bad == 0 else "%d of %d checks failed" % [bad, n])
	quit(0 if bad == 0 else 1)

func directions() -> void:
	for yaw: float in [0.0, 50.0, -130.0, 180.0]:
		for pitch: float in [-85.0, -40.0, -10.0, 0.0, 20.0]:   # Upright: the vertical direction of the room stays.
			var h := turned(yaw, pitch, 5.0)
			var t := Posture.room_for(h)
			var to := t * h
			var name_ := "upright, %d and %d degrees" % [yaw, pitch]
			check(not Posture.lies(h.basis), name_)
			check((t.basis * Vector3.UP).is_equal_approx(Vector3.UP), name_ + ": up")
			check(to.origin.is_equal_approx(Posture.HOME), name_ + ": position")
			check(absf(Posture.level(to.basis).get_euler().y) < 0.12, name_ + ": front")   # The roll of 5 degrees changes the front a little.
		for pitch: float in [35.0, 60.0, 89.0, 90.0]:   # On the back
			var h := turned(yaw, pitch, 0.0)
			var to := Posture.room_for(h) * h
			check(Posture.lies(h.basis), "on the back, %d degrees" % pitch)
			check(to.is_equal_approx(Transform3D(Basis.IDENTITY, Posture.HOME)), "on the back: the view is the front")
		for roll: float in [80.0, -90.0]:   # On one side
			var h := turned(yaw, 0.0, roll)
			check(Posture.lies(h.basis) and (Posture.room_for(h) * h).is_equal_approx(Transform3D(Basis.IDENTITY, Posture.HOME)), "on one side, %d degrees" % roll)
		var d := Posture.level(turned(yaw, 90.0, 0.0).basis).get_euler().y   # The direction of the body of a person on the back
		check(absf(angle_difference(d, deg_to_rad(yaw))) < 0.01, "front with a vertical view up")
		d = Posture.level(turned(yaw, -90.0, 0.0).basis).get_euler().y
		check(absf(angle_difference(d, deg_to_rad(yaw))) < 0.01, "front with a vertical view down")
	var t := Posture.room_for(turned(30.0, 70.0, 20.0))
	check(absf(t.basis.determinant() - 1.0) < 1e-5 and t.basis.is_conformal(), "the room does not change its size")

func times() -> void:
	var p := Posture.new()
	var bed := turned(0.0, 80.0, 0.0)
	check(not p.due(Transform3D.IDENTITY, true, 1.0), "no position of the head")
	check(not p.due(bed, true, 0.1), "the first position")
	check(not p.due(bed, false, 1.0), "a hand draws")
	check(p.due(bed, true, 0.01), "the start, with the head 0.2 m above the floor")
	p.set_for(bed)
	check(p.lying and p.reach() < Posture.REACH and p.low() < Posture.LOW, "less distance in a bed")
	check(not p.due(bed, true, 1.0), "only one time")
	p.reset()
	check(not p.due(bed, true, 0.1) and p.due(bed, true, 0.3), "after a reset by the headset")
	p.set_for(bed)
	p.soon()
	check(not p.due(bed, false, 0.01) and p.due(bed, true, 0.01), "after the command")
	p.set_for(bed)
	check(not p.held(true, 0.5) and p.held(true, 0.3) and not p.held(true, 2.0), "a long push")
	check(not p.held(false, 0.01) and not p.held(true, 0.5), "a short push")
	var seat := turned(0.0, 0.0, 0.0)
	check(not p.notice(seat, 2.0) and not p.notice(bed, 1.0) and not p.notice(seat, 3.0) and p.notice(seat, 1.5) and not p.notice(seat, 9.0), "the user sat up")
	p.set_for(seat)
	check(not p.lying and p.reach() == Posture.REACH and not p.notice(seat, 9.0), "upright again")
	check(not p.notice(bed, 2.0) and p.notice(bed, 2.5), "the user lay down")

func model() -> void:
	var v := View.new()
	v.root = Node3D.new()
	var head := Transform3D(Basis.IDENTITY, Posture.HOME)
	var centre := Vector3(40, -25, 10)
	for lying: bool in [false, true]:
		v.near = 0.5 if lying else 0.65
		v.low = 0.15 if lying else 0.3
		v.zoom = 2.0
		v.pos = Vector3(3, 1, 2)
		var was := Basis(Vector3.UP, 1.1)
		v.turn = was.get_rotation_quaternion() * View.UPRIGHT   # The user sees the front.
		v.bring(centre, 100.0, head, was)
		var at: Vector3 = v.root.transform * centre
		check(at.is_equal_approx(Posture.HOME + Vector3(0, -v.low, -v.near)), "the centre is in front")
		check(is_equal_approx(v.zoom, 2.0) and absf(v.turn.dot(View.UPRIGHT)) > 0.99999, "the size and the side stay")
		v.bring(centre, 5000.0, head, Basis.IDENTITY)
		at = v.root.transform * centre
		check(v.zoom * 5.0 < 0.4 and at.is_equal_approx(Posture.HOME + Vector3(0, -v.low, -v.near)), "a large model gets a smaller size")
		v.face_plane(Vector2(10, 20), 100.0, head)
		v.finish()
		at = v.root.transform * Vector3(10, 20, 0)
		check(absf(at.z + v.near) < 1e-4 and (v.turn * Vector3.BACK).z > 0.9, "the sketch is in front and points to the user")
	v.root.free()
