# SPDX-License-Identifier: LGPL-2.1-or-later
# The base of a tool for solids that has its own file. part_editor.gd has one object for each tool in `own`.
# A new tool changes only the functions that it needs. Its steps are in STEPS in part_tools.gd.
extends RefCounted

const U := preload("util.gd")

var part: RefCounted

## The user starts a tool, or stops this one.
func clear() -> void:
	pass

## True if this step is not necessary.
func skips(_step: String, _data: Dictionary) -> bool:
	return false

## A different question for the number of this step: text, value and unit. []: the question in ASK
func question(_step: String) -> Array:
	return []

## True if this tool opens the number pad itself for this step.
func ask(_step: String) -> bool:
	return false

## Each frame. True if this tool uses the trigger and the thumbstick in this step.
## o, d: the ray of the hand. pulls: the trigger pulls an arrow.
func control(_main: Variant, _o: Vector3, _d: Vector3, _can_point: bool, _pulls: bool) -> bool:
	return false

## Draws the preview. Gives the text and its position: {text, at}. Without "at", the text is in front of the hand.
func preview(_r: U.Ribbons3, _w: float) -> Dictionary:
	return {}

## The instruction of this step. text: the usual text of HOW
func how(_step: String, text: String) -> String:
	return text

## Push A or the thumbstick. True if this tool uses it in this step.
func next(_step: String) -> bool:
	return false

## Puts the type and the values of the feature into the command for the core.
func command(tool: String, d: Dictionary, _op: String) -> void:
	d["type"] = tool

## Sends the command, and gives the answer of the core.
func send(d: Dictionary) -> Dictionary:
	return part.ui.exec(d)
