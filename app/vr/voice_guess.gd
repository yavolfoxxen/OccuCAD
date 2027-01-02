# SPDX-License-Identifier: LGPL-2.1-or-later
# "Did you mean...?" The app does not know the spoken phrase, so this file looks for the tools with the nearest meaning.
# The voice library compares the meaning with a small word model (scripts/meaning). For tools that the model does not know, this file compares
# the words with the names, the spoken phrases and the descriptions of the tools.
# A guess never starts a tool: the user must accept it. A pull of the voice trigger removes the guess and listens again.
extends RefCounted

const U := preload("util.gd")
const Actions := preload("actions.gd")
const Training := preload("voice_training.gd")

const MOST := 3            # Guesses on the panel
const LEAST := 0.5         # Smallest score of a guess
const NEAR := 0.6          # A guess must have this part of the score of the first guess.
const UNKNOWN := 1.5       # The weight of a word that no tool has. A rare word of a tool has approximately 5.
const ALIKE := 0.6         # Smallest similarity of the meaning (scripts/meaning/README.md)
const LETTERS := 0.8        # Words with this part of equal letters are as good as the same meaning, for example "chamfor" for "chamfer".
const ALIKE_NEAR := 0.7    # A guess must have this part of the similarity of the first guess.
const KNOWN := 0.5         # The model must know this part of the tools. If not, the words decide.
const TIME := 10.0         # The panel closes after this time, in seconds.
const HINT := 0.6          # The value of a word that is only in the description
const TITLE := "Did you mean...?"
## Words without a meaning for a tool
const EMPTY := ["a", "an", "the", "to", "of", "i", "want", "can", "you", "please", "it", "its", "this", "that", "these", "my", "me", "need", "would", "like", "do", "with", "in", "on", "at", "is", "and", "or", "for", "be", "so", "let", "lets", "us", "how", "some", "something", "thing",
	"make", "made", "create", "put", "use", "get", "give", "have", "there", "here", "now", "then", "go", "will", "could", "one", "tool", "command", "start", "select", "selected",
	"away", "off", "out", "up", "down", "into", "from", "through", "where", "what", "are", "was", "new", "look", "see", "those", "two", "all", "very", "really", "just", "am", "im", "we", "want", "other", "again", "more"]
## Usual words that the app does not use -> the word of the app
const SAME := {"bigger": "larger", "big": "larger", "enlarge": "larger", "small": "smaller", "shrink": "smaller", "erase": "delete", "rid": "delete", "destroy": "delete", "rounded": "round", "rounding": "round", "smoother": "smooth", "push": "extrude", "raise": "extrude", "thicken": "extrude",
	"spin": "revolve", "lathe": "revolve", "empty": "hollow", "slice": "cut", "drill": "hole", "bore": "hole", "ball": "sphere", "ring": "torus", "donut": "torus", "merge": "join", "combine": "join", "fuse": "join", "glue": "join", "duplicate": "copy", "clone": "copy", "flip": "mirror", "reflect": "mirror",
	"back": "undo", "revert": "undo", "store": "save", "photo": "picture", "image": "picture", "angled": "angle", "slanted": "angle", "bevelled": "chamfer", "beveled": "chamfer", "cube": "box", "block": "box", "tube": "pipe", "pole": "cylinder", "rod": "cylinder", "write": "text", "letter": "text", "word": "text",
	"measurement": "measure", "distance": "dimension", "zoom": "view", "symmetrical": "mirror", "symmetric": "mirror", "symmetry": "mirror", "squeeze": "pinch", "paint": "color", "colour": "color", "turned": "turn", "take": "remove", "throw": "delete", "everything": "view", "finished": "finish", "done": "finish", "complete": "finish",
	"screw": "bolt", "row": "pattern", "repeat": "pattern", "array": "pattern", "name": "variable", "value": "variable", "cover": "lid", "cap": "lid", "symbol": "text", "letters": "text", "words": "text", "straight": "line"}

var ui: Node3D
var ids: Array = []        # The guesses, the best one first
var _heard := ""
var _open := 0.0           # Time until the panel closes
var _sets := {}            # Command -> {word: value}
var _common := {}          # Word -> number of commands that have it
var _of := {}              # The list of phrases for _sets

static func _stem(w: String) -> String:
	w = SAME.get(w, w)
	for e: String in ["ings", "ing", "ers", "ed", "es", "s"]:
		if w.ends_with(e) and w.length() - e.length() >= 3 and not w.ends_with("ss"):
			w = w.trim_suffix(e)
			break
	w = w.trim_suffix("e")
	return SAME.get(w, w).trim_suffix("e")

static func _words(text: String) -> Array:
	var out := []
	for w in text.to_lower().replace("-", " ").replace("'", "").replace(".", " ").replace(",", " ").replace("\"", " ").replace(":", " ").split(" ", false):
		if not w in EMPTY and not w in Training.NUMBERS:
			out.append(_stem(w))
	return out

func _prepare(list: Dictionary) -> void:
	if list == _of:
		return
	_of = list.duplicate()
	_sets = {}
	_common = {}
	for p: String in list:
		var m: Dictionary = _sets.get_or_add(list[p], {})
		for w: String in _words(p):
			m[w] = 1.0
	for id: String in _sets:
		for w: String in _words(Training.about(id)):
			_sets[id][w] = maxf(_sets[id].get(w, 0.0), HINT)
		for w: String in _sets[id]:
			_common[w] = int(_common.get(w, 0)) + 1

## The commands with the nearest meaning, the best one first. list: phrase -> command. near: command -> similarity, from the voice library
func find(heard: String, list: Dictionary, near: Dictionary = {}) -> Array:
	var all := {}
	for p: String in list:
		all[list[p]] = true
	if near.is_empty() or all.keys().filter(func(i: String) -> bool: return near.has(i)).size() < all.size() * KNOWN:
		return _by_words(heard, list)
	var value := {}
	for id: String in all:
		value[id] = near.get(id, 0.0)
	var letters := _letters(heard, list)
	for id: String in letters:
		if letters[id] >= LETTERS:
			value[id] = maxf(value[id], letters[id])
	var out := value.keys().filter(func(i: String) -> bool: return value[i] >= ALIKE)
	if out.is_empty():
		return _by_words(heard, list).filter(func(i: String) -> bool: return not near.has(i))   # A tool without sentences
	out.sort_custom(func(x: String, y: String) -> bool: return value[x] > value[y])
	return out.filter(func(i: String) -> bool: return value[i] >= value[out[0]] * ALIKE_NEAR).slice(0, MOST)

## The part of equal letters in the nearest phrase of each command
static func _letters(heard: String, list: Dictionary) -> Dictionary:
	var out := {}
	var flat := heard.replace(" ", "")
	for p: String in list:
		var name := p.replace(" ", "")
		if absi(flat.length() - name.length()) > maxi(flat.length(), name.length()) * (1.0 - LEAST):
			continue
		var s := 1.0 - Training.difference(flat, name) / float(maxi(maxi(flat.length(), name.length()), 1))
		out[list[p]] = maxf(out.get(list[p], 0.0), s)
	return out

func _by_words(heard: String, list: Dictionary) -> Array:
	_prepare(list)
	var said := _words(heard)
	var score := _letters(heard, list)
	var total := 0.0
	var value := {}
	for w: String in said:   # A word that only few tools have tells more.
		value[w] = log(1.0 + _sets.size() / float(_common[w])) if _common.has(w) else UNKNOWN
	for w: String in value:
		total += value[w]
	for id: String in _sets:
		var s := 0.0
		for w: String in value:
			s += value[w] * float(_sets[id].get(w, 0.0))
		if total > 0.0:   # A tool with fewer other words is better, if the rest is equal.
			score[id] = maxf(score.get(id, 0.0), s / total - 0.002 * _sets[id].size())
	var out := score.keys().filter(func(i: String) -> bool: return score[i] >= LEAST)
	out.sort_custom(func(a: String, b: String) -> bool: return score[a] > score[b])
	return out.filter(func(i: String) -> bool: return score[i] >= score[out[0]] * NEAR).slice(0, MOST)

## Shows the guesses for the words that the app refused. Gives false if there is no guess.
func offer(heard: String, list: Dictionary, near: Dictionary = {}) -> bool:
	close()
	_heard = heard
	ids = find(heard, list, near)
	if ids.is_empty():
		return false
	if ui.table.visible:   # The user needs this table, so it stays.
		ui.toast("The app heard \"%s\". Did you mean \"%s\"? Say \"okay\", or say it again." % [heard, _name(ids[0])], true)
		return true
	_open = TIME
	var l := []
	for id: String in ids:
		l.append([_name(id), accept.bind(id), Color("20734a")])
	l.append(["No", close])
	var text := "The app heard \"%s\"." % heard
	if Training.about(ids[0]) != "":
		text += "\n%s: %s" % [_name(ids[0]), Training.about(ids[0])]
	ui.questions._message = {"title": TITLE, "text": text + "\nTo say it again, pull the voice trigger.", "buttons": l, "columns": 2}
	ui._show_table("message")
	return true

static func _name(id: String) -> String:
	for l: Dictionary in [Training.SculptEditor.LIST, Training.MeshEditor.LIST, Training.ScanEditor.LIST, Training.JointEditor.LIST, Training.PlateEditor.LIST, Training.ApartEditor.LIST, Actions.LIST]:
		if l.has(id):
			return l[id]["label"]
	var p: Variant = Training.SculptEditor.SPOKEN_ONLY.find_key(id)
	return p.capitalize() if p != null else id.capitalize()

func _visible() -> bool:
	return ui.table.visible and ui._table_kind == "message" and ui.questions._message.get("title") == TITLE

func accept(id: String) -> void:
	var heard := _heard
	close()
	ids = []
	ui.spoken.training.confirmed(heard, id)
	ui.voice_command(_name(id), id, "", "")

## Removes the panel. "okay" can accept the first guess until the next answer.
func close() -> void:
	if _visible():
		ui.table.visible = false
	_open = 0.0

func update(dt: float) -> void:
	if _open > 0.0:
		_open -= dt
		if _open <= 0.0:
			close()
			ids = []
