# SPDX-License-Identifier: LGPL-2.1-or-later
# Decides if a panel or the tool gets the pointer. A tool keeps the hand until the release of the trigger and the grip.
# The hand panel and the view cube move with the second hand, so a short crossing does not stop the tool.
extends RefCounted

const CROSS := 0.15        # Seconds on a panel of the second hand. After this time, it gets the pointer.
const AGAIN := 0.4         # The same time soon after the use of a tool, for example between two short strokes
const RECENT := 1.0        # Seconds after the use of a tool

var tool_has := false      # The tool keeps the hand.
var _on := 0.0
var _since := RECENT

## Call it one time in each frame. Gives true if the panel gets the pointer.
## hit: the pointer is on a panel. carried: this panel moves with the second hand.
## down: the user starts to pull the trigger or the grip. held: the user holds one of them.
func panel_gets(hit: bool, carried: bool, down: bool, held: bool, dt: float) -> bool:
	_since += dt
	if tool_has:   # The tool also gets the frame of the release.
		tool_has = held
		_since = 0.0
		_on = 0.0
		return false
	_on = _on + dt if hit else 0.0
	var soon := _since < RECENT
	var gets := hit and (not carried or _on >= (AGAIN if soon else CROSS) or (down and not soon))
	tool_has = down and not gets
	return gets
