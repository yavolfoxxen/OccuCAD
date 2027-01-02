# SPDX-License-Identifier: LGPL-2.1-or-later
# Repeats a function while its button is held, for example Undo.
extends RefCounted

const WAIT := 0.6    # Seconds before the first repeat. Estimates: no person tested them in a headset.
const NEXT := 0.25   # Seconds between the subsequent repeats

var _left := WAIT

## Call this one time for each picture. True: do the function again now. The first push is not a repeat.
func due(held: bool, dt: float) -> bool:
	if not held:
		_left = WAIT
		return false
	_left -= dt
	if _left > 0.0:
		return false
	_left = NEXT
	return true
