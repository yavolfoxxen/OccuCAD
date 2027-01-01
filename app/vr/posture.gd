# SPDX-License-Identifier: LGPL-2.1-or-later
# The position of the user: upright, or while lying down. The app turns the full room around the head, so that the direction
# of the view becomes "front" and the top of the head becomes "up". Thus all panels and all modes operate in the same way
# on a chair and in a bed, and no tool must know the position of the user.
extends RefCounted

## The head is here after each change. The front is -Z.
const HOME := Vector3(0, 1.5, 0)
const TILT := PI / 6.0           # The user lies or leans back if the view goes up by more than this angle.
const ROLL := PI / 4.0           # The user lies on one side if the head has more than this angle.
const REACH := 0.65              # Distance to the model in metres
const REACH_LYING := 0.5         # The elbows are on the bed, so the arms are shorter.
const LOW := 0.3                 # The model is this distance below the eyes.
const LOW_LYING := 0.15          # The head is on a pillow and cannot look down much.
const HOLD := 0.7                # Time to hold the menu button, in seconds
const WAIT := 0.3                # After the first position of the head, or after a reset of the view by the headset
const NOTICE := 4.0              # The user has a different position for this time. Then a text tells what to do.

var lying := false
var _menu := 0.0                 # Time since the menu button went down. Less than zero: the function is complete.
var _wait := WAIT                # Less than zero: no change is necessary.
var _other := 0.0                # Time in the different position
var _told := false

## The direction of the front without the movement up, down and to the side. It also operates if the view is vertical.
static func level(b: Basis) -> Basis:
	var f := -b.z.normalized()
	var flat := Vector3(f.x, 0, f.z)
	if flat.length() < 0.3:   # The top of the head then shows the direction of the body.
		flat = -b.y * signf(f.y)
		flat.y = 0.0
	if flat.length() < 0.01:
		return Basis.IDENTITY
	return Basis(Vector3.UP, atan2(-flat.x, -flat.z))

## head: in the space of the headset, where Y is vertical. A look down is always the look of an upright user.
static func lies(head: Basis) -> bool:
	var b := head.orthonormalized()
	return -b.z.y > sin(TILT) or absf(b.x.y) > sin(ROLL)

## The position of the room for this head. After it, the head is at HOME and looks to the front.
static func room_for(head: Transform3D) -> Transform3D:
	var b := head.basis.orthonormalized() if lies(head.basis) else level(head.basis)
	return Transform3D(Basis.IDENTITY, HOME) * Transform3D(b, head.origin).affine_inverse()

## The headset gives the position of the head. Before that, all values are zero.
static func tracked(head: Transform3D) -> bool:
	return head.is_finite() and not head.is_equal_approx(Transform3D.IDENTITY)

func set_for(head: Transform3D) -> Transform3D:
	lying = lies(head.basis)
	_wait = -1.0
	_other = 0.0
	_told = false
	return room_for(head)

func reach() -> float:
	return REACH_LYING if lying else REACH

func low() -> float:
	return LOW_LYING if lying else LOW

## The headset changed its own space, for example because the user held the Meta button.
func reset() -> void:
	_wait = WAIT

## The user asks for it. It waits until no hand pulls or draws.
func soon() -> void:
	_wait = 0.0

## Gives true one time when the room must move to the user: at the start, and after reset(). free: no hand pulls or draws.
func due(head: Transform3D, free: bool, dt: float) -> bool:
	if _wait < 0.0 or not tracked(head):
		return false
	_wait = maxf(0.0, _wait - dt)
	return _wait <= 0.0 and free

## Gives true one time if the user holds the menu button.
func held(menu: bool, dt: float) -> bool:
	if not menu:
		_menu = 0.0
	elif _menu >= 0.0:
		_menu += dt
		if _menu > HOLD:
			_menu = -1.0
			return true
	return false

## The user sat up or lay down after the last change.
func changed(head: Basis) -> bool:
	return lies(head) != lying and (not lying or absf(head.orthonormalized().z.y) < sin(TILT * 0.5))

## Gives true one time if the new position stays. A short look up is not a new position.
func notice(head: Transform3D, dt: float) -> bool:
	_other = _other + dt if tracked(head) and changed(head.basis) else 0.0
	if _told or _other < NOTICE:
		return false
	_told = true
	return true
