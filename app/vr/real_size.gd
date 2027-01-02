# SPDX-License-Identifier: LGPL-2.1-or-later
# The size of a solid in the table of its scale or its import. The user types the real size, and the app calculates the factor.
extends RefCounted

const U := preload("util.gd")
const BUTTONS := ["real_size"]

var ui: Node3D

## The size immediately after this feature, or null. Later features do not change it.
func size_of(f: Dictionary) -> Variant:
	if not f.get("type", "") in ["scale", "import"] or f.get("type") == "import" and f.get("op", "new") != "new" \
			or f.get("suppressed", false) or str(f.get("error", "")) != "":
		return null
	var id := int(f["id"])
	var r: Dictionary = ui.cad.exec({"cmd": "measure", "feature": id, "body": id if f["type"] == "import" else int(f.get("body", 0))})
	return U.v3(r["max"]) - U.v3(r["min"]) if r.get("ok", false) else null

func rows(f: Dictionary) -> Array:
	var s: Variant = size_of(f)
	if s == null:
		return []
	var out := [{"text": "Size X, Y, Z", "w": 0.31}]
	for i in 3:
		out.append({"id": "real_size:%d" % i, "text": U.length(s[i], 2), "w": 0.23, "align": 1})
	return [out]

## The field of the factor for this axis
static func field(f: Dictionary, axis: int) -> String:
	return "scale" if f["type"] == "import" else "factor" if f.has("factor") else "xyz"[axis]

func press(_k: String, a: String) -> void:
	if ui.cad.calculating() > 0:   # The size is not for the present factor.
		ui.toast("Wait. The app calculates.", true)
		return
	var f: Dictionary = ui._feature(ui._shown)
	var s: Variant = size_of(f)
	var axis := int(a)
	if s == null or s[axis] <= 0.0:
		return
	var key := field(f, axis)
	var now := float(ui.cad.exec({"cmd": "eval", "expr": str(f.get(key, "1"))}).get("value", 1.0))
	var first := U.num(s[axis] / now, 6)   # The size with the factor 1
	var id := int(f["id"])
	ui.ask_live("Size in %s" % "XYZ"[axis], U.num(s[axis]), func(e: String) -> Dictionary:
		return {"cmd": "feature.edit", "feature": id, key: ("%s / %s" if e.is_valid_float() else "(%s) / %s") % [e, first]})
