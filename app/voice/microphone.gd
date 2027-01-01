# SPDX-License-Identifier: LGPL-2.1-or-later
# Opens and closes the microphone on a second thread. Android can need 0.1 s for this, and the picture of the headset must not stop.
# The main thread calls all functions, except _work().
extends RefCounted

enum {OFF, ON, BAD}

## Opens or closes the device: func(on: bool) -> Error. A test can replace it.
var device: Callable = AudioServer.set_input_device_active

var _thread: Thread
var _wake := Semaphore.new()
var _lock := Mutex.new()     # For the variables below. The thread does not hold it while Android works.
var _want := false
var _state := OFF
var _quit := false
var _times: Array = []       # [on, milliseconds] for each call of the device
var _old := false            # The device was on before open(), so its buffer has old sound.


func open() -> void:
	_ask(true)


## The microphone does not stay on while the user does not use it.
func close() -> void:
	if _thread != null:
		_ask(false)


## OFF also while the device starts. BAD: the device did not start.
func state() -> int:
	_lock.lock()
	var s := _state
	_lock.unlock()
	return s


## Gives the new sound, and removes it from the buffer.
func read() -> PackedVector2Array:
	var out := PackedVector2Array()
	_lock.lock()   # The thread must not start the device again during this time, because that makes a new buffer.
	if _state == ON and _want:
		out = AudioServer.get_input_frames(AudioServer.get_input_frames_available())
		if _old:
			out.clear()
			_old = false
	_lock.unlock()
	return out


## The times of the last calls, for the log.
func take_times() -> Array:
	_lock.lock()
	var t := _times
	_times = []
	_lock.unlock()
	return t


## Closes the microphone and stops the thread. Call this before the end of the app.
func stop() -> void:
	if _thread == null:
		return
	_lock.lock()
	_want = false
	_quit = true
	_lock.unlock()
	_wake.post()
	_thread.wait_to_finish()
	_thread = null
	_quit = false


func _ask(on: bool) -> void:
	_lock.lock()
	_want = on
	_old = on
	if on and _state == BAD:
		_state = OFF
	_lock.unlock()
	if _thread == null:
		_thread = Thread.new()
		_thread.start(_work)
	_wake.post()


func _work() -> void:
	var is_on := false
	while true:
		_wake.wait()
		_lock.lock()
		var on := _want
		var end := _quit
		if on != is_on:
			_state = OFF   # From now, read() does not use the buffer.
		_lock.unlock()
		if on != is_on:
			var t := Time.get_ticks_usec()
			var ok: bool = device.call(on) == OK
			var ms := (Time.get_ticks_usec() - t) / 1000.0
			is_on = on and ok
			_lock.lock()
			_times.append([on, ms])
			if is_on:   # A new buffer. Keep its first sound.
				_old = false
			_state = ON if is_on else BAD if on else OFF
			_lock.unlock()
		if end:
			return
