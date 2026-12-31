extends SceneTree
# Checks the inch helpers of the VR interface. Run: godot --headless --path app -s res://vr/test/run_units_test.gd

const U := preload("../util.gd")
var fails := 0
var count := 0

func check(ok: bool, what: String) -> void:
	count += 1
	if not ok:
		fails += 1
		print("FAIL: ", what)

func _initialize() -> void:
	U.inches = false
	check(U.length(25.4, 2) == "25.4 mm", "millimetres stay millimetres")
	check(U.pad_value("20", "mm") == "20", "the pad shows millimetres")
	check(U.pad_input("2", "mm") == "2", "a typed number stays millimetres")
	check(U.size_text("20") == "20", "a stored size stays millimetres")
	U.inches = true
	check(U.length(25.4, 2) == "1 in", "25.4 mm is 1 in")
	check(U.length(10, 2) == "0.3937 in", "10 mm in inches")
	check(U.pad_value("25.4", "mm") == "1", "the pad shows a length in inches")
	check(U.pad_value("width/2", "mm") == "width/2", "the pad keeps an expression")
	check(U.pad_value("30", "\u00b0") == "30", "the pad keeps an angle")
	check(U.pad_value("4", "") == "4", "the pad keeps a count")
	check(U.pad_input("2", "mm") == "2 in", "a typed number is in inches")
	check(U.pad_input("-2.5", "mm") == "-2.5 in", "a negative number is in inches")
	check(U.pad_input("1/2", "mm") == "(1/2) * 1 in", "a calculation without a name is in inches")
	check(U.pad_input("2 mm", "mm") == "2 mm", "a typed unit stays")
	check(U.pad_input("1 in", "mm") == "1 in", "typed inches stay")
	check(U.pad_input("width/2", "mm") == "width/2", "an expression with a variable stays in millimetres")
	check(U.pad_input("30", "\u00b0") == "30", "an angle stays in degrees")
	check(U.pad_input("4", "") == "4", "a count stays a count")
	check(U.size_text("25.4") == "1 in", "a stored number is shown in inches")
	check(U.size_text("width/2") == "width/2", "a stored expression stays")
	check(U.size_text("2 in") == "2 in", "a stored inch expression stays")
	var st := {
		"variables": [
			{"name": "width", "expr": "20", "value": 20.0},
			{"name": "turn", "expr": "30", "value": 30.0},
			{"name": "copies", "expr": "4", "value": 4.0},
			{"name": "half", "expr": "width / 2", "value": 10.0},
			{"name": "unused", "expr": "12", "value": 12.0},
			{"name": "both", "expr": "5", "value": 5.0},
			{"name": "gap", "expr": "1 in", "value": 25.4},
			{"name": "spin", "expr": "sin(45)", "value": 0.7},
			{"name": "sweep", "expr": "90 deg", "value": 90.0},
		],
		"features": [
			{"type": "pad", "length": "half"},
			{"type": "revolve", "angle": "turn"},
			{"type": "polar", "count": "copies", "angle": "360"},
			{"type": "linear", "count": "both", "step": "10"},
			{"type": "box", "x": "both", "y": "10", "z": "10"},
		],
		"sketches": {"2": {"constraints": [{"type": "distance", "expr": "width"}, {"type": "angle", "expr": "spin"}]}},
	}
	var lengths: Array = U.length_variables(st)
	check("width" in lengths, "a variable in a length dimension is a length")
	check("half" in lengths, "a variable in a pad length is a length, and so is the variable it uses")
	check("gap" in lengths, "a variable with an inch unit is a length")
	check(not "turn" in lengths, "a variable in a revolve angle is not a length")
	check(not "copies" in lengths, "a variable in a count is not a length")
	check(not "unused" in lengths, "a variable with no use is not shown in inches")
	check(not "both" in lengths, "a variable used as a length and as a count is not shown in inches")
	check(not "spin" in lengths, "a variable in an angle dimension is not a length")
	check(not "sweep" in lengths, "a variable with degrees is not a length")
	check(U.names_in("width/2 + 3 mm + sqrt(gap)") == ["width", "gap"], "names in an expression, without units and functions")
	print("%d checks, %d failed" % [count, fails])
	quit(1 if fails else 0)
