# SPDX-License-Identifier: LGPL-2.1-or-later
# The lists and the texts of the tools for solids: the steps, the instructions, the questions for sizes and the names of the options.
# part_editor.gd extends this file. Other files read a list as PartEditor.STEPS.
extends RefCounted

## Steps of each command. A step with "?" at the end takes many elements.
const STEPS := {
	"pad": ["sketch", "pull"], "pocket": ["sketch", "pull"], "hole": ["points", "diameter", "pull"], "same_hole": ["points"], "screw_post": ["points", "height"], "screws": ["points"],
	"revolve": ["sketch", "line", "angle"], "groove": ["sketch", "line", "angle"],
	"sweep": ["sketch", "path"], "sweep_cut": ["sketch", "path"], "loft": ["sketches?"], "edit_sections": ["sketches?"], "edit_path": ["path"],
	"box": ["at", "x", "y", "z"], "cylinder": ["at", "radius", "height"], "sphere": ["at", "radius"],
	"cone": ["at", "radius", "radius2", "height"], "torus": ["at", "radius", "radius2"], "gear": ["at", "module", "teeth", "height"],
	"bolt": ["at", "diameter", "length", "clearance"],
	"grid_box": ["at", "columns", "rows", "units"],
	"far_sketch": ["plane", "offset"],
	"angle_sketch": ["plane", "hinge", "tilt"], "model_plane": ["guide"], "points_sketch": ["corner1", "corner2", "corner3"],
	"fillet": ["edge?", "radius"], "chamfer": ["edge?", "radius"], "shell": ["face?", "thickness"],
	"draft": ["face?", "neutral", "angle"], "thread": ["face?", "pitch"], "remove_faces": ["face?"], "move_faces": ["face?"], "helix": ["sketch", "line", "pitch", "turns"],
	"join": ["body", "body2"], "subtract": ["body", "body2", "clearance"], "common": ["body", "body2"],
	"mirror3d": ["plane"], "polar3d": ["axis", "count", "angle"], "linear3d": ["axis", "count", "step"], "path3d": ["path", "count"], "points3d": ["places", "base"],
	"move_solid": ["from", "to"], "place": ["own", "other", "place?"], "split": ["body", "knife"], "lid": ["rim"], "pins": ["pin"], "scale": ["body", "factor"], "edit_corner": ["corner"], "copy_solid": ["from", "to"], "new_sketch": ["plane"],
	"change_plane": ["sketch_any", "plane"], "copy_sketch": ["sketch_any", "plane"], "wall": ["sketch_any", "thin", "pull"], "rib": ["sketch_any", "thickness"],
	"pipe": ["way", "diameter", "bend", "wall"], "edit_points": ["way"], "leave_out": ["copies"],
	"wrap": ["sketch", "wrapped", "height"],
	"printed_hinge": ["hinge_edge"],
	"fill_pattern": ["filled", "size", "wall", "border", "fill"],
	"datum_plane": ["refs?"], "datum_axis": ["refs?"], "datum_point": ["refs?"], "edit_refs": ["refs?"],
	"edit_edges": ["edge?"], "edit_faces": ["face?"], "edit_body": ["body"], "edit_plane": ["plane"], "edit_axis": ["axis"],
	"areas": ["area?"],
	"measure_part": ["ends"],
}
## The names of the tools that only a table starts
const TITLES := {"edit_corner": "Select corner", "edit_plane": "Select plane", "edit_axis": "Select axis"}
## These tools can put one point, a point at each corner or points on a circle on a flat face.
const HOLES := ["hole", "same_hole", "screw_post", "screws"]
## These tools can use only some of the areas between the lines of a sketch.
const AREA_TOOLS := ["pad", "pocket", "revolve", "groove", "sweep", "sweep_cut", "helix", "fill_pattern", "wrap"]
## These tools can also use a plane on a round face, across a line, or in the middle of two faces.
const SKETCH_PLANES := ["new_sketch", "change_plane", "copy_sketch"]
const PLANE_KEYS := ["plane", "body", "face", "face2", "body2", "at", "angle", "across", "across_sketch", "end", "datum"]
const COPIES := ["mirror3d", "polar3d", "linear3d", "path3d", "points3d"]
## The user changes the edges or the faces of these features. The model then shows the solid before the feature.
const EDITS := {"fillet": "edit_edges", "chamfer": "edit_edges", "shell": "edit_faces", "draft": "edit_faces", "thread": "edit_faces", "remove_faces": "edit_faces", "move_faces": "edit_faces", "fill": "edit_faces", "wrap": "edit_faces", "hinge": "edit_edges", "loft": "edit_sections",
	"datum": "edit_refs", "sweep": "edit_path", "path_pattern": "edit_path", "pipe": "edit_points"}
const HOW := {
	"sketch_any": "Select a sketch.", "sketch": "Select a closed sketch.", "sketches?": "Select two sketches or more, in sequence. The first or the last one can have only one point. Then push A.", "path": "Select the sketch of the path, edges of a solid, or a pipe.",
	"filled": "Point to a flat or round face, or select a closed sketch. The pattern fills it.",
	"wrapped": "Select a cylinder, a round hole or a cone. The sketch goes around it.",
	"hinge_edge": "Select the edge where two solids touch, for example between a box and its lid.",
	"fill": "Pull the trigger to accept. Push the thumbstick in to type a depth.",
	"way": "Pull the trigger at each point. Pull a point to move it. Hold A for a straight direction.",
	"points": "Point to a flat face, or select a sketch with points or circles. Each one becomes a hole.",
	"copies": "Point to a copy and pull the trigger to leave it out. Do this again to bring it back. Push A to end.",
	"places": "Select a sketch with points or circles. Each one gets a copy.",
	"base": "Select the point of the first shape. For the pink point, push A.",
	"pull": "Pull to the length. Pull the trigger to accept. Push the thumbstick in to type a value.",
	"line": "Select the axis: a line of the sketch, or the red or green axis.",
	"at": "Set the position.", "edge?": "Select edges, or a face for all its edges. Then push A.", "face?": "Select the faces. Then push A.",
	"area?": "Point to a shape of the sketch and pull the trigger. Pull again to remove it. Then push A.",
	"body": "Select the first solid.", "body2": "Select the second solid.",
	"plane": "Select a plane or a flat face.", "guide": "Select a line or an edge for a plane across it. Or select a round face, or the first of two flat faces.",
	"face2": "Select the second flat face. The plane is in the middle.", "axis": "Select the X, Y or Z axis, a straight or round edge, or a round face.",
	"from": "Select a point of the solid to move, for example a corner.", "to": "Select the new position of this point. To type the distances, push A.",
	"knife": "Select a plane, a flat face, or a line of a sketch. It divides the solid.",
	"rim": "Select the flat face around the opening of a box, or the top of a closed solid.",
	"pin": "Point to the cut face. The trigger sets a pin, or removes the pin at this place. Push A to complete.",
	"own": "Select a face, a hole or a round edge of the solid that moves.", "other": "Select the face or the hole of the other solid.",
	"place?": "Push A to accept. Thumbstick up or down: turn it over. Left or right: turn it by 90 degrees. Push the thumbstick in to type a distance. For a second hole, select the two holes.",
	"corner": "Select the corner that does not move.",
	"hinge": "Select the line that the new plane turns about: an axis or a straight edge.",
	"neutral": "Select the flat face that keeps its size. For the bottom of the solid, push A.",
	"corner1": "Select a corner of the solid. It becomes the origin.", "corner2": "Select the second corner. It gives the X direction.", "corner3": "Select the third corner.",
}
## The instruction for the faces is different for these tools.
const FACES := {"shell": "Select the faces to open. Then push A.", "draft": "Select the faces to tilt. Then push A.",
	"thread": "Select a cylinder or a round hole. Then push A.", "remove_faces": "Select one face of each hole, letter or thread, or all faces of a round edge. Then push A.",
	"move_faces": "Select flat faces, or round faces for a new radius. Then push A."}
const CHAMFERS := ["One size", "Two sizes", "Size and angle"]
const FILLETS := ["One radius", "Two radii"]
## Coarse ISO threads: outer diameter and pitch in mm.
const THREADS := [[2.0, 0.4], [2.5, 0.45], [3.0, 0.5], [4.0, 0.7], [5.0, 0.8], [6.0, 1.0], [8.0, 1.25], [10.0, 1.5], [12.0, 1.75], [14.0, 2.0], [16.0, 2.0],
	[18.0, 2.5], [20.0, 2.5], [22.0, 2.5], [24.0, 3.0], [27.0, 3.0], [30.0, 3.5]]
const ASK := {
	"module": ["Module: size of the teeth", "1", "mm"], "teeth": ["Number of teeth", "20", ""],
	"factor": ["Scale factor. 1.5 is 150 %", "2", ""],
	"angle": ["Angle", "360", "\u00b0"], "x": ["Size X", "20", "mm"], "y": ["Size Y", "20", "mm"], "z": ["Size Z", "20", "mm"],
	"radius2": ["Radius at the top", "5", "mm"], "offset": ["Distance from the plane", "20", "mm"], "tilt": ["Angle of the plane", "45", "\u00b0"],
	"thin": ["Thickness of the wall", "2", "mm"], "diameter": ["Diameter of the hole", "5", "mm"], "radius": ["Radius", "", "mm"], "height": ["Height", "20", "mm"], "thickness": ["Wall thickness", "2", "mm"],
	"clearance": ["Gap around the second solid. 0 = no gap", "0", "mm"],
	"count": ["Number of copies, with the first", "4", ""], "step": ["Distance between copies", "20", "mm"],
	"bend": ["Radius of the corners. 0: sharp corners", "", "mm"], "wall": ["Wall. 0 makes a pipe without a hole", "0", "mm"],
	"size": ["Size of one shape", "8", "mm"], "border": ["Border without shapes", "3", "mm"],
	"pitch": ["Pitch: distance between two turns", "5", "mm"], "turns": ["Number of turns", "5", ""],
}
const NOT_CLOSED := "This sketch has no closed shape, or its lines cross. Select a closed sketch."
const SIDES := ["One side", "Two sides", "Through all", "Two lengths", "Up to the next face"]
const THROUGH := 2
const TWO_LENGTHS := 3       # The user pulls the two directions, one after the other.
const TO_NEXT := 4           # The core finds the face that closes the shape.
const OPS := ["new", "add", "cut"]
const LINK_NAME := {"new": "Independent copy", "follow": "The copy follows the first sketch"}   # For "Copy sketch"
const WAYS := {"": "Closed on all sides", "z": "Open up", "-z": "Open down", "x": "Open to the X side", "-x": "Open away from X", "y": "Open to the Y side", "-y": "Open away from Y"}   # For "Subtract"
const COPY_NAME := {"add": "Join", "new": "New solid"}   # The copies of a mirror or a pattern.
const OP_NAME := {"new": "New solid", "add": "Add", "cut": "Cut"}
## The user selects add, cut or new solid for these tools.
const LIDS := {"edge": "With an edge", "snap": "With a snap", "screws": "With screws", "clips": "With clips"}
const KEEP := {"both": "Keep the two sides", "front": "Keep the front", "back": "Keep the back"}
const TURNS := {"path": "Turns with the path", "fixed": "Keeps its direction", "upright": "Stays upright"}   # The shape of a sweep
const LOFTS := ["Straight", "Smooth", "Straight, closed", "Smooth, closed"]   # "Closed" connects the last sketch to the first one.
const WALL_SIDES := {"both": "Thickness on the two sides", "one": "Thickness on one side", "other": "Thickness on the other side"}
const SHAPES := ["pad", "wall", "revolve", "sweep", "pipe", "loft", "helix", "box", "cylinder", "sphere", "cone", "torus", "gear", "bolt"]
const HEADS := ["Plain", "Counterbore", "Countersink", "Nut at the end"]
const NUT := 3               # Only for a screw.
const SCREW_HEADS := ["none", "counterbore", "countersink"]   # The same types in the core.
const PLANES := {"XY": Vector3.BACK, "XZ": Vector3.UP, "YZ": Vector3.RIGHT}
const SPOT := 0              # Id of the temporary sketch for a hole on a face.
const DEEP_ANGLE := 0.035    # The pointer can move this angle (2 degrees) before it releases an element behind others.
## The axes of each base plane in the core: X and Y of the sketch.
const PLANE_AXES := {"XY": {"X": "X", "Y": "Y"}, "XZ": {"X": "X", "Z": "Y"}, "YZ": {"Y": "X", "Z": "Y"}}
const AXES := {"X": Vector3.RIGHT, "Y": Vector3.UP, "Z": Vector3.BACK}
const SOLID_COLOR := Color("9fb4c8")
const EDGE_COLOR := Color("16202c")
## The user selects one of these colors for a solid. The first one is the normal color.
const COLORS := {"Grey": SOLID_COLOR, "White": Color("e8e8e4"), "Black": Color("3c4046"), "Red": Color("d9534f"), "Orange": Color("e8923a"),
	"Yellow": Color("e6cf4a"), "Green": Color("5cb06a"), "Blue": Color("4a8fdc"), "Violet": Color("9a72d0")}
const AXIS_COL := {"X": Color("f25a5a"), "Y": Color("66d966"), "Z": Color("5a8cff")}
