# SPDX-License-Identifier: LGPL-2.1-or-later
# The parts of the interface that the part editor uses, for the tests that call its tools directly.
# A number pad keeps its question until answer(). There are no hands and no controllers.
extends Node3D

const PartEditor := preload("res://vr/part_editor.gd")

class Section extends RefCounted:
	var on := false
	var moving := false
	func spans(_o: Vector3, _d: Vector3, _body := 0) -> Array:
		return [[0.0, INF]]
	func hides(_p: Vector3, _body := 0) -> bool:
		return false
	func stop() -> void:
		pass


class View extends RefCounted:
	var scale := 0.001   # The size of 1 mm in the room
	func mm() -> float:
		return scale
	func other_width(_a: float, _b: float) -> bool:
		return false
	func turn_about(_at: Vector3, _turn: Quaternion) -> void:
		pass


class Clay extends RefCounted:
	var replaced := {}
	func point_on(_o: Vector3, _d: Vector3) -> Variant:
		return null


class Off extends RefCounted:   # A check of the part that is not on
	var on := false


class Weight extends RefCounted:   # No material
	func grams(_body: int) -> float:
		return 0.0


class Mine extends RefCounted:
	func tools(_mode: String) -> Array:
		return []


class Magnifier extends RefCounted:
	var on := false
	func scale() -> float:
		return 1.0


class FeatureTable extends RefCounted:
	func _size_name(_f: Dictionary, field: String) -> String:
		return field


class SketchDims extends RefCounted:   # The pointer shows no dimension
	func marked() -> Array:
		return []


## The number pad has only the purple key here.
class Keypad:
	var visible := false
	var text := ""
	var extra := Callable()
	var choice := {}
	func add_extra(_label: String, action: Callable) -> void:
		extra = action
	func add_choice(c: Dictionary) -> void:
		choice = c
	func enter(t: String, replace: bool = false) -> void:
		text = t if replace else text + t

var cad: Node
var state := {}
var active := 0   # No open sketch
var part := PartEditor.new()
var model := Node3D.new()
var section := Section.new()
var surface := Off.new()
var view := View.new()
var table := {"visible": false}
var clay := Clay.new()
var magnifier := Magnifier.new()
var supports := Off.new()
var fits := Off.new()
var thin := Off.new()
var strength := Off.new()
var weight := Weight.new()
var mine := Mine.new()
var feature_table := FeatureTable.new()
var sketch_dims := SketchDims.new()
var next_hole := preload("res://vr/next_hole.gd").new()
var keypad := Keypad.new()
var main := {"low": false}
var _table_kind := ""
var _shown := 0
var pad := {}
var errors: Array[String] = []
var said := ""

func exec(c: Dictionary, quiet: bool = false) -> Dictionary:
	var r: Dictionary = cad.exec(c)
	sync()
	if not r.get("ok", false) and not quiet:
		errors.append(r.get("error", ""))
	return r

func sync() -> void:
	next_hole.ui = self
	state = cad.get_state()
	part.load_state(state)

func toast(t: String, _bad: bool = false) -> void:
	said = t

func _show_table(_kind: String, _place: bool = true) -> void:
	pass

func show_info(_at: Variant, _info: String, _snap: String) -> void:
	pass

func fit() -> void:
	pass

## A fixed point at the side of the part
func eye() -> Vector3:
	return Vector3(1.0e6, 0, 0)

func tick(_power: float, _time: float = 0.0) -> void:
	pass

func _feature(id: int) -> Dictionary:
	for f: Dictionary in state.get("features", []):
		if int(f["id"]) == id:
			return f
	return {}

func ask(title: String, value: String, done: Callable, _unit: String = "mm", _cancel: Callable = Callable(), _name: bool = false) -> void:
	pad = {"title": title, "value": value, "done": done}
	keypad.choice = {}

func ask_live(title: String, value: String, make: Callable, unit: String = "mm") -> void:
	ask(title, value, func(e: String) -> void: exec(make.call(e)), unit)

func answer(t: String) -> void:
	var done: Callable = pad.get("done", Callable())
	pad = {}
	if done.is_valid():
		done.call(t)


## Adds the core and the part editor to the tree.
func start(root: Node) -> void:
	cad = ClassDB.instantiate("VrCad")
	add_child(cad)
	add_child(model)
	root.add_child(self)
	part.ui = self
	part.setup()
	sync()


## Waits for the solids.
func ready_() -> void:
	cad.get_state()
	for i in 1500:
		await get_tree().process_frame
		if cad.calculating() == 0:
			break
	await get_tree().process_frame
	state = cad.get_state()
	part.load_bodies(state["bodies"])
	part.load_state(state)
