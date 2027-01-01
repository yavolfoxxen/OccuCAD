# SPDX-License-Identifier: LGPL-2.1-or-later
## Writes a line in the log when an added mode starts and ends. It also measures the longest stop of the picture at the start of the mode.
extends RefCounted

const TIME := 3.0                            # Seconds after the start of a mode

var _on := {}                                # Mode -> bool
var _mode := ""                              # The mode that started, or ""
var _left := 0.0
var _longest := 0
var _when := 0.0                             # Seconds from the start to the end of the longest frame
var _at := 0                                 # Time of the last frame in microseconds

## Call in each frame. modes: name -> the object of the mode. note: writes one line.
func update(modes: Dictionary, note: Callable) -> void:
	var now := Time.get_ticks_usec()         # The engine makes its frame time shorter after a long stop, so this function reads the clock.
	var us := now - _at if _at > 0 else 0
	_at = now
	for m: String in modes:
		var on: bool = modes[m].active
		if on != _on.get(m, false):
			_on[m] = on
			if _mode == m and not on:
				_end(note)
			note.call("Mode %s: %s" % [m, "start" if on else "end"])
			if on:
				_end(note)
				_mode = m
				_left = TIME
	if _mode != "":                          # The first time is that of the frame that started the mode.
		_left -= us / 1.0e6
		if us > _longest:
			_longest = us
			_when = TIME - _left
		if _left <= 0.0:
			_end(note)

func _end(note: Callable) -> void:
	if _mode != "":
		note.call("Start of mode %s: longest frame %d ms, %.1f s after the start" % [_mode, _longest / 1000, _when])
	_mode = ""
	_longest = 0
