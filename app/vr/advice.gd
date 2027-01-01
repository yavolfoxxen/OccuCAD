# SPDX-License-Identifier: LGPL-2.1-or-later
# Tells the user what to do after an error of the core. The core tells only what is wrong.
# scripts/check_docs.py examines that each text on the left is in the source of the core.
extends RefCounted

## The app adds this sentence to the error.
const NEXT := {   # One entry on each line. This prevents git conflicts.
	"The sketch has an open end": "Edit the sketch and select \"Connect ends\", or draw the missing line.",
	"The sketch has no closed shape": "Edit the sketch and close the shape, or use \"Thin wall\" for open lines.",
	"The sketch has no curves": "Edit the sketch and draw a shape.",
	"The sketch has no lines": "Edit the sketch and draw a line.",
	"The sketch has no lines to export": "Guide lines do not count. Draw a line first.",
	"The sketch has no points for the holes": "Edit the sketch and set a point for each hole.",
	"The sketch curves cross each other": "Edit the sketch and remove the extra parts with \"Trim\".",
	"The sketch curves cross each other or have no area between them": "Edit the sketch and remove the extra parts with \"Trim\".",
	"The sketch curves are not correct": "Edit the sketch. Look for very short lines and for lines that are there two times.",
	"The sketch has too many shapes that overlap": "Use fewer shapes, or trim them.",
	"The sketch must have closed shapes or one connected line": "Edit the sketch and connect the ends.",
	"The picture is too large": "Make it smaller in the program that made it.",
	"The sketch has no picture": "Select \"Picture\" first.",
	"The drawing has too many parts": "Make it simpler in the program that made it.",
	"The drawing is too small": "Make it larger in the program that made it.",
	"The drawing is too large": "Make it smaller in the program that made it.",
	"The sketch is too large": "Edit the sketch and decrease its size.",
	"The path must be one connected line": "Edit the sketch of the path and select \"Connect ends\".",
	"The path must be one line without branches": "Pull the trigger on an edge again to remove it.",
	"This edge cannot be a path": "Select a different edge.",
	"The body of the path does not exist": "Push \"Change path\" in the table and select a new path.",
	"A closed path cannot have a different size at its end": "Remove \"Scale at the end\" in the table.",
	"On a closed path, the shape must turn with the path": "Set \"The shape\" to \"Turns with the path\" in the table.",
	"Only a shape that turns with the path can have a twist": "Remove the twist in the table.",
	"The path has no direction at one point": "Edit the sketch of the path and remove very short lines.",
	"The path is too short for this count and step": "Decrease the count or the distance.",
	"The line must not have branches or cross itself": "Edit the sketch and use \"Trim\".",
	"The line has no direction at its end": "Edit the sketch and make the last line longer.",
	"A rib needs a line with two free ends": "Edit the sketch and draw one open line.",
	"A rib needs one line without branches": "Edit the sketch and use \"Trim\".",
	"A rib needs a solid": "Make a solid first.",
	"The rib does not stop at the solid in this direction": "Change \"Opposite direction\" in the table, or make the line longer.",
	"The shape must be on one side of the axis": "Move the shape, or select a different axis.",
	"The sketch must be on one side of the axis": "Move the shape, or select a different axis.",
	"The shape does not touch a solid": "Move the sketch or change the length. For a separate solid, change \"Operation\" in the table.",
	"The bodies do not touch": "Move one of them until they touch.",
	"The hole does not touch the solid": "Move the point onto the solid, or change \"Opposite direction\" in the table.",
	"The cut removes the full body": "Make the shape smaller, or change the depth.",
	"The helix does not work with this shape": "Use a smaller shape or a larger pitch.",
	". All sketches of a loft must have the same number": "Edit one of them, or use \"Select shapes\".",
	". The number must be the same": "Edit one of the sketches.",
	"A loft needs two sketches or more": "Make one more sketch, for example with \"Sketch at distance\".",
	"A closed loft needs three sketches or more": "Add a sketch, or make the loft open.",
	"The loft does not work with these sketches": "Use a similar number of lines and arcs in each sketch.",
	"The edge does not exist": "The solid changed. Select the edge again.",
	"The face does not exist": "The solid changed. Select the face again.",
	"The face of the sketch is lost": "Select the sketch, then \"Change plane\".",
	"The face of the sketch is not flat": "Select the sketch, then \"Change plane\".",
	"The edge of the sketch plane is lost": "Select the sketch, then \"Change plane\".",
	"The line of the sketch plane is lost": "Select the sketch, then \"Change plane\".",
	"The direction of the sketch plane is lost": "Select the sketch, then \"Change plane\".",
	"A corner of the sketch plane is lost": "Select the sketch, then \"Change plane\".",
	"The second face of the middle plane is lost": "Select the sketch, then \"Change plane\".",
	"The face of the mirror is lost": "Delete the mirror and make it again with a different plane.",
	"The face of the split is lost": "Delete the split and make it again with a different plane.",
	"The corner of the scale is lost": "Open its table and select a different point that stays.",
	"The point of the first shape is lost": "Open the table of the pattern and select a different point.",
	"A projected edge is lost": "Edit the sketch, delete this edge and copy a new one.",
	"A copied corner is lost": "Edit the sketch, delete this point and copy a new one.",
	"The face at the end was not found": "Open the table of the feature and type a length, or pull to a different face.",
	"The face must be in front of the sketch, not at its side": "Select a face that the shape moves to.",
	"The sketch is on the selected face": "Select a different face.",
	"The distance from the face is too large": "Decrease the distance.",
	"The sketch plane does not cut the solid": "Select a plane that goes through the solid.",
	"The tube is too thick": "The second radius must be smaller than the first one.",
	"The two radii must be different": "For equal radii, use \"Cylinder\".",
	"The app cannot pull this face": "Change the size in its table, or use \"Move faces\".",
	"The app does not know which feature made this face": "Use \"Move faces\" to change it.",
	"No size controls this face": "Use \"Move faces\" to change it.",
	"The app cannot measure these items": "Select flat faces, straight edges or round faces.",
	"The app cannot measure this item": "Select a flat face, a straight edge or a round face.",
	"This constraint cannot use the selected geometry": "Select different elements. The hint of the tool tells which ones.",
	"The sketch already has this constraint": "It is not necessary to add it again.",
	"Trim cannot use this curve": "Delete the curve, or draw it again.",
	"There is no closed area at this point": "Point to the inside of a closed shape.",
	"Unknown unit: ": "Use mm, cm, m, in or ft.",
	"Division by zero": "Change the value or the variable below the line.",
	"The result is not a number": "Change the calculation.",
	"The value is too large": "Type a smaller value.",
	"This name is in use": "Type a different name.",
	"The name is too long": "Type a shorter name.",
	"The file is damaged": "Copy the file again, or open a different file.",
	"The file is not correct": "Export it again from the other program.",
	"The file is too large": "Make it smaller on a PC first.",
	"The file is from a newer version of the app": "Install the newest version of OccuCAD.",
	"The file has no solid": "Export it again as a solid, for example as STEP.",
	"The file has no triangles": "Export it again as a mesh.",
	"The mesh has too many triangles": "Decrease their number on a PC first.",
	"The mesh is not a solid": "Repair it with the mesh tools.",
	"The app cannot make a solid from this mesh": "Repair it with the mesh tools.",
	"The app cannot write the file": "Look if the headset has free memory.",
	"The app cannot read the file": "Copy the file again.",
	"This file has only points, and no triangles": "Open it as a scan in the Files panel.",
	"The text is too small": "Use a larger height.",
	"The drawing has more than 500 lines": "For an SVG file, use \"One shape\". Other drawings: remove parts that you do not need, in the program that made the file.",
	"The feature data is not correct": "Open its table and examine the sizes, or use Undo.",
	"Fillet did not work. Use a smaller radius": "You can also select fewer edges.",
	"Chamfer did not work. Use a smaller distance": "You can also select fewer edges.",
	"This feature needs too much time. Use a simpler shape": "You can also use Undo.",
	"This feature needs too much memory. Use a simpler shape": "You can also use Undo.",
}

## The app shows this text and not the error.
const INSTEAD := {
	"The body does not exist": "This solid is not there now. Select a different solid.",
	"There is no body to cut": "There is no solid to cut. Make a solid first, for example with \"Pad\".",
	"There is no body to export": "There is no solid to export. Make a solid first.",
	"Select two different bodies": "Select two different solids.",
	"Boolean did not work": "The app cannot join or cut these shapes. Change a size or a position by a small quantity, for example 0.01 mm, or use Undo.",
	"The feature did not work": "The app cannot make this shape. Change its sizes, or use Undo.",
	"The command did not work": "This operation is not possible here. Use different sizes or select a different item.",
}

## The error with the next step. Other texts do not change.
static func of(error: String) -> String:
	var k := error.trim_suffix(".")
	if INSTEAD.has(k):
		return INSTEAD[k]
	if NEXT.has(k):
		return "%s. %s" % [k, NEXT[k]]
	for s: String in NEXT:   # The core adds a name after a colon, or before the last sentence.
		if (s.ends_with(": ") and k.begins_with(s)) or (s.begins_with(". ") and k.ends_with(s)):
			return "%s. %s" % [k, NEXT[s]]
	if k.ends_with(" did not work"):
		return "%s. Change a size or a position by a small quantity, or use Undo." % k
	return error
