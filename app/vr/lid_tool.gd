# SPDX-License-Identifier: LGPL-2.1-or-later
# The rows of a lid with screws or clips in the table of the feature, and the next value after a push.
# It has no state and calls no command, so a test can call it directly.
extends RefCounted

const FITS := {"thread": "For a thread", "insert": "For a heat-set insert", "nut": "For a nut"}
const HEADS := {"none": "On the lid", "counterbore": "Counterbore", "countersink": "Countersink"}

static func has_screws(f: Dictionary) -> bool:
	return f.get("type") == "lid" and f.get("kind", "edge") == "screws"

static func has_clips(f: Dictionary) -> bool:
	return f.get("type") == "lid" and f.get("kind", "edge") == "clips"

## The name of the button that starts the tool for the places. Empty if the lid has no places.
static func places_button(f: Dictionary) -> String:
	return "Set or remove screws" if has_screws(f) else "Set or remove clips" if has_clips(f) else ""

## The sizes that the core can calculate
static func more_sizes(f: Dictionary) -> Array:
	return ["post", "post_depth"] if has_screws(f) else ["clip_length"] if has_clips(f) else []

static func rows(f: Dictionary) -> Array:
	if has_clips(f):
		var l: Array = [
			[{"text": "Openings", "w": 0.4}, {"id": "lid_open", "text": "Hidden in the wall" if f.get("clip_hidden", false) else "Through the wall", "w": 0.6}],
			_places(f, int(f.get("clips", 0)))]
		if f.has("bend"):   # The user must compare it with the material. Thus the app gives no limit.
			l.append([{"text": "Stretch of the arm", "w": 0.4}, {"text": "%.1f %% when the lid closes" % float(f["bend"]), "w": 0.6}])
		return l
	if not has_screws(f):
		return []
	return [
		[{"text": "Screw", "w": 0.4}, {"id": "screws", "text": f["screw"], "w": 0.6}],
		[{"text": "Holes in the box", "w": 0.4}, {"id": "lid_fit", "text": FITS[f.get("post_fit", "thread")], "w": 0.6}],
		[{"text": "Head", "w": 0.4}, {"id": "lid_head", "text": HEADS[f.get("head", "none")], "w": 0.6}],
		_places(f, int(f.get("screws", 0)))]

static func _places(f: Dictionary, n: int) -> Array:
	return [{"text": "Places", "w": 0.4}, {"id": "pin_auto", "text": "Selected: %d" % n if f.get("places") is Array else "Automatic: %d" % n, "w": 0.6}]

## The screw sizes for the table
static func screws(all: Array, length: Callable) -> Array:
	return all.map(func(s: Dictionary) -> Array: return [{"id": "screw:%s" % s["screw"], "text": s["screw"], "w": 0.3, "align": 1}, {"text": "Hole in the lid: %s" % length.call(s["normal"]), "w": 0.7}])

## The edit for a push on "lid_kind", "lid_fit", "lid_head" or "lid_open". Gives {} for a different row.
static func next(f: Dictionary, row: String, kinds: Array) -> Dictionary:
	match row:
		"lid_kind":
			return {"kind": _after(kinds, f.get("kind", "edge"))}
		"lid_open":
			return {"clip_hidden": not f.get("clip_hidden", false)}
		"lid_fit":
			return {"post_fit": _after(FITS.keys(), f.get("post_fit", "thread"))}
		"lid_head":
			return {"head": _after(HEADS.keys(), f.get("head", "none"))}
	return {}

static func _after(all: Array, now: String) -> String:
	return all[(all.find(now) + 1) % all.size()]
