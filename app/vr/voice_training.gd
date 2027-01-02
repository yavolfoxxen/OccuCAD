# SPDX-License-Identifier: LGPL-2.1-or-later
# The voice training. The user says the words that the app shows, and the app learns how the speech model hears this user.
# For example, the model hears "delight" when the user says "delete". Then "delight" also starts "delete".
# The speech model does not change. The file keeps only words. The app does not keep the sound.
extends RefCounted

const AppLog := preload("res://app_log.gd")
const Actions := preload("actions.gd")
const ScanEditor := preload("res://cloud/scan_editor.gd")
const SculptEditor := preload("res://sculpt/sculpt_editor.gd")
const MeshEditor := preload("res://mesh/mesh_editor.gd")
const JointEditor := preload("joint_editor.gd")
const ApartEditor := preload("apart_editor.gd")
const PlateEditor := preload("plate_editor.gd")

const FILE := "user://voice_training.cfg"
const TITLE := "Voice training"
const SETS := {
	"First words": ["delete", "undo", "redo", "save", "finish", "done", "sketch", "line", "circle", "rectangle", "arc", "trim", "extrude", "cut", "hole", "fillet", "chamfer", "mirror", "move"],
	"Sketch": ["line", "circle", "rectangle", "arc", "slot", "polygon", "curve", "point", "trim", "extend", "offset", "mirror", "tangent", "parallel", "horizontal", "vertical", "equal", "dimension", "finish"],
	"Solids": ["extrude", "cut", "revolve", "sweep", "loft", "hole", "fillet", "chamfer", "hollow", "join", "subtract", "box", "cylinder", "sphere", "cone", "torus", "move"],
	"Sculpture": ["add clay", "remove clay", "smooth", "inflate", "crease", "pinch", "twist", "flatten", "mask", "mirror", "larger brush", "smaller brush", "new sculpture", "delete sculpture", "finish sculpture"],
	"Mesh": ["extrude", "inset", "bevel", "divide", "bridge", "fill", "loop cut", "smooth", "delete", "finish mesh"],
	"Scan": ["clean scan", "sphere", "box", "cut", "set as bottom", "compare", "keep", "delete", "close scan"],
}
## What a command does, if its tool has no text for this
const ABOUT := {"delete": "Removes the selected elements.", "undo": "Goes back one step.", "redo": "Does the step again.", "save": "Saves the part.", "say_remove": "The brush removes clay.", "say_larger": "Makes the brush larger.", "say_smaller": "Makes the brush smaller.",
	"say_carve": "Removes layers that follow the surface.", "say_fill": "Fills the hollows of an area.", "say_sharpen": "Makes the details stronger.", "say_no_paint": "The brush removes the paint.",
	"say_red": "Selects red for the brush Paint.", "say_orange": "Selects orange for the brush Paint.", "say_yellow": "Selects yellow for the brush Paint.", "say_green": "Selects green for the brush Paint.", "say_blue": "Selects blue for the brush Paint.", "say_purple": "Selects purple for the brush Paint.", "say_pink": "Selects pink for the brush Paint.", "say_brown": "Selects brown for the brush Paint.", "say_white": "Selects white for the brush Paint.", "say_black": "Selects black for the brush Paint.",
	"say_new": "Keeps this sculpture and starts a new one.", "say_delete": "Deletes this sculpture. Undo gives it back.",
	"scan_clean": "Finds the bad points of the scan.", "scan_sphere": "Selects points with a sphere.", "scan_box": "Selects the points in a box.", "scan_cut": "Hides a part of the scan, so that you see its inside.", "scan_level": "Makes the selected face the bottom of the scan.",
	"scan_compare": "Shows the difference between the scan and the part with colors.", "scan_keep": "Deletes the visible points that are not selected.", "scan_delete": "Deletes the selected points.", "scan_close": "Closes the scan tools."}
const TRIES := 3        # For one word
const LATE := 15000    # The tool that the user starts in this time after a refused sound is probably the tool that the user said.
const MOST := 3         # Learned texts for one word
## A learned text must not have these words, because they are parts of a size.
const NUMBERS := ["zero", "oh", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten", "eleven", "twelve", "thirteen", "fourteen", "fifteen", "sixteen", "seventeen", "eighteen", "nineteen",
	"twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety", "hundred", "thousand", "half", "quarter", "point", "inch", "inches", "degree", "degrees", "millimeter", "millimeters", "millimetre", "millimetres"]
## A learned text must not be one of these words alone.
const SHORT := ["a", "an", "and", "the", "to", "too", "for", "of", "by", "at", "in", "on", "it", "is", "won", "ate", "set", "minus", "plus", "times", "over", "pi", "foot", "feet", "meter", "meters", "okay", "cancel", "yes", "no", "uh", "um",
	"width", "height", "depth", "length", "radius", "diameter", "angle", "thickness", "distance", "count", "size"]

var ui: Node3D
var file := FILE
var words := {}            # What the model hears -> the phrase of the app
var difficult := {}        # Phrase of the app -> number of times that the app did not understand it
var _refused_at := -LATE   # Time of the last refused sound, in milliseconds
var _confirmed := {}       # Words -> phrase: the user accepted this guess one time.
var _list: Array = []      # The words of this training
var _ids := {}             # The phrases of this training: phrase -> command
var _step := -1            # -1: no training is in progress.
var _heard: Array = []     # What the model heard for the present word, without the correct answers
var _last := ""            # The answer to the last word
var _good := 0
var _learned := 0

func read() -> void:
	words = {}
	difficult = {}
	var c := ConfigFile.new()
	if c.load(file) != OK:
		return
	for h: String in c.get_section_keys("words") if c.has_section("words") else []:
		words[h] = str(c.get_value("words", h))
	for p: String in c.get_section_keys("difficult") if c.has_section("difficult") else []:
		difficult[p] = int(c.get_value("difficult", p))

func _save() -> void:
	if words.is_empty() and difficult.is_empty():
		if FileAccess.file_exists(file):
			DirAccess.remove_absolute(file)
		return
	var c := ConfigFile.new()
	for h: String in words:
		c.set_value("words", h, words[h])
	for p: String in difficult:
		c.set_value("difficult", p, difficult[p])
	c.save(file)

## Adds the learned texts to a list of phrases. A phrase of the app always has priority.
func add_to(list: Dictionary) -> Dictionary:
	var more := {}
	for h: String in words:
		if list.has(words[h]) and not list.has(h):
			more[h] = list[words[h]]
	list.merge(more)
	return list

## The phrase of the app for the text that the model heard, for the message to the user. "delight ten" gives "delete ten".
func shown(text: String) -> String:
	for h: String in words:
		if text == h or text.begins_with(h + " "):
			return words[h] + text.substr(h.length())
	return text

# --- The words with problems ---

func refused() -> void:
	_refused_at = Time.get_ticks_msec()

## The user started this tool with the wheel, a panel or the voice.
func used(id: String) -> void:
	if Time.get_ticks_msec() - _refused_at > LATE or id in ["undo", "redo", "help", "train_voice"]:
		return
	var p := _phrase(id, _of_mode())
	if p != "":
		_refused_at = -LATE
		difficult[p] = int(difficult.get(p, 0)) + 1
		_save()

## The user accepted a guess for these words. After two times, the app learns them.
func confirmed(heard: String, id: String) -> void:
	_refused_at = -LATE
	var p := _phrase(id, _of_mode())
	if p == "" or refusal(heard, p) != "":
		return
	if _confirmed.get(heard) != p:
		_confirmed[heard] = p
	elif words.values().count(p) < MOST:
		words[heard] = p
		_save()
		_lists()

## The phrases of the open mode
func _of_mode() -> Dictionary:
	return ui.added_mode().phrases() if ui.added_mode() != null else Actions.phrases(ui.active != 0)

## The usual phrase for a command: a word of the training, or the name of the tool
static func _phrase(id: String, list: Dictionary) -> String:
	for s: String in SETS:
		for w: String in SETS[s]:
			if list.get(w) == id:
				return w
	var k: Variant = list.find_key(id)   # The names come before the other words.
	return k if k != null else ""

# --- The rules for a learned text ---

## All phrases of all modes: phrase -> Array of commands
func _all() -> Dictionary:
	var out := {}
	for l: Dictionary in [Actions.phrases(false), Actions.phrases(true), SculptEditor.phrases(), ScanEditor.phrases(), MeshEditor.phrases()]:
		for k: String in l:
			out.get_or_add(k, []).append(l[k])
	return out

## These commands remove something, so the model must hear the same text two times.
static func _removes(ids: Array) -> bool:
	return ids.any(func(i: String) -> bool: return ["delete", "kill", "remove", "clear", "loose", "keep"].any(func(w: String) -> bool: return i.contains(w)))

## Number of letters to change, to add or to remove
static func difference(a: String, b: String) -> int:
	var row := range(b.length() + 1)
	for i in a.length():
		var last: int = row[0]
		row[0] = i + 1
		for j in b.length():
			var up: int = row[j + 1]
			row[j + 1] = mini(mini(up, row[j]) + 1, last + (0 if a[i] == b[j] else 1))
			last = up
	return row[b.length()]

## The reason why the app must not learn this text for this phrase, or "".
func refusal(heard: String, phrase: String) -> String:
	var w := heard.split(" ", false)
	if heard.length() < 3 or w.size() > 4 or heard in SHORT:
		return "\"%s\" is too short or too long." % heard
	for n in w:
		if n in NUMBERS:
			return "\"%s\" contains a number." % heard
	var all := _all()
	var ids: Array = all.get(phrase, [])
	for p: String in all:
		if difference(p, heard) <= 1 and not all[p].any(func(i: String) -> bool: return i in ids):
			return "\"%s\" is almost the same as \"%s\"." % [heard, p]
	for h: String in words:
		if words[h] != phrase and difference(h, heard) <= 1:
			return "\"%s\" is almost the same as a different learned word." % heard
	return ""

## The texts that the model heard two times. One time is not sufficient, because the user can say a wrong word.
## For a command that removes something, the two texts must be equal. For the others, a small difference is permitted.
func repeated(texts: Array, phrase: String) -> Array:
	var limit := 0 if _removes(_all().get(phrase, [])) else 2
	var out: Array = []
	for i in texts.size():
		for j in texts.size():
			var a: String = texts[i].replace(" ", "")
			if i != j and difference(a, texts[j].replace(" ", "")) <= mini(limit, a.length() / 3) and not texts[i] in out:
				out.append(texts[i])
	return out

# --- The panel ---

func open() -> void:
	_stop()
	if not ui.can_speak():
		ui.toast("Voice entry is not available now. Wait and try again.", true)
		return
	if ui.keypad.visible:
		ui.keypad.cancel()
	var l := []
	if not difficult.is_empty():
		l.append(["Words with problems: %d" % difficult.size(), begin_problems, Color("7a5a1a")])
	for s: String in SETS:
		l.append(["%s: %d" % [s, SETS[s].size()], begin.bind(s), Color("20734a")])
	l.append(["Select one tool", _show_tools])
	if not words.is_empty():
		l.append(["Learned words: %d" % words.size(), _show_words])
	if not words.is_empty() or not difficult.is_empty():
		l.append(["Remove the training", clear, Color("4a3340")])
	_panel(TITLE, "Say the words on the panel. The app learns how it hears you. It keeps no sound.", l, 2)

func begin(set_: String) -> void:
	_begin(SETS[set_].duplicate(), _phrases_of(set_))

## Only the words that the app did not understand. The word with the most problems is the first one.
func begin_problems() -> void:
	var all := _of_mode()
	for l: Dictionary in [Actions.phrases(false), Actions.phrases(true), SculptEditor.phrases(), MeshEditor.phrases(), ScanEditor.phrases()]:
		all.merge(l)
	var l := difficult.keys().filter(func(p: String) -> bool: return all.has(p))
	l.sort_custom(func(a: String, b: String) -> bool: return difficult[a] > difficult[b])
	if l.is_empty():
		ui.toast("There are no words with problems.")
	else:
		_begin(l, all)

## All tools of the open mode
func _show_tools() -> void:
	var all := _of_mode()
	var l := [["Back", open]]
	for id: String in Actions.leaves(ui._wheel_of(ui.mode_name())):
		var p := _phrase(id, all)
		if p != "":
			l.append([p, _begin.bind([p], all)])
	_panel(TITLE, "Select the tool that the app does not understand.", l, 2)

func _begin(list: Array, ids: Dictionary) -> void:
	_list = list
	_ids = ids
	_step = 0
	_heard = []
	_last = ""
	_good = 0
	_learned = 0
	ui.voice.set_commands(add_to(_ids.duplicate()))
	_show()

## The phrases of the mode that has these words. Words of the other modes do not disturb the training.
static func _phrases_of(set_: String) -> Dictionary:
	match set_:
		"Sketch":
			return Actions.phrases(true)
		"Sculpture":
			return SculptEditor.phrases()
		"Mesh":
			return MeshEditor.phrases()
		"Scan":
			return ScanEditor.phrases()
	var out := Actions.phrases(false)
	out.merge(Actions.phrases(true))
	return out

## What this command does
static func about(id: String) -> String:
	if ABOUT.has(id):
		return ABOUT[id]
	for l: Dictionary in [SculptEditor.LIST, MeshEditor.LIST, ScanEditor.LIST, JointEditor.LIST, PlateEditor.LIST, ApartEditor.LIST]:
		if l.has(id):
			return l[id].get("hint", "")
	return Actions.hint(id)

func _panel(title: String, text: String, buttons: Array, columns := 0, place := true) -> void:
	ui.questions._message = {"title": title, "text": text, "buttons": buttons, "columns": columns}
	ui._show_table("message", place)

## True while the panel shows a word. If the user closed the panel, the training stops.
func on() -> bool:
	if _step >= 0 and not (ui.table.visible and ui._table_kind == "message" and ui.questions._message.get("title", "").begins_with(TITLE)):
		_stop()
	return _step >= 0

func _show() -> void:
	var text := "Hold the trigger of the second hand and say: \"%s\". %s" % [_list[_step], about(_ids.get(_list[_step], ""))]
	if _last != "":
		text += "\n" + _last
	_panel("%s: %d of %d" % [TITLE, _step + 1, _list.size()], text, [["Next word", _next], ["Stop", _end, Color("4a3340")]], 0, _step == 0 and _heard.is_empty())

## heard: the words of the model without a list. id: the command, or "" if the app refused the words.
func hear(heard: String, id: String) -> void:
	heard = heard.strip_edges()
	var phrase: String = _list[_step]
	if id != "" and id == _ids.get(phrase):
		_good += 1
		if _heard.is_empty() and difficult.erase(phrase):
			_save()
		_last = "Correct."
		_learn(phrase)
		_next()
		return
	if heard == "":
		_last = "The app heard nothing."
		_show()
		return
	_heard.append(heard)
	if not difficult.has(phrase):
		difficult[phrase] = 1
		_save()
	_last = "The app heard \"%s\". Say it again." % heard
	if _heard.size() >= TRIES or not repeated(_heard, phrase).is_empty():
		if _learn(phrase) == 0 and _heard.size() < TRIES:
			_show()
			return
		_next()
		return
	_show()

## Keeps the texts that are safe. Gives their number.
func _learn(phrase: String) -> int:
	var n := 0
	var why := ""
	for h: String in repeated(_heard, phrase):
		var no := refusal(h, phrase)
		if no != "":
			why = no
		elif words.values().count(phrase) < MOST and words.get(h) != phrase:
			words[h] = phrase
			n += 1
	if n > 0:
		_learned += 1
		difficult.erase(phrase)
		_last = "The app learned how you say \"%s\"." % phrase
		_save()
	elif not _heard.is_empty() and _last != "Correct.":
		_last = ("The app cannot learn \"%s\". %s" % [phrase, why if why != "" else "It heard different words each time."]) + " Use a longer text for this tool. \"Help\", then \"Tools\" shows the names."
	return n

func _next() -> void:
	_heard = []
	_step += 1
	if _step >= _list.size():
		_end()
	else:
		_show()

func _end() -> void:
	var text := "%d of %d words were correct. The app learned %d words." % [_good, _list.size(), _learned]
	AppLog.write("Voice training: %d words, %d correct, %d learned" % [_list.size(), _good, _learned])   # No spoken words: they are private.
	_stop()
	_panel(TITLE, text, [["More words", open, Color("20734a")], ["Learned words", _show_words], ["Close", _close]])

func _show_words() -> void:
	var l := []
	for h: String in words:
		l.append(["Remove: \"%s\" is \"%s\"" % [h, words[h]], _forget.bind(h)])
	l.append(["Back", open])
	_panel(TITLE, "Push a word to remove it." if not words.is_empty() else "The app did not learn a word.", l, 1)

func _forget(h: String) -> void:
	words.erase(h)
	_save()
	_lists()
	_show_words()

func clear() -> void:
	words = {}
	difficult = {}
	_save()
	_lists()
	ui.toast("The app removed the voice training.")
	_close()

func _close() -> void:
	_stop()
	ui.table.visible = false

func _stop() -> void:
	if _step >= 0:
		_step = -1
		_lists()

func _lists() -> void:
	if ui.voice != null:
		ui.voice.set_commands(ui.spoken._phrases())
