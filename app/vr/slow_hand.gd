# SPDX-License-Identifier: LGPL-2.1-or-later
# The grip makes the pointer slow: 5 to 1. If the grip opens before the trigger, the pointer stays slow until the trigger opens.
# Without this, the brush or the pulled element jumps to the real position of the hand.
extends RefCounted

const PART := 0.2
var _from: Variant = null      # The hand at the start of the slow movement

## Call it one time in each frame. Gives the pointer for the tool.
## grip, trigger: the user holds it. trigger is also true in the frame of the release. turn: the direction is also slow.
func pose(hand: Transform3D, grip: bool, trigger: bool, free: bool, turn := false) -> Transform3D:
	if not free or not (grip or (_from != null and trigger)):
		_from = null
		return hand
	if _from == null:
		_from = hand
	var was: Transform3D = _from
	var b := hand.basis
	if turn:
		b = Basis(was.basis.get_rotation_quaternion().slerp(b.get_rotation_quaternion(), PART))
	return Transform3D(b, was.origin.lerp(hand.origin, PART))
