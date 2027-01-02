# SPDX-License-Identifier: LGPL-2.1-or-later
## Tests that a slow microphone does not stop the main thread. A function replaces the device. It gives no sound.
## Run: godot --headless --path app -s res://tests/microphone_test.gd
extends SceneTree

const Microphone := preload("res://voice/microphone.gd")
const SLOW := 120   # Milliseconds for one call of the device

var count := 0
var fails := 0
var calls: Array = []
var answer := OK
var lock := Mutex.new()
var rec_read := 0   # Time of the last read of the simulated buffer
var lost := 0


func _initialize() -> void:
	create_timer(30.0).timeout.connect(func() -> void:
		print("FAIL: the test did not complete in 30 seconds")
		quit(1))
	run.call_deferred()


func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: ", what)


func device(on: bool) -> Error:
	OS.delay_msec(SLOW)
	lock.lock()
	calls.append([on, OS.get_thread_caller_id() == OS.get_main_thread_id()])
	lock.unlock()
	return answer if on else OK


## One value for each millisecond. A buffer that is full loses its sound.
func source() -> PackedVector2Array:
	var now := Time.get_ticks_msec()
	var n := now - rec_read
	rec_read = now
	if n > 186:
		lost += n
		n = 0
	var out := PackedVector2Array()
	out.resize(n)
	return out


## Gives the time of a call in milliseconds.
func time(f: Callable) -> float:
	var t := Time.get_ticks_usec()
	f.call()
	return (Time.get_ticks_usec() - t) / 1000.0


func rest() -> void:
	await create_timer(SLOW * 3.5 / 1000.0).timeout


func run() -> void:
	var m := Microphone.new()
	m.device = device
	check(time(m.open) < SLOW * 0.5, "open() does not wait for the device")
	check(m.state() == Microphone.OFF and time(m.read) < SLOW * 0.5, "read() does not wait while the device starts")
	await rest()
	check(m.state() == Microphone.ON and calls == [[true, false]], "the second thread opened the device: %s" % [calls])
	check(time(m.close) < SLOW * 0.5, "close() does not wait for the device")
	await rest()
	check(m.state() == Microphone.OFF and calls.size() == 2 and calls[1] == [false, false], "the second thread closed the device: %s" % [calls])
	var t := m.take_times()
	check(t.size() == 2 and t[0][0] and not t[1][0] and t[0][1] >= SLOW * 0.9, "the log gets the two times: %s" % [t])
	check(m.take_times().is_empty(), "the log gets each time only once")
	# The user starts and stops faster than the device.
	for i in 5:
		m.open()
		m.close()
	await rest()
	check(m.state() == Microphone.OFF and (calls.size() == 2 or calls[-1][0] == false), "after quick changes, the microphone is off: %s" % [calls])
	m.close()
	m.open()
	await rest()
	check(m.state() == Microphone.ON, "the last request has priority")
	m.close()
	await rest()
	# The device has a buffer of 186 ms. The main thread stops for 400 ms, as with a slow picture.
	m.source = source
	m.open()
	await rest()
	m.read()
	rec_read = Time.get_ticks_msec()
	lost = 0
	OS.delay_msec(400)
	check(m.read().size() >= 300 and lost == 0, "a slow picture loses no sound: %d ms lost" % lost)
	m.close()
	OS.delay_msec(50)
	check(m.read().is_empty(), "after close(), there is no more sound")
	await rest()
	m.source = func() -> PackedVector2Array: return PackedVector2Array()
	answer = FAILED
	m.open()
	await rest()
	check(m.state() == Microphone.BAD, "a device that does not start gives BAD")
	answer = OK
	m.open()
	await rest()
	check(m.state() == Microphone.ON, "after an error, a new start is possible")
	m.stop()
	check(calls[-1][0] == false, "stop() closes the device")
	m.stop()
	Microphone.new().stop()   # Without a start, there is no thread.
	# 0.5 s with a high level and 1.5 s with a low level, in one block
	var v := VoiceInput.new()
	var levels := PackedFloat32Array()
	levels.resize(96000)
	levels.fill(0.0001)
	for i in 24000:
		levels[i] = 0.02
	v._add_sound(levels)
	check(absf(v._speech_at - 0.5) < 0.03, "a long block keeps the time of its pause: %.2f s" % v._speech_at)
	v._mic.stop()
	v.free()
	print("microphone_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)
