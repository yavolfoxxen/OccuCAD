# SPDX-License-Identifier: LGPL-2.1-or-later
## Tests the rules of the voice training and its panel. It gives the words as text to the functions.
## It uses no speech, and it does not simulate the headset, the hands or the controllers.
## Run: godot --headless --path app -s res://tests/voice_training_test.gd
extends SceneTree

const Training := preload("res://vr/voice_training.gd")
const FILE := "user://voice_training_test.cfg"

## The functions of the voice module that the interface calls
class Voice extends Node:
	signal result(mode: String, text: String, value: Variant)
	signal partial(text: String)
	signal failed(reason: String)
	var heard := ""
	var near := {}
	var list := {}
	func is_available() -> bool:
		return true
	func set_commands(l: Dictionary) -> void:
		list = l
	## The module refused these words.
	func refuse(words: String) -> void:
		heard = words
		failed.emit("\"%s\" is not clear. Say it again." % words)
	func accept(words: String) -> void:
		heard = words
		result.emit("command", words, {"id": list[words], "name": "", "expr": "", "expr2": "", "expr3": ""})

var count := 0
var fails := 0


func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: ", what)


func _initialize() -> void:
	run.call_deferred()


func run() -> void:
	var cad := ClassDB.instantiate("VrCad") as Node
	root.add_child(cad)
	var voice := Voice.new()
	root.add_child(voice)
	var v: Node = load("res://vr/vr_root.tscn").instantiate()
	v.simulated = true   # Do not read the controllers.
	root.add_child(v)
	v.set_process(false)
	v.setup(cad, voice)
	var t: Training = v.spoken.training
	t.file = FILE
	_sets()
	_rules(t)
	_panel(v, t, voice)
	_guess(v, t, voice)
	t.clear()
	print("voice_training_test: %d checks, %d failures" % [count, fails])
	quit(1 if fails > 0 else 0)


## Each word of a set is a command of its mode, and the panel can tell what it does.
func _sets() -> void:
	for s: String in Training.SETS:
		var l := Training._phrases_of(s)
		for w: String in Training.SETS[s]:
			check(l.has(w), "%s: \"%s\" is a command" % [s, w])
			check(Training.about(l.get(w, "")) != "", "%s: a text for \"%s\" (%s)" % [s, w, l.get(w, "")])


func _rules(t: Training) -> void:
	check(Training.difference("delight", "delete") == 4 and Training.difference("", "ab") == 2 and Training.difference("cut", "cat") == 1, "the difference of two words: %d" % Training.difference("delight", "delete"))
	check(t.refusal("delight", "delete") == "", "\"delight\" can be \"delete\": " + t.refusal("delight", "delete"))
	for bad: Array in [["line", "delete"], ["lines", "delete"], ["ten", "line"], ["two fifty", "line"], ["to", "line"], ["a", "arc"], ["undo", "redo"], ["cancel", "chamfer"]]:
		check(t.refusal(bad[0], bad[1]) != "", "\"%s\" must not be \"%s\"" % bad)
	# A command that removes something needs the same text two times.
	check(t.repeated(["delight"], "delete").is_empty() and t.repeated(["delight", "delayed"], "delete").is_empty(), "one time is not sufficient")
	check(t.repeated(["delight", "the lead", "delight"], "delete") == ["delight"], "two times")
	check(t.repeated(["fill it", "fillit"], "fillet").size() == 2 and t.repeated(["fill it", "banana"], "fillet").is_empty(), "almost the same text is sufficient for other tools")
	t.words = {"delight": "delete", "see": "line"}
	var l := t.add_to({"delete": "delete", "see": "other"})
	check(l == {"delete": "delete", "see": "other", "delight": "delete"}, "a phrase of the app has priority: %s" % [l])
	check(t.shown("delight") == "delete" and t.shown("see ten") == "line ten" and t.shown("seed") == "seed", "the text for the user")
	check(t.refusal("delights", "line") != "", "almost a learned word of a different tool")
	t._save()
	t.words = {}
	t.read()
	check(t.words == {"delight": "delete", "see": "line"}, "the file: %s" % [t.words])
	t.clear()
	check(t.words.is_empty() and not FileAccess.file_exists(FILE), "after the removal, there is no file")


func _panel(v: Node, t: Training, voice: Voice) -> void:
	check(voice.list.has("voice training") and voice.list.has("delete sculpture"), "the first list of words")
	v.voice_command("voice training", "train_voice", "", "")
	check(v.table.visible and v.table.title == "Voice training" and not t.on(), "the first panel")
	t.begin("First words")
	check(t.on() and v.table.title == "Voice training: 1 of %d" % Training.SETS["First words"].size(), "the first word: " + v.table.title)
	var before: int = v.state["features"].size()
	voice.refuse("delight")
	check(t.words.is_empty() and t._step == 0, "one time: the app does not learn")
	voice.refuse("delight")
	check(t.words == {"delight": "delete"} and t._step == 1, "two times: the app learns, and the next word comes: %s" % [t.words])
	voice.accept("undo")
	check(t._step == 2 and t._good == 1 and v.state["features"].size() == before, "a correct word does not start the tool")
	for w: String in ["line", "line", "line"]:   # The model hears a different tool.
		voice.accept(w)
	check(t._step == 3 and t.words.size() == 1, "a word of a different tool: the app does not learn it")
	voice.failed.emit("No speech was heard.") if voice.heard == "" else voice.refuse("")
	check(t._step == 3, "without speech, the word stays")
	while t.on():
		t._next()
	check(v.table.visible and voice.list.get("delight") == "delete", "after the training, the learned word is in the list")
	t._close()
	var shown := voice.list
	check(shown.get("delete") == "delete" and not t.on(), "the training is complete")
	# The user closes the panel during the training.
	t.begin("Sculpture")
	v.table.visible = false
	check(not t.on() and voice.list.get("fillet") == "fillet", "the closed panel stops the training, and the list of the part is back")
	t._show_words()
	t._forget("delight")
	check(t.words.is_empty() and not voice.list.has("delight"), "one learned word is removed")
	t.difficult = {}
	v.action("fit_view")
	check(t.difficult.is_empty(), "without a refused sound, no word has a problem")
	voice.refuse("xylophone")
	v.action("fillet")
	v.action("chamfer")
	check(t.difficult == {"fillet": 1}, "the first tool after a refused sound has a problem: %s" % [t.difficult])
	t.read()
	check(t.difficult == {"fillet": 1}, "the file keeps the words with problems")
	t.begin_problems()
	check(t.on() and t._list == ["fillet"], "the training with only this word")
	voice.accept("fillet")
	check(not t.on() and t.difficult.is_empty(), "the word has no problem now")
	t._show_tools()
	check(v.table.rows.size() > 15, "the list of all tools: %d" % v.table.rows.size())
	t._close()
	for i in 3:
		voice.refuse("banana")
	check(v._toast.contains("voice training"), "after three refused sounds, the app tells about the training")


## "Did you mean...?" for words that the app refused
func _guess(v: Node, t: Training, voice: Voice) -> void:
	var g: Object = v.spoken.guess
	t.clear()
	v.part.cancel()
	var list: Dictionary = v.spoken._guesses()
	for c: Array in [["round off the edge", "fillet"], ["combine these two solids", "join"], ["spin the sketch around an axis", "revolve"], ["ex trude", "pad"], ["i need a screw", "bolt"]]:
		check(c[1] in g.find(c[0], list), "\"%s\" gives %s: %s" % [c[0], c[1], g.find(c[0], list)])
	check(g.find("banana", list).is_empty(), "no guess for a word without a meaning")
	# The similarity from the voice library decides, if it knows most of the tools.
	var near := {}
	for p: String in list:
		near[list[p]] = 0.1
	check(g.find("qqq", list, near).is_empty(), "no guess if no tool has a near meaning")
	near.merge({"lid": 0.9, "box": 0.8, "shell": 0.7, "pad": 0.65, "clay_mask": 0.95}, true)
	check(g.find("close the top", list, near) == ["lid", "box", "shell"], "the nearest meanings in sequence, only the tools of this mode: %s" % [g.find("close the top", list, near)])
	check(g.find("chamfor", list, near)[0] in ["chamfer", "lid"] and "chamfer" in g.find("chamfor", list, near), "almost the same letters also count: %s" % [g.find("chamfor", list, near)])
	check("fillet" in g.find("round off the edge", list, {"lid": 0.9}), "a model that knows only few tools is not used")
	var tool: String = v.part.tool
	voice.refuse("round off the edge")
	check(v.table.visible and v.table.title == g.TITLE and g.ids[0] == "fillet", "the panel with the guesses: %s" % [g.ids])
	check(v.part.tool == tool, "a guess does not start a tool")
	g.close()   # The pull of the voice trigger does this.
	check(not v.table.visible, "the guess goes away")
	voice.accept("sphere")
	check(g.ids.is_empty() and v.part.tool == "sphere", "a new phrase replaces the guess")
	v.part.cancel()
	# "okay" after the pull of the trigger accepts the first guess.
	for i in 2:
		voice.refuse("round off the edge")
		g.close()
		voice.accept("okay")
		check(v.part.tool == "fillet" and g.ids.is_empty(), "\"okay\" accepts the guess: " + v.part.tool)
		v.part.cancel()
	check(t.words == {"round off the edge": "fillet"}, "after two times, the app knows these words: %s" % [t.words])
	voice.refuse("combine these two solids")
	g.update(g.TIME + 1.0)
	check(not v.table.visible and g.ids.is_empty(), "the panel closes after its time")
	v._show_table("history")
	voice.refuse("combine these two solids")
	check(v._table_kind == "history" and v._toast.contains("Did you mean \"Join\""), "an open table stays: " + v._toast)
	v.table.visible = false
