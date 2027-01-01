# SPDX-License-Identifier: LGPL-2.1-or-later
## The movement of the finger also turns the controller. Thus the trigger uses the pointer from the start of the pull.
## Yavi's first measurement (#398): 1.4 mm is usual in front of the user, and one of four pulls had more than 3 mm.
extends RefCounted

const TIME := 0.25            # Seconds. A slower pull uses the last part only.
const RISE := 0.05            # The pull starts when the trigger is this much above its lowest value.
const TURN := 0.06            # Radians (3.4 degrees). A larger movement is a movement that the user wants.
const WAY := 0.012            # The same for the position, in metres

var _old: Array = []          # [time before now, trigger, aim], the oldest first

func clear() -> void:
	_old.clear()

## Call it one time in each frame. Gives the pointer for this frame. It is different from `aim` only in the frame in which the trigger closes.
func pose(aim: Transform3D, trigger: float, down: bool, dt: float) -> Transform3D:
	for s: Array in _old:
		s[0] += dt
	while not _old.is_empty() and _old[0][0] > TIME:
		_old.pop_front()
	var out := aim
	if down and not _old.is_empty():
		var least: float = _old.map(func(s: Array) -> float: return s[1]).min()
		for i in range(_old.size() - 1, -1, -1):
			if _old[i][1] <= least + RISE:
				var was: Transform3D = _old[i][2]
				if was.basis.z.angle_to(aim.basis.z) < TURN and was.origin.distance_to(aim.origin) < WAY:
					out = was
				break
	_old.append([0.0, trigger, aim])
	return out
