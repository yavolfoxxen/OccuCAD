# SPDX-License-Identifier: LGPL-2.1-or-later
# Shows how much time the app needs for each frame. The user turns it on in the help panel ("Show the frame times").
# The text is below the hand panel. It changes two times each second, so that the display itself costs almost nothing.
extends RefCounted

const U := preload("util.gd")
const PERIOD := 0.5          # Seconds between two texts
const SLOW := 0.018          # The headset needs a frame each 13.9 ms. This frame is too late.

var ui: Node3D
var on := false
var text := ""               # The last text. It is also in the log.
var _node: Label3D
var _measured := false       # The engine measures the time of the graphics only while the display is on.
var _t := 0.0
var _frames := 0
var _slow := 0
var _longest := 0.0
var _script := 0.0           # Sum and longest time of the interface, in ms
var _script_longest := 0.0
var _draw := 0.0             # Sum of the time to send the picture to the graphics processor
var _gpu := 0.0

func setup() -> void:
	_node = ui._label(30, 0.00034)
	_node.vertical_alignment = VERTICAL_ALIGNMENT_TOP
	_node.horizontal_alignment = HORIZONTAL_ALIGNMENT_LEFT
	_node.visible = false

## Call one time for each frame. dt: time of the frame in seconds. ms: time of the interface in this frame.
func update(dt: float, ms: float) -> void:
	var port: RID = ui.get_viewport().get_viewport_rid()
	if on != _measured:
		_measured = on
		RenderingServer.viewport_set_measure_render_time(port, on)
		_clear()
		text = ""
	_node.visible = on and ui.hand_panel.visible
	if not on:
		return
	_t += dt
	_frames += 1
	_slow += int(dt > SLOW)
	_longest = maxf(_longest, dt)
	_script += ms
	_script_longest = maxf(_script_longest, ms)
	_draw += RenderingServer.viewport_get_measured_render_time_cpu(port)
	_gpu += RenderingServer.viewport_get_measured_render_time_gpu(port)
	if _t >= PERIOD:
		_write()
		_clear()
	if _node.visible:
		var b: Basis = ui.hand_panel.global_basis.orthonormalized()
		_node.global_transform = Transform3D(b, ui.hand_panel.to_global(Vector3(-0.145, -ui.hand_panel.size_px.y / ui.hand_panel.PPM * 0.5 - 0.006, 0)))

func _clear() -> void:
	_t = 0.0
	_frames = 0
	_slow = 0
	_longest = 0.0
	_script = 0.0
	_script_longest = 0.0
	_draw = 0.0
	_gpu = 0.0

func _write() -> void:
	var gpu := "%.1f ms" % (_gpu / _frames) if _gpu > 0.0 else "not known"   # Some graphics drivers do not measure it.
	text = "%d frames per second, %d slow of %d, longest %.0f ms\nInterface %.1f ms (longest %.1f), drawing %.1f ms\nGraphics processor %s, %d draw calls\n%s" % [
		roundi(_frames / _t), _slow, _frames, _longest * 1000.0, _script / _frames, _script_longest, _draw / _frames, gpu,
		Performance.get_monitor(Performance.RENDER_TOTAL_DRAW_CALLS_IN_FRAME), contents()]
	_node.text = text
	_node.modulate = U.C_BAD if _slow > 0 else U.C_TEXT

## What the app shows now. The times have no value without it.
func contents() -> String:
	var l := PackedStringArray()
	if ui.scan.active:
		l.append("Scan: %d points" % int(ui.scan.state.get("alive", 0)))
	if ui.mesh.active:
		l.append("Mesh: %d triangles" % int(ui.mesh.state.get("triangles", 0)))
	if ui.clay.active:
		l.append("Clay: %d triangles" % int(ui.clay.state.get("triangles", 0)))
	if ui.active != 0:
		l.append("Sketch: %d curves" % ui.sketch.view.lines.size())
	l.append("%d solids" % ui.part.bodies.size() if ui.part.bodies.size() != 1 else "1 solid")
	if ui.section.on:
		l.append("section view")
	if ui.magnifier.on:
		l.append("magnifier")
	return ", ".join(l)
