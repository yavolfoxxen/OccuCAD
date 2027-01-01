# SPDX-License-Identifier: LGPL-2.1-or-later
# "Wrap" and "Fill with pattern": the number pad selects "Raised" or "Cut". The user types a size more than zero.
extends RefCounted

const ERROR := "Type a size more than zero. Select \"Raised\" or \"Cut\"."

static func negative(ui: Node, e: String) -> bool:
	var h := e.strip_edges()
	if ui == null or h == "":
		return h.begins_with("-")
	var r: Dictionary = ui.cad.exec({"cmd": "eval", "expr": h})
	return float(r.get("value", 0.0)) < 0.0 if r.get("ok", false) else h.begins_with("-")

static func make(value: String) -> Dictionary:
	return {"value": value, "initial": value}

## The core keeps a cut of a pattern as a positive depth, and raised shapes as a negative depth.
static func from_fill(ui: Node, stored: String) -> Dictionary:
	var raised := negative(ui, stored)
	var c := make("raised" if raised else "cut")
	c["stored"] = stored
	c["shown"] = opposite(stored) if raised else stored.strip_edges()
	return c

static func fill_value(c: Dictionary, e: String) -> String:
	var h := e.strip_edges()
	if c.has("stored") and h == c["shown"] and c["value"] == c["initial"]:
		return str(c["stored"])   # Keep the expression of an older file.
	return opposite(h) if c["value"] == "raised" else h

static func opposite(e: String) -> String:
	var h := e.strip_edges()
	if h.begins_with("-"):
		var rest := h.substr(1).strip_edges()
		if _simple(rest):
			return rest
		if _enclosed(rest):
			return rest.substr(1, rest.length() - 2).strip_edges()
	return "-" + h if _simple(h) else "-(%s)" % h

static func _simple(s: String) -> bool:
	if s.is_valid_identifier():
		return true
	var t := s
	for u: String in ["mm", "cm", "in", "deg", "m"]:
		if t.ends_with(u):
			t = t.left(t.length() - u.length()).strip_edges()
			break
	if t == "" or t == ".":
		return false
	var dots := 0
	for ch in t:
		if ch == ".":
			dots += 1
		elif ch < "0" or ch > "9":
			return false
	return dots <= 1

static func _enclosed(s: String) -> bool:
	if s.length() < 2 or not s.begins_with("(") or not s.ends_with(")"):
		return false
	var level := 0
	for i in s.length():
		if s[i] == "(":
			level += 1
		elif s[i] == ")":
			level -= 1
			if level == 0 and i < s.length() - 1:
				return false
	return level == 0

## For a number pad of a function that does not go through the keys of the main interface.
static func refused(ui: Node, e: String) -> bool:
	if not negative(ui, e):
		return false
	ui.toast(ERROR, true)
	return true
