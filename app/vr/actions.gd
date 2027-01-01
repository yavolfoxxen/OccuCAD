# SPDX-License-Identifier: LGPL-2.1-or-later
# All commands of the interface: name, icon and short help. All text obeys ASD-STE100.
extends RefCounted

## Icon parts on a field of 0 to 8, with y down: ["l", x,y, x,y, ...] line, ["c", x,y,r] circle,
## ["a", x,y,r, start degrees, end degrees] arc, ["d", x,y] point.
const ScanEditor := preload("res://cloud/scan_editor.gd")
const Hints := preload("hints.gd")
const SculptEditor := preload("res://sculpt/sculpt_editor.gd")
const MeshEditor := preload("res://mesh/mesh_editor.gd")
const LIST := {
	# Sketch: draw
	"line": {"label": "Line", "icon": [["l", 1,7, 7,1], ["d", 1,7], ["d", 7,1]]},
	"arc3": {"label": "3-point arc", "icon": [["a", 4,6,3.4, 180,360], ["d", 0.6,6], ["d", 4,2.6], ["d", 7.4,6]]},
	"arc_center": {"label": "Centre arc", "icon": [["a", 4,6,3.4, 180,360], ["d", 4,6], ["d", 0.6,6]]},
	"circle": {"label": "Centre circle", "icon": [["c", 4,4,3.3], ["d", 4,4]]},
	"circle3": {"label": "3-point circle", "icon": [["c", 4,4,3.3], ["d", 1.2,2.3], ["d", 6.8,2.3], ["d", 4,7.3]]},
	"ellipse": {"label": "Ellipse", "icon": [["l", 0.6,4, 1,3, 2.2,2.1, 4,1.8, 5.8,2.1, 7,3, 7.4,4, 7,5, 5.8,5.9, 4,6.2, 2.2,5.9, 1,5, 0.6,4], ["d", 4,4], ["d", 7.4,4]]},
	"rect": {"label": "Corner box", "icon": [["l", 1,1.5, 7,1.5, 7,6.5, 1,6.5, 1,1.5], ["d", 1,6.5], ["d", 7,1.5]]},
	"rect_center": {"label": "Centre box", "icon": [["l", 1,1.5, 7,1.5, 7,6.5, 1,6.5, 1,1.5], ["d", 4,4]]},
	"polygon": {"label": "Polygon", "icon": [["l", 4,0.7, 7,2.4, 7,5.7, 4,7.3, 1,5.7, 1,2.4, 4,0.7]]},
	"slot": {"label": "Slot", "icon": [["l", 2.5,2, 5.5,2], ["l", 2.5,6, 5.5,6], ["a", 2.5,4,2, 90,270], ["a", 5.5,4,2, -90,90]]},
	"rect3": {"label": "Box at an angle", "icon": [["l", 0.8,4.6, 4.6,0.8, 7.2,3.4, 3.4,7.2, 0.8,4.6], ["d", 0.8,4.6], ["d", 4.6,0.8]]},
	"arc_slot": {"label": "Curved slot", "icon": [["a", 4,7,6, 200,340], ["a", 4,7,2.8, 200,340], ["a", -0.13,5.5,1.6, 20,200], ["a", 8.13,5.5,1.6, -20,160]]},
	"spline_points": {"label": "Spline points", "icon": [["l", 0.8,6, 1.5,3.6, 2.6,2.6, 3.7,3.6, 4.5,5, 5.6,5.6, 6.7,4.2, 7.2,1.8], ["c", 2.6,2.6,0.9], ["l", 5.6,4.4, 5.6,6.8], ["l", 4.4,5.6, 6.8,5.6]]},
	"spline": {"label": "Spline", "icon": [["l", 0.8,6, 1.5,3.6, 2.6,2.6, 3.7,3.6, 4.5,5, 5.6,5.6, 6.7,4.2, 7.2,1.8], ["d", 0.8,6], ["d", 7.2,1.8]]},
	"point": {"label": "Point", "icon": [["l", 4,1, 4,7], ["l", 1,4, 7,4], ["d", 4,4]]},
	# Sketch: constrain
	"dimension": {"label": "Dimension", "icon": [["l", 1,2, 1,6], ["l", 7,2, 7,6], ["l", 1,4, 7,4], ["l", 2.2,3, 1,4, 2.2,5], ["l", 5.8,3, 7,4, 5.8,5]]},
	"horizontal": {"label": "Horizontal", "icon": [["l", 1,4, 7,4], ["d", 1,4], ["d", 7,4]]},
	"vertical": {"label": "Vertical", "icon": [["l", 4,1, 4,7], ["d", 4,1], ["d", 4,7]]},
	"parallel": {"label": "Parallel", "icon": [["l", 1,6, 5,1], ["l", 3,7, 7,2]]},
	"perpendicular": {"label": "Perpendicular", "icon": [["l", 4,1, 4,7], ["l", 1,7, 7,7], ["l", 4,5.3, 5.7,5.3, 5.7,7]]},
	"tangent": {"label": "Tangent", "icon": [["c", 4,5,2.4], ["l", 0.8,2.6, 7.2,2.6]]},
	"equal": {"label": "Equal", "icon": [["l", 1.5,3, 6.5,3], ["l", 1.5,5, 6.5,5]]},
	"coincident": {"label": "Same point", "icon": [["l", 1,1.5, 4,4, 1,6.5], ["l", 4,4, 7,4], ["d", 4,4]]},
	"point_on": {"label": "Point on line", "icon": [["l", 1,7, 7,1], ["d", 4,4]]},
	"symmetric": {"label": "Symmetric", "icon": [["l", 4,1, 4,7], ["d", 1.4,4], ["d", 6.6,4]]},
	"midpoint": {"label": "Middle", "icon": [["l", 1,6, 7,2], ["d", 4,4], ["l", 1,4.6, 1,7.4], ["l", 7,0.6, 7,3.4]]},
	"lock": {"label": "Lock position", "icon": [["l", 1.6,4, 6.4,4, 6.4,7.4, 1.6,7.4, 1.6,4], ["a", 4,3.4,1.8, 180,360]]},
	# Sketch: change
	"trim": {"label": "Trim", "icon": [["l", 1,1, 5.4,6], ["l", 7,1, 2.6,6], ["c", 1.9,6.7,1], ["c", 6.1,6.7,1]]},
	"extend": {"label": "Extend", "icon": [["l", 1,5.4, 3.4,4.6], ["l", 4,4.4, 4.8,4.1], ["l", 5.4,3.9, 6.2,3.6], ["l", 6.8,1, 6.8,7]]},
	"copy2d": {"label": "Copy", "icon": [["l", 1,3.4, 4.6,3.4, 4.6,7, 1,7, 1,3.4], ["l", 3.2,2.2, 3.2,1, 7,1, 7,4.8, 5.8,4.8]]},
	"linear2d": {"label": "Line pattern", "icon": [["c", 1.6,5,1], ["c", 4,5,1], ["c", 6.4,5,1], ["l", 1,2, 7,2], ["l", 5.8,1, 7,2, 5.8,3]]},
	"turn2d": {"label": "Turn", "icon": [["d", 1.4,6.6], ["l", 1.4,6.6, 7,6.6], ["l", 1.4,6.6, 5.2,2.4], ["a", 1.4,6.6,4, -44,0]]},
	"corner": {"label": "Round corner", "icon": [["l", 1,1, 1,4], ["a", 4,4,3, 90,180], ["l", 4,7, 7,7]]},
	"cut_corner": {"label": "Cut corner", "icon": [["l", 1,1, 1,3.6, 4.4,7, 7,7], ["l", 1,5.4, 1,7, 2.6,7]]},
	"offset": {"label": "Offset", "icon": [["l", 1,7, 1,1, 7,1], ["l", 3.4,7, 3.4,3.4, 7,3.4]]},
	"project": {"label": "Model edges", "icon": [["l", 1,2.4, 4,0.8, 7,2.4, 4,4, 1,2.4], ["l", 1,6, 4,4.6, 7,6, 4,7.4, 1,6]]},
	"mirror2d": {"label": "Mirror", "icon": [["l", 4,0.8, 4,7.2], ["l", 3,2, 0.8,6, 3,6, 3,2], ["l", 5,2, 7.2,6, 5,6, 5,2]]},
	"polar2d": {"label": "Round pattern", "icon": [["c", 4,1.5,0.9], ["c", 6.3,5.4,0.9], ["c", 1.7,5.4,0.9], ["d", 4,4]]},
	"construction": {"label": "Guide line", "icon": [["l", 1,7, 2.4,5.6], ["l", 3.3,4.7, 4.7,3.3], ["l", 5.6,2.4, 7,1]]},
	"delete": {"label": "Delete", "icon": [["l", 1.5,2, 6.5,2], ["l", 2.2,2, 2.7,7.2, 5.3,7.2, 5.8,2], ["l", 3.2,2, 3.2,1, 4.8,1, 4.8,2]]},
	"text": {"label": "Text", "icon": [["l", 1.4,2.2, 1.4,1.2, 6.6,1.2, 6.6,2.2], ["l", 4,1.2, 4,6.8], ["l", 3,6.8, 5,6.8]]},
	"edit_text": {"label": "Edit text", "icon": [["l", 0.8,2, 0.8,1.2, 5.2,1.2, 5.2,2], ["l", 3,1.2, 3,6], ["l", 4.2,7, 4.6,5.6, 6.6,3.6, 7.4,4.4, 5.4,6.4, 4.2,7]]},
	"connect_ends": {"label": "Connect ends", "icon": [["l", 0.8,6.6, 3,4], ["l", 5,4, 7.2,6.6], ["d", 3,4], ["d", 5,4], ["l", 4,0.8, 4,2.6], ["l", 3.2,1.9, 4,2.7, 4.8,1.9]]},
	"picture": {"label": "Picture", "icon": [["l", 0.8,1.4, 7.2,1.4, 7.2,6.6, 0.8,6.6, 0.8,1.4], ["l", 0.8,5.6, 3,3.4, 4.6,5, 5.6,4.2, 7.2,5.6], ["c", 5.4,2.8, 0.6]]},
	"picture_size": {"label": "Picture size", "icon": [["l", 0.8,0.8, 7.2,0.8, 7.2,5, 0.8,5, 0.8,0.8], ["l", 1.6,6.8, 6.4,6.8], ["l", 1.6,6.2, 1.6,7.4], ["l", 6.4,6.2, 6.4,7.4]]},
	"picture_move": {"label": "Move picture", "icon": [["l", 0.8,0.8, 5,0.8, 5,4, 0.8,4, 0.8,0.8], ["l", 3.4,5.4, 7,7], ["l", 5.6,7.2, 7,7, 6.6,5.6]]},
	"picture_corners": {"label": "Corners in the picture", "icon": [["l", 2,1.6, 6.4,1, 7.2,6.4, 0.8,6.8, 2,1.6], ["d", 2,1.6], ["d", 6.4,1], ["d", 7.2,6.4], ["d", 0.8,6.8]]},
	"picture_edges": {"label": "Picture edges", "icon": [["l", 0.8,1.4, 7.2,1.4, 7.2,6.6, 0.8,6.6, 0.8,1.4], ["l", 2,5.4, 2,3.4, 4,3.4], ["a", 4,4.9,1.5, -90,90], ["l", 4,6.4, 4,5.4]]},
	"picture_sizes": {"label": "Measure picture", "icon": [["l", 0.8,0.8, 7.2,0.8, 7.2,4.6, 0.8,4.6, 0.8,0.8], ["c", 4,2.7, 1.2], ["l", 1.6,6.6, 6.4,6.6], ["l", 1.6,5.8, 1.6,7.4], ["l", 6.4,5.8, 6.4,7.4]]},
	"picture_part": {"label": "Part in picture", "icon": [["l", 0.8,0.8, 7.2,0.8, 7.2,7.2, 0.8,7.2, 0.8,0.8], ["l", 2.2,2.4, 5,2.4, 5.8,3.2, 5.8,5.6, 2.2,5.6, 2.2,2.4], ["c", 4,4, 0.7]]},
	"picture_level": {"label": "Straighten picture", "icon": [["l", 1.2,2.6, 6.2,1, 7.2,4, 2.2,5.6, 1.2,2.6], ["l", 0.8,7, 7.2,7]]},
	"finish_sketch": {"label": "Finish sketch", "icon": [["l", 1,4.4, 3.2,6.6, 7,1.6]]},
	# Part
	"new_sketch": {"label": "New sketch", "icon": [["l", 1,2.5, 4.5,1, 7,3, 3.5,5, 1,2.5], ["l", 4,7.2, 4.4,5.8, 7.2,4.2]]},
	"edit_sketch": {"label": "Edit sketch", "icon": [["l", 1,7, 1.6,5, 5.6,1, 7,2.4, 3,6.4, 1,7]]},
	"pad": {"label": "Pad", "icon": [["l", 1,5.5, 4,7, 7,5.5, 4,4, 1,5.5], ["l", 4,4.8, 4,0.8], ["l", 2.7,2.1, 4,0.8, 5.3,2.1]]},
	"pocket": {"label": "Pocket", "icon": [["l", 1,2.5, 1,7, 7,7, 7,2.5], ["l", 1,2.5, 2.6,2.5, 2.6,5.4, 5.4,5.4, 5.4,2.5, 7,2.5], ["l", 4,0.6, 4,3.8], ["l", 3.1,2.9, 4,3.8, 4.9,2.9]]},
	"hole": {"label": "Hole", "icon": [["l", 1,2, 2.4,2, 2.4,3.4, 3.2,3.4, 3.2,7], ["l", 7,2, 5.6,2, 5.6,3.4, 4.8,3.4, 4.8,7], ["l", 4,0.6, 4,1.6], ["l", 4,2.6, 4,3.6], ["l", 4,4.6, 4,5.6]]},
	"revolve": {"label": "Revolve", "icon": [["l", 4,0.6, 4,7.4], ["a", 4,4,3, 30,330], ["l", 6.6,6.9, 6.6,5.5, 5.2,5.4]]},
	"groove": {"label": "Revolve cut", "icon": [["l", 4,0.6, 4,7.4], ["a", 4,4,3, 30,330], ["l", 5.4,2.6, 7.2,2.6]]},
	"sweep": {"label": "Sweep", "icon": [["c", 1.9,6,1.2], ["l", 1.9,6, 2.4,3.6, 4,2.4, 7.2,2]]},
	"pipe": {"label": "Pipe", "icon": [["l", 1,6.6, 1,3.4, 1.8,2.4, 5,2.4], ["l", 2.8,6.6, 2.8,4.6, 3.2,4.2, 5,4.2], ["c", 6,3.3,1.1]]},
	"fill_pattern": {"label": "Fill with pattern", "icon": [["l", 0.8,0.8, 7.2,0.8, 7.2,7.2, 0.8,7.2, 0.8,0.8], ["c", 2.6,2.6,0.8], ["c", 5.4,2.6,0.8], ["c", 4,4.9,0.8]]},
	"edit_points": {"label": "Change points", "icon": [["l", 1,6.6, 2.4,2.6, 5,4.6, 7,1.2], ["d", 1,6.6], ["d", 2.4,2.6], ["d", 5,4.6], ["d", 7,1.2]]},
	"sweep_cut": {"label": "Sweep cut", "icon": [["c", 1.9,6,1.2], ["l", 1.9,6, 2.4,3.6, 4,2.4, 7.2,2], ["l", 5,6, 7.2,6]]},
	"loft": {"label": "Loft", "icon": [["l", 2.8,1, 5.2,1, 7,7, 1,7, 2.8,1]]},
	"box": {"label": "Box", "icon": [["l", 1,2.6, 4,1, 7,2.6, 4,4.2, 1,2.6, 1,5.8, 4,7.4, 7,5.8, 7,2.6], ["l", 4,4.2, 4,7.4]]},
	"cylinder": {"label": "Cylinder", "icon": [["l", 1.5,2, 2.6,1.2, 5.4,1.2, 6.5,2, 5.4,2.8, 2.6,2.8, 1.5,2, 1.5,6.2, 2.6,7, 5.4,7, 6.5,6.2, 6.5,2]]},
	"sphere": {"label": "Sphere", "icon": [["c", 4,4,3.2], ["l", 0.8,4, 2.4,4.9, 5.6,4.9, 7.2,4]]},
	"cone": {"label": "Cone", "icon": [["l", 4,0.8, 1.2,6], ["l", 4,0.8, 6.8,6], ["l", 1.2,6, 2.6,7.2, 5.4,7.2, 6.8,6, 5.4,5, 2.6,5, 1.2,6]]},
	"bolt": {"label": "Bolt and nut", "icon": [["l", 1,1, 5,1, 5,2.6, 1,2.6, 1,1], ["l", 2,2.6, 2,7.2, 4,7.2, 4,2.6], ["l", 2,3.6, 4,4.2], ["l", 2,4.8, 4,5.4], ["l", 2,6, 4,6.6], ["c", 6.3,5.6,0.6], ["l", 5.5,4.2, 7.1,4.2, 7.9,5.6, 7.1,7, 5.5,7, 4.7,5.6, 5.5,4.2]]},
	"gear": {"label": "Gear", "icon": [["c", 4,4,2.3], ["c", 4,4,0.8], ["l", 4,1.7, 4,0.6], ["l", 4,6.3, 4,7.4], ["l", 1.7,4, 0.6,4], ["l", 6.3,4, 7.4,4], ["l", 2.4,2.4, 1.6,1.6], ["l", 5.6,5.6, 6.4,6.4], ["l", 5.6,2.4, 6.4,1.6], ["l", 2.4,5.6, 1.6,6.4]]},
	"insert_part": {"label": "Insert part", "icon": [["l", 0.8,3.6, 2.8,2.6, 4.8,3.6, 4.8,6, 2.8,7.2, 0.8,6, 0.8,3.6], ["l", 0.8,3.6, 2.8,4.6, 4.8,3.6], ["l", 2.8,4.6, 2.8,7.2], ["l", 7.2,0.8, 5,2.6], ["l", 5,1.2, 5,2.6, 6.4,2.6]]},
	"edit_mesh": {"label": "Mesh", "icon": [["l", 1,6.4, 2.6,1.6, 6.4,2.4, 7,6.8, 1,6.4], ["l", 1,6.4, 6.4,2.4], ["l", 2.6,1.6, 7,6.8], ["d", 1,6.4], ["d", 2.6,1.6], ["d", 6.4,2.4], ["d", 7,6.8]]},
	"sculpture": {"label": "Sculpture", "icon": [["a", 3,4.6,2.4, 40,330], ["a", 5.4,3.6,1.6, 180,470], ["l", 4.6,7, 7.4,4.8], ["d", 2.4,4]]},
	"final_part": {"label": "Final part", "icon": [["l", 0.8,3.4, 4.2,3.4, 4.2,6.8, 0.8,6.8, 0.8,3.4], ["a", 5,3.2,2.2, 170,440], ["l", 5.6,6.2, 6.4,7, 7.6,5.4]]},
	"torus": {"label": "Ring", "icon": [["c", 4,4,3.3], ["c", 4,4,1.4]]},
	"angle_sketch": {"label": "Sketch at angle", "icon": [["l", 1,6.8, 7,6.8], ["l", 1,6.8, 6,1.6], ["a", 1,6.8,3.4, -46,0]]},
	"model_plane": {"label": "Sketch on shape", "icon": [["l", 0.8,2.2, 0.8,7.2], ["l", 7.2,0.8, 7.2,5.8], ["l", 2.6,3, 5.4,1.6, 5.4,5, 2.6,6.4, 2.6,3]]},
	"points_sketch": {"label": "Sketch through points", "icon": [["l", 1,6, 3.6,1.4, 7,5, 1,6], ["d", 1,6], ["d", 3.6,1.4], ["d", 7,5]]},
	"wall": {"label": "Thin wall", "icon": [["l", 1,6.8, 1,3, 5,3, 5,1.2, 7,1.2, 7,5, 3,5, 3,6.8, 1,6.8]]},
	"rib": {"label": "Rib", "icon": [["l", 1,1, 1,7, 7,7], ["l", 1,2.6, 5.4,7], ["l", 1,4.4, 3.6,7]]},
	"change_plane": {"label": "Change plane", "icon": [["l", 0.8,6.4, 3,5, 6.2,6.4, 4,7.6, 0.8,6.4], ["l", 4.6,1, 7.2,2, 7.2,5, 4.6,4, 4.6,1], ["a", 4.4,5.2,3.2, 200,265], ["l", 3.4,1.4, 4.3,2, 3.6,2.9]]},
	"copy_sketch": {"label": "Copy sketch", "icon": [["l", 1,6.2, 4,4.8, 7,6.2, 4,7.6, 1,6.2], ["l", 1,2.2, 4,0.8, 7,2.2, 4,3.6, 1,2.2], ["c", 4,6.2,0.7], ["c", 4,2.2,0.7]]},
	"far_sketch": {"label": "Sketch at distance", "icon": [["l", 1,6.4, 4,5, 7,6.4, 4,7.6, 1,6.4], ["l", 1,2.2, 4,0.8, 7,2.2, 4,3.4, 1,2.2], ["l", 4,3.4, 4,5]]},
	"fillet": {"label": "Fillet", "icon": [["l", 1,7, 1,4], ["a", 4,4,3, 180,270], ["l", 4,1, 7,1]]},
	"chamfer": {"label": "Chamfer", "icon": [["l", 1,7, 1,3.6, 3.6,1, 7,1]]},
	"shell": {"label": "Shell", "icon": [["l", 1,1.5, 1,7, 7,7, 7,1.5, 5.6,1.5, 5.6,5.6, 2.4,5.6, 2.4,1.5, 1,1.5]]},
	"remove_faces": {"label": "Remove faces", "icon": [["l", 0.8,2, 0.8,7, 7.2,7, 7.2,2, 0.8,2], ["c", 4,4.5,1.5], ["l", 2.6,5.9, 5.4,3.1]]},
	"move_faces": {"label": "Move faces", "icon": [["l", 0.8,2, 0.8,7, 3.6,7, 3.6,2, 0.8,2], ["l", 3.6,4.5, 7.2,4.5], ["l", 6,3.3, 7.2,4.5, 6,5.7]]},
	"join": {"label": "Join", "icon": [["a", 2.8,4,2.2, 50,310], ["a", 5.2,4,2.2, -130,130]]},
	"subtract": {"label": "Subtract", "icon": [["c", 2.8,4,2.2], ["a", 5.6,4,2.2, 135,225]]},
	"common": {"label": "Keep common", "icon": [["c", 2.8,4,2.2], ["c", 5.2,4,2.2], ["d", 4,4]]},
	"mirror3d": {"label": "Mirror", "icon": [["l", 4,0.8, 4,7.2], ["l", 3,2, 0.8,6, 3,6, 3,2], ["l", 5,2, 7.2,6, 5,6, 5,2]]},
	"polar3d": {"label": "Round pattern", "icon": [["c", 4,1.5,0.9], ["c", 6.3,5.4,0.9], ["c", 1.7,5.4,0.9], ["d", 4,4]]},
	"draft": {"label": "Draft", "icon": [["l", 1,7, 2.4,1.4, 5.6,1.4, 7,7, 1,7], ["l", 1,7, 1,4.6], ["l", 1,2.8, 1,1.4]]},
	"thread": {"label": "Thread", "icon": [["l", 2,1.4, 6,2.4], ["l", 2,3, 6,4], ["l", 2,4.6, 6,5.6], ["l", 2,6.2, 6,7.2], ["l", 2,0.8, 2,7.2], ["l", 6,0.8, 6,7.2]]},
	"helix": {"label": "Helix", "icon": [["l", 1.4,1.4, 6.6,2.4, 1.4,3.6, 6.6,4.6, 1.4,5.8, 6.6,6.8]]},
	"path3d": {"label": "Path pattern", "icon": [["l", 1.4,6.4, 2.4,4.2, 4,3.6, 5.6,3, 6.6,1.4], ["c", 1.4,6.4,0.9], ["c", 4,3.6,0.9], ["c", 6.6,1.4,0.9]]},
	"points3d": {"label": "Point pattern", "icon": [["c", 1.8,2,1], ["c", 6,1.6,1], ["c", 3.6,4.6,1], ["c", 6.4,6.4,1], ["d", 1.8,2], ["d", 6,1.6], ["d", 3.6,4.6], ["d", 6.4,6.4]]},
	"lid": {"label": "Lid", "icon": [["l", 0.8,1.2, 7.2,1.2, 7.2,2.6, 5.8,2.6, 5.8,3.8, 2.2,3.8, 2.2,2.6, 0.8,2.6, 0.8,1.2], ["l", 0.8,4, 0.8,7.2, 7.2,7.2, 7.2,4]]},
	"split": {"label": "Split solid", "icon": [["l", 0.8,3, 0.8,0.8, 7.2,0.8, 7.2,3, 0.8,3], ["l", 0.8,5, 7.2,5, 7.2,7.2, 0.8,7.2, 0.8,5], ["l", 0.4,4, 7.6,4]]},
	"pins": {"label": "Pins", "icon": [["l", 0.8,3.2, 0.8,0.8, 7.2,0.8, 7.2,3.2, 5,3.2, 5,1.8, 3,1.8, 3,3.2, 0.8,3.2], ["l", 0.8,7.2, 0.8,5.4, 3,5.4, 3,4, 5,4, 5,5.4, 7.2,5.4, 7.2,7.2, 0.8,7.2]]},
	"scale": {"label": "Scale", "icon": [["l", 0.8,4.4, 3.6,4.4, 3.6,7.2, 0.8,7.2, 0.8,4.4], ["l", 0.8,3, 0.8,0.8, 7.2,0.8, 7.2,7.2, 5,7.2], ["l", 3.8,4.2, 6,2], ["l", 4.6,2, 6,2, 6,3.4]]},
	"weight": {"label": "Weight", "icon": [["c", 4,4,3], ["l", 4,0.8, 4,7.2], ["l", 0.8,4, 7.2,4], ["a", 4,4,1.5, 0,90], ["a", 4,4,1.5, 180,270]]},
	"fit_check": {"label": "Examine fit", "icon": [["l", 0.8,2.4, 4.8,2.4, 4.8,7.2, 0.8,7.2, 0.8,2.4], ["l", 3.2,0.8, 7.2,0.8, 7.2,5.6, 3.2,5.6, 3.2,0.8], ["l", 3.2,4, 4.8,2.4], ["l", 3.2,5.6, 4.8,4]]},
	"thin_walls": {"label": "Find thin walls", "icon": [["l", 1,0.8, 1,7.2], ["l", 2.4,0.8, 2.4,7.2], ["l", 1,0.8, 2.4,0.8], ["l", 1,7.2, 2.4,7.2], ["l", 7.4,4, 3.2,4], ["l", 4.6,2.8, 3.2,4, 4.6,5.2]]},
	"place": {"label": "Put on solid", "icon": [["l", 0.8,7.2, 7.2,7.2, 7.2,5.2, 0.8,5.2, 0.8,7.2], ["l", 2.4,3.4, 5.6,3.4, 5.6,0.8, 2.4,0.8, 2.4,3.4], ["l", 4,3.4, 4,5.2]]},
	"move_solid": {"label": "Move solid", "icon": [["l", 4,0.8, 4,7.2], ["l", 0.8,4, 7.2,4], ["l", 3,1.8, 4,0.8, 5,1.8], ["l", 6.2,3, 7.2,4, 6.2,5]]},
	"copy_solid": {"label": "Copy solid", "icon": [["l", 1,3.4, 4.6,3.4, 4.6,7, 1,7, 1,3.4], ["l", 3.2,2.2, 3.2,1, 7,1, 7,4.8, 5.8,4.8], ["l", 1,3.4, 2,2.4], ["l", 4.6,3.4, 5.6,2.4]]},
	"solids": {"label": "Solids", "icon": [["l", 1,1, 3,1, 3,3, 1,3, 1,1], ["l", 4.4,2, 7.2,2], ["l", 1,5, 3,5, 3,7, 1,7, 1,5], ["l", 4.4,6, 7.2,6]]},
	"hide_solid": {"label": "Hide solid", "icon": [["l", 1,2.6, 4,1, 7,2.6, 7,5.8, 4,7.4, 1,5.8, 1,2.6], ["l", 1,7.2, 7,1]]},
	"only_solid": {"label": "Only this solid", "icon": [["l", 2.4,3, 4,2.2, 5.6,3, 5.6,5, 4,5.8, 2.4,5, 2.4,3], ["l", 0.8,2.4, 0.8,0.8, 2.4,0.8], ["l", 5.6,7.2, 7.2,7.2, 7.2,5.6]]},
	"show_solids": {"label": "Show all solids", "icon": [["l", 0.7,4, 2.4,2.2, 5.6,2.2, 7.3,4, 5.6,5.8, 2.4,5.8, 0.7,4], ["l", 3,3.2, 5,3.2, 5,4.8, 3,4.8, 3,3.2]]},
	"supports": {"label": "Support faces", "icon": [["l", 0.8,7.2, 7.2,7.2], ["l", 1.4,7.2, 1.4,1, 6.8,1, 6.8,2.6, 3,2.6, 3,7.2], ["l", 4.2,3.6, 4.2,6.4], ["l", 5.4,3.6, 5.4,6.4], ["l", 6.6,3.6, 6.6,6.4]]},
	"support_limit": {"label": "Support angle", "icon": [["l", 0.8,7, 7.2,7], ["l", 0.8,7, 6,1.4], ["l", 4,7, 3.7,5.4, 3,4.6]]},
	"cut_lines": {"label": "Cut lines", "icon": [["l", 0.8,5.6, 3,2.4, 7.2,2.4, 5,5.6, 0.8,5.6], ["c", 4,4, 0.9]]},
	"sketch_cut": {"label": "Cut at sketch", "icon": [["l", 0.8,4, 7.2,4], ["l", 2,4, 2,7, 6,7, 6,4], ["l", 2,3, 2,2.4], ["l", 2,1.6, 2,1, 2.6,1], ["l", 3.6,1, 4.4,1], ["l", 5.4,1, 6,1, 6,1.6], ["l", 6,2.4, 6,3]]},
	"joint": {"label": "Joint", "icon": [["c", 2.4,5.6,1.3], ["l", 3.4,4.7, 6.8,1.6], ["l", 3.7,5.6, 7.2,5.6], ["a", 2.4,5.6,3.6, -42,0]]},
	"print_plate": {"label": "Print plate", "icon": [["l", 0.8,6.4, 2.4,4.6, 7.2,4.6, 5.6,6.4, 0.8,6.4], ["l", 2.6,4.6, 2.6,2.4, 4,2.4, 4,4.6], ["l", 4.8,4.6, 4.8,1, 6.2,1, 6.2,4.6]]},
	"print_side": {"label": "Print side", "icon": [["l", 0.8,7, 7.2,7], ["l", 2,5.8, 2,3.4, 6,3.4, 6,5.8, 2,5.8], ["l", 4,0.6, 4,2.6], ["l", 3.2,1.8, 4,2.6, 4.8,1.8]]},
	"linear3d": {"label": "Line pattern", "icon": [["c", 1.4,4,0.9], ["c", 4,4,0.9], ["c", 6.6,4,0.9]]},
	# Panels and view
	"variables": {"label": "Variables", "icon": [["l", 1,2, 4,6.5], ["l", 4,2, 1,6.5], ["l", 5.4,3.6, 7.2,3.6], ["l", 5.4,5.2, 7.2,5.2]]},
	"history": {"label": "History", "icon": [["d", 1.4,1.8], ["l", 3,1.8, 7,1.8], ["d", 1.4,4], ["l", 3,4, 7,4], ["d", 1.4,6.2], ["l", 3,6.2, 7,6.2]]},
	"lock_view": {"label": "Lock view", "icon": [["l", 0.7,4, 2.4,2.2, 5.6,2.2, 7.3,4, 5.6,5.8, 2.4,5.8, 0.7,4], ["c", 4,4,1.2]]},
	"fit_view": {"label": "Fit view", "icon": [["l", 1,3, 1,1, 3,1], ["l", 5,1, 7,1, 7,3], ["l", 7,5, 7,7, 5,7], ["l", 3,7, 1,7, 1,5], ["d", 4,4]]},
	"section": {"label": "Section view", "icon": [["l", 1,2.6, 4,1, 4,4.2, 1,5.8, 1,2.6], ["l", 5.4,0.6, 5.4,7.6], ["l", 4,4.2, 4,7], ["l", 6.4,2, 7.4,2], ["l", 6.4,4, 7.4,4], ["l", 6.4,6, 7.4,6]]},
	"magnifier": {"label": "Magnifier", "icon": [["c", 3.4,3.4,2.4], ["l", 5.2,5.2, 7.4,7.4], ["l", 2.2,3.4, 4.6,3.4], ["l", 3.4,2.2, 3.4,4.6]]},
	"true_size": {"label": "True size", "icon": [["l", 0.8,2.6, 7.2,2.6, 7.2,5.4, 0.8,5.4, 0.8,2.6], ["l", 2.4,2.6, 2.4,4], ["l", 4,2.6, 4,4.4], ["l", 5.6,2.6, 5.6,4]]},
	"real_room": {"label": "Real room", "icon": [["l", 0.8,3.8, 4,1, 7.2,3.8], ["l", 1.8,3, 1.8,7, 6.2,7, 6.2,3], ["l", 3.2,7, 3.2,4.6, 4.8,4.6, 4.8,7]]},
	# Voice and the small cube start these views. They are not on a wheel.
	"view_front": {"label": "Front view", "icon": [["l", 1,2.6, 4,1, 7,2.6, 4,4.2, 1,2.6, 1,5.8, 4,7.4, 7,5.8, 7,2.6], ["l", 4,4.2, 4,7.4]]},
	"view_back": {"label": "Back view", "icon": [["l", 1,2.6, 4,1, 7,2.6, 4,4.2, 1,2.6, 1,5.8, 4,7.4, 7,5.8, 7,2.6], ["l", 4,4.2, 4,7.4]]},
	"view_left": {"label": "Left view", "icon": [["l", 1,2.6, 4,1, 7,2.6, 4,4.2, 1,2.6, 1,5.8, 4,7.4, 7,5.8, 7,2.6], ["l", 4,4.2, 4,7.4]]},
	"view_right": {"label": "Right view", "icon": [["l", 1,2.6, 4,1, 7,2.6, 4,4.2, 1,2.6, 1,5.8, 4,7.4, 7,5.8, 7,2.6], ["l", 4,4.2, 4,7.4]]},
	"view_top": {"label": "Top view", "icon": [["l", 1,2.6, 4,1, 7,2.6, 4,4.2, 1,2.6, 1,5.8, 4,7.4, 7,5.8, 7,2.6], ["l", 4,4.2, 4,7.4]]},
	"view_bottom": {"label": "Bottom view", "icon": [["l", 1,2.6, 4,1, 7,2.6, 4,4.2, 1,2.6, 1,5.8, 4,7.4, 7,5.8, 7,2.6], ["l", 4,4.2, 4,7.4]]},
	"view_corner": {"label": "Corner view", "icon": [["l", 1,2.6, 4,1, 7,2.6, 4,4.2, 1,2.6, 1,5.8, 4,7.4, 7,5.8, 7,2.6], ["l", 4,4.2, 4,7.4]]},
	"undo": {"label": "Undo", "icon": [["a", 4,4.4,2.6, -150,90], ["l", 1.2,1.2, 1.7,3.3, 3.9,2.9]]},
	"redo": {"label": "Redo", "icon": [["a", 4,4.4,2.6, 90,330], ["l", 6.8,1.2, 6.3,3.3, 4.1,2.9]]},
	"fit_scan": {"label": "Fit to scan", "icon": [["a", 4,7,5, 200,340], ["d", 1,4], ["d", 2.6,3], ["d", 4,1.4], ["d", 5.6,2.8], ["d", 7,3.8]]},
	"select": {"label": "Select", "icon": [["l", 2,1, 2,6.4, 3.5,5.2, 4.6,7.4, 5.5,6.9, 4.5,4.8, 6.3,4.6, 2,1]]},
	"distance_x": {"label": "Horizontal distance", "icon": [["d", 1.2,6], ["d", 6.8,2.6], ["l", 1.2,0.8, 1.2,4.4], ["l", 1.2,1.2, 6.8,1.2]]},
	"distance_y": {"label": "Vertical distance", "icon": [["d", 2.6,1.2], ["d", 6,6.8], ["l", 3.8,1.2, 7.2,1.2], ["l", 6.8,1.2, 6.8,5.6]]},
	"select_all": {"label": "Select all", "icon": [["l", 1,1, 7,1, 7,7, 1,7, 1,1], ["l", 2.4,2.4, 5.6,5.6], ["c", 4,4,1.6]]},
	"edit_feature": {"label": "Edit sizes", "icon": [["l", 1,2, 7,2], ["l", 1,4, 4.4,4], ["l", 1,6, 3.4,6], ["l", 4.6,7, 5,5.6, 7,3.6, 7.8,4.4, 5.8,6.4, 4.6,7]]},
	"edit_edges": {"label": "Change edges", "icon": [["l", 1,6.6, 1,2.6, 3,1, 7,1], ["l", 3,1, 3,3], ["l", 4.2,7, 4.6,5.6, 6.6,3.6, 7.4,4.4, 5.4,6.4, 4.2,7]]},
	"edit_body": {"label": "Select solid", "icon": [["l", 1,2.6, 4,1, 7,2.6, 4,4.2, 1,2.6, 1,5.8, 4,7.4, 7,5.8, 7,2.6], ["l", 4,4.2, 4,7.4]]},
	"smooth_edges": {"label": "Smooth edges", "icon": [["l", 1,7, 1,4], ["a", 4,4,3, 90,180], ["l", 4,1, 7,1], ["d", 1,7], ["d", 7,1]]},
	"all_edges": {"label": "All edges", "icon": [["l", 1,2.6, 3,1, 7,1, 7,5, 5,6.8, 1,6.8, 1,2.6, 5,2.6, 7,1], ["l", 5,2.6, 5,6.8]]},
	"areas": {"label": "Select shapes", "icon": [["l", 1,1, 7,1, 7,7, 1,7, 1,1], ["l", 4,1, 4,7], ["l", 1,4, 4,4], ["l", 5,3.8, 5.8,4.8, 7.2,2.6]]},
	"edit_path": {"label": "Change path", "icon": [["l", 1,6.6, 2.4,3.6, 5,3.2, 7,1.2], ["d", 1,6.6], ["d", 7,1.2], ["l", 4.4,6.6, 7,4]]},
	"edit_sections": {"label": "Change sections", "icon": [["l", 2.8,1, 5.2,1, 7,7, 1,7, 2.8,1], ["l", 1.9,4, 6.1,4]]},
	"taper": {"label": "Inclined sides", "icon": [["l", 1,7, 2.6,1, 5.4,1, 7,7, 1,7], ["l", 1,5, 1,1], ["l", 7,5, 7,1]]},
	"edit_faces": {"label": "Change faces", "icon": [["l", 1,2.6, 3,1, 7,1, 5,2.6, 1,2.6], ["l", 1,2.6, 1,6.6, 3,6.6], ["l", 4.2,7, 4.6,5.6, 6.6,3.6, 7.4,4.4, 5.4,6.4, 4.2,7]]},
	"hide_feature": {"label": "Hide feature", "icon": [["l", 0.7,4, 2.4,2.2, 5.6,2.2, 7.3,4, 5.6,5.8, 2.4,5.8, 0.7,4], ["l", 1.4,7, 6.6,1]]},
	"copy_feature": {"label": "Copy feature", "icon": [["l", 1,1, 5,1, 5,5, 1,5, 1,1], ["l", 5,3, 7,3, 7,7, 3,7, 3,5]]},
	"open_part": {"label": "Open", "icon": [["l", 1,6.8, 1,2, 3,2, 3.8,3, 6.4,3, 6.4,4.2], ["l", 1,6.8, 2.4,4.2, 7.6,4.2, 6.2,6.8, 1,6.8]]},
	"import": {"label": "Import", "icon": [["l", 1,4.6, 1,7, 7,7, 7,4.6], ["l", 4,0.8, 4,5.2], ["l", 2.4,3.6, 4,5.2, 5.6,3.6]]},
	"again": {"label": "Repeat last tool", "icon": [["a", 4,4,2.8, -60,210], ["l", 5.4,3.6, 5.4,1.6, 7.4,1.6]]},
	"make_variable": {"label": "Make variable", "icon": [["l", 0.8,2, 3.4,6.5], ["l", 3.4,2, 0.8,6.5], ["l", 6,2.4, 6,6], ["l", 4.2,4.2, 7.8,4.2]]},
	"reference": {"label": "Reference", "icon": [["a", 4,4,3.4, 130,230], ["a", 4,4,3.4, -50,50], ["l", 2.6,4, 5.4,4], ["l", 2.6,2.8, 2.6,5.2], ["l", 5.4,2.8, 5.4,5.2]]},
	"save": {"label": "Save", "icon": [["l", 1,1, 5.8,1, 7,2.2, 7,7, 1,7, 1,1], ["l", 2.4,7, 2.4,4.4, 5.6,4.4, 5.6,7]]},
	"save_as": {"label": "Save as", "icon": [["l", 1,1, 5.8,1, 7,2.2, 7,7, 1,7, 1,1], ["l", 2.4,3.4, 5.6,3.4], ["l", 2.4,5.2, 5.6,5.2]]},
	"files": {"label": "Files", "icon": [["l", 1,2, 3,2, 3.8,3, 7,3, 7,6.8, 1,6.8, 1,2]]},
	"in_front": {"label": "In front of me", "icon": [["c", 4,2, 1.2], ["l", 1.4,7.2, 1.4,5.4, 6.6,5.4, 6.6,7.2, 1.4,7.2], ["l", 4,3.2, 4,4.6]]},
	"lessons": {"label": "Lessons", "icon": [["l", 0.8,3, 4,1.4, 7.2,3, 4,4.6, 0.8,3], ["l", 2.2,3.8, 2.2,6, 4,6.8, 5.8,6, 5.8,3.8], ["l", 7.2,3, 7.2,5.6]]},
	"help": {"label": "Help", "icon": [["c", 4,4,3.3], ["a", 4,3.2,1.2, 180,400], ["l", 4.6,4.2, 4,5], ["d", 4,6]]},
}

## A wheel is an Array. An item is a command, or [label, icon command, sub-wheel]. The first item is at the top.
## "" is an empty place. The nearest item uses it. Thus the other items keep their directions.
const WHEEL_SKETCH := [
	"line",
	["Circle", "circle", ["circle", "ellipse", "circle3", "arc_center"]],
	["Constrain", "perpendicular", ["dimension", "horizontal", "vertical", "parallel", "perpendicular", "tangent", "equal",
		["More", "symmetric", ["coincident", "point_on", "midpoint", "symmetric", "lock", "distance_x", "distance_y", "select_all"]]]],
	"dimension",
	"finish_sketch",
	["Change", "trim", ["trim", ["Corner", "corner", ["corner", "cut_corner"]], "offset", "mirror2d", ["Copy", "copy2d", ["linear2d", "copy2d", "polar2d", "turn2d"]], ["Model", "project", ["project", "cut_lines", "sketch_cut", ""]], "construction", "delete"]],
	["Box", "rect", ["rect", ["Centre box", "rect_center", ["rect_center", "rect3"]], "polygon", ["Slot", "slot", ["slot", "arc_slot"]]]],
	["Curve", "arc3", ["arc3", "extend", ["Spline", "spline", ["spline", "spline_points"]], ["Picture", "picture", ["picture", "picture_edges", "picture_sizes", "picture_part"]], "arc_center", "fit_scan", "point", "text"]],
]
const WHEEL_PART := [
	"new_sketch",
	["Add", "pad", [["Pad", "pad", ["pad", "wall", "rib"]], "revolve", ["Sweep", "sweep", ["sweep", "pipe", "", ""]], "helix", "loft"]],
	["Cut", "pocket", [["Pocket", "pocket", ["pocket", "fill_pattern", "", ""]], "hole", "groove", "sweep_cut"]],
	["Solid", "box", ["box", "cylinder", "sphere", "cone", ["More", "torus", ["torus", "insert_part", "edit_mesh", "", "sculpture", "", "gear", "bolt"]]]],
	["Edges", "fillet", ["fillet", "thread", "chamfer", ["Faces", "shell", ["shell", "lid", "move_faces", "", "remove_faces", ""]], "draft"]],
	["Combine", "join", ["join", "split", "subtract", "hide_solid", ["Move", "move_solid", ["move_solid", "scale", "place", "joint"]], "solids", "common", ["Print", "print_side", ["print_side", "final_part", "weight", "print_plate", "supports", "pins", "fit_check", "thin_walls"]]]],
	["Copy", "polar3d", ["mirror3d", "", "polar3d", "", "path3d", "points3d", "linear3d", "copy_solid"]],
	["Data", "variables", ["variables", "history", "files", ["View", "fit_view", ["section", "", "magnifier", "fit_view", "in_front", "true_size", "real_room", ""]], ["Planes", "far_sketch", ["far_sketch", "change_plane", "angle_sketch", "copy_sketch", "points_sketch", "model_plane"]], "edit_sketch", "delete", "help"]],
]

## The tools of the added modes. Each mode has its own list, with "label", "icon" and "hint" for each tool.
static var more: Array[Dictionary] = []

## The tools of the scan mode and the sculpt mode are in their own files.
static func _entry(id: String) -> Dictionary:
	if LIST.has(id):
		return LIST[id]
	for l: Dictionary in [ScanEditor.LIST, SculptEditor.LIST, MeshEditor.LIST] + more:
		if l.has(id):
			return l[id]
	return {}

static func label(id: String) -> String:
	return _entry(id).get("label", id)

static func icon(id: String) -> Array:
	return _entry(id).get("icon", [])

## One short sentence that tells what the tool does.
static func hint(id: String) -> String:
	return _entry(id).get("hint", Hints.TEXT.get(id, ""))

## The names of the tools in a group of the wheel.
static func inside(group: Array) -> String:
	return ", ".join(group[2].filter(func(it: Variant) -> bool: return it is Array or it != "").map(item_label))

## All tools of a wheel or a group, without the empty places.
static func leaves(items: Array) -> Array:
	var out: Array = []
	for it: Variant in items:
		if it is Array:
			out.append_array(leaves(it[2]))
		elif it != "":
			out.append(it)
	return out

static func item_label(it: Variant) -> String:
	return label(it) if it is String else it[0]

static func item_icon(it: Variant) -> Array:
	return icon(it if it is String else it[1])

## More words that a user can say. The labels of the commands are also in the list.
const SPOKEN := {   # One entry on each line. This prevents git conflicts.
	"circle": "circle",
	"arc": "arc3",
	"rectangle": "rect",
	"square": "rect",
	"oval": "ellipse",
	"centre rectangle": "rect_center",
	"curve": "spline",
	"three point box": "rect3",
	"angled box": "rect3",
	"rotated rectangle": "rect3",
	"arc slot": "arc_slot",
	"round slot": "arc_slot",
	"edit spline": "spline_points",
	"add a point": "spline_points",
	"remove a point": "spline_points",
	"measure": "dimension",
	"size": "dimension",
	"constrain": "dimension",
	"same length": "equal",
	"join points": "coincident",
	"close the gaps": "connect_ends",
	"join ends": "connect_ends",
	"round corner": "corner",
	"make longer": "extend",
	"extrude": "pad",
	"cut": "pocket",
	"extrude cut": "pocket",
	"groove": "groove",
	"trace": "sweep",
	"follow path": "sweep",
	"fill pattern": "fill_pattern",
	"fill face": "fill_pattern",
	"honeycomb": "fill_pattern",
	"honeycomb pattern": "fill_pattern",
	"grille": "fill_pattern",
	"pattern of holes": "fill_pattern",
	"make a grip": "fill_pattern",
	"tube": "pipe",
	"cable": "pipe",
	"wire": "pipe",
	"hose": "pipe",
	"make a pipe": "pipe",
	"pipe through points": "pipe",
	"cable through points": "pipe",
	"points of the pipe": "edit_points",
	"move the points": "edit_points",
	"round edge": "fillet",
	"tangent edges": "smooth_edges",
	"edge chain": "smooth_edges",
	"select all edges": "all_edges",
	"bevel": "chamfer",
	"drill": "hole",
	"nut": "hole",
	"insert": "hole",
	"heat set insert": "hole",
	"project": "project",
	"use edge": "project",
	"copy corner": "project",
	"parallel copy": "offset",
	"letters": "text",
	"photo": "picture",
	"image": "picture",
	"scale picture": "picture_size",
	"picture edges": "picture_edges",
	"photo edges": "picture_edges",
	"copy picture edges": "picture_edges",
	"picture corners": "picture_corners",
	"part in picture": "picture_part",
	"find part outline": "picture_part",
	"picture outline": "picture_part",
	"measure picture": "picture_sizes",
	"measure photo": "picture_sizes",
	"engrave": "text",
	"change text": "edit_text",
	"hollow": "shell",
	"union": "join",
	"add": "join",
	"remove": "subtract",
	"intersect": "common",
	"sketch": "new_sketch",
	"done": "finish_sketch",
	"finish": "finish_sketch",
	"close sketch": "finish_sketch",
	"symmetry": "symmetric",
	"rotational symmetry": "polar",
	"circular pattern": "polar",
	"repeat": "linear3d",
	"move": "move_solid",
	"rotate": "move_solid",
	"turn solid": "move_solid",
	"split": "split",
	"lid": "lid",
	"cover": "lid",
	"make a lid": "lid",
	"divide": "split",
	"cut in two": "split",
	"slice": "split",
	"add pins": "pins",
	"split pins": "pins",
	"dovetail": "pins",
	"intersection lines": "cut_lines",
	"section lines": "cut_lines",
	"change scale": "scale",
	"resize": "scale",
	"weigh": "weight",
	"mass": "weight",
	"centre of gravity": "weight",
	"material": "solids",
	"check fit": "fit_check",
	"overlap": "fit_check",
	"interference": "fit_check",
	"check walls": "thin_walls",
	"too thin": "thin_walls",
	"put on": "place",
	"put on a solid": "place",
	"place solid": "place",
	"assemble": "place",
	"align solids": "place",
	"rotate solid": "move_solid",
	"duplicate": "copy_solid",
	"duplicate solid": "copy_solid",
	"copy": "copy_solid",
	"list solids": "solids",
	"color": "solids",
	"isolate": "only_solid",
	"show everything": "show_solids",
	"bed side": "print_side",
	"print bed": "print_plate",
	"hinge": "joint",
	"mechanism": "joint",
	"move joints": "joint",
	"build plate": "print_plate",
	"plate": "print_plate",
	"arrange for printing": "print_plate",
	"pattern along path": "path3d",
	"copy along path": "path3d",
	"pattern at points": "points3d",
	"copy to points": "points3d",
	"unlock view": "unlock_view",
	"snap": "auto_snap",
	"solid snap": "solid_snap",
	"fit scan": "fit_scan",
	"find shape": "fit_scan",
	"fit to the scan": "fit_scan",
	"okay": "ok",
	"ok": "ok",
	"accept": "ok",
	"next": "ok",
	"cancel": "cancel",
	"stop": "cancel",
	"back": "cancel",
	"save": "save",
	"save file": "save",
	"save part": "save",
	"open files": "files",
	"sweep along path": "sweep",
	"make a sphere": "sphere",
	"make a box": "box",
	"make a cylinder": "cylinder",
	"delete selection": "delete",
	"lesson": "lessons",
	"tutorial": "lessons",
	"show me how": "lessons",
	"loft between sketches": "loft",
	"sections of the loft": "edit_sections",
	"sweep along edges": "sweep",
	"cut along edges": "sweep_cut",
	"select the path": "edit_path",
	"taper": "taper",
	"angle of the sides": "taper",
	"draw a curve": "spline",
	"draw a spline": "spline",
	"torus": "torus",
	"clay": "sculpture",
	"insert a part": "insert_part",
	"add a saved part": "insert_part",
	"edit mesh": "edit_mesh",
	"new mesh": "edit_mesh",
	"edit points": "edit_mesh",
	"polygon editing": "edit_mesh",
	"sculpt": "sculpture",
	"new sculpture": "sculpture",
	"make a sculpture": "sculpture",
	"show final part": "final_part",
	"show the final part": "final_part",
	"combine everything": "final_part",
	"make a cone": "cone",
	"make a ring": "torus",
	"bolt": "bolt",
	"screw": "bolt",
	"make a bolt": "bolt",
	"nut and bolt": "bolt",
	"make a gear": "gear",
	"gear wheel": "gear",
	"cog": "gear",
	"offset sketch": "far_sketch",
	"angled sketch": "angle_sketch",
	"inclined sketch": "angle_sketch",
	"middle plane": "model_plane",
	"tangent plane": "model_plane",
	"plane across line": "model_plane",
	"sketch through three points": "points_sketch",
	"three point sketch": "points_sketch",
	"make a hole": "hole",
	"drill a hole": "hole",
	"pointer tool": "select",
	"move sketch": "change_plane",
	"different plane": "change_plane",
	"attach sketch": "change_plane",
	"duplicate sketch": "copy_sketch",
	"wall": "wall",
	"thin pad": "wall",
	"thin extrude": "wall",
	"make a rib": "rib",
	"again": "again",
	"do it again": "again",
	"repeat last command": "again",
	"cut view": "section",
	"support": "supports",
	"overhang": "supports",
	"show overhangs": "supports",
	"overhang angle": "support_limit",
	"cut model": "sketch_cut",
	"cut at plane": "sketch_cut",
	"make larger": "magnifier",
	"magnify": "magnifier",
	"show larger": "magnifier",
	"save measurement": "make_variable",
	"reference dimension": "reference",
	"show size": "reference",
	"name dimension": "make_variable",
	"delete faces": "remove_faces",
	"remove hole": "remove_faces",
	"remove fillet": "remove_faces",
	"fill hole": "remove_faces",
	"move face": "move_faces",
	"push pull": "move_faces",
	"change radius": "move_faces",
	"make a thread": "thread",
	"select areas": "areas",
	"choose shapes": "areas",
	"screw thread": "thread",
	"make a spring": "helix",
	"spring": "helix",
	"draft angle": "draft",
	"tilt faces": "draft",
	"passthrough": "real_room",
	"pass through": "real_room",
	"show the room": "real_room",
	"show my room": "real_room",
	"put in front of me": "in_front",
	"bring it here": "in_front",
	"come here": "in_front",
	"centre the view": "in_front",
	"reset the view": "in_front",
	"lying down": "in_front",
	"i lie down": "in_front",
	"sitting up": "in_front",
	"real size": "true_size",
	"life size": "true_size",
}

## Words that have this function only in a sketch.
const IN_SKETCH := {"repeat": "linear2d", "rotate": "turn2d", "move copy": "copy2d", "duplicate": "copy2d", "copy": "copy2d",
	"fillet": "corner", "round edge": "corner", "chamfer": "cut_corner", "bevel": "cut_corner"}

## Spoken words -> command, for the voice module. Some words have a different command in a sketch and in a part.
static func phrases(in_sketch: bool) -> Dictionary:
	var out := {}
	for id: String in LIST:
		if (id.ends_with("3d") and in_sketch) or (id.ends_with("2d") and not in_sketch) or (id.begins_with("view_") and in_sketch):
			continue
		out[(LIST[id]["label"] as String).to_lower().replace("3-", "three ")] = id
	out.merge(SPOKEN, true)
	out["box"] = "rect" if in_sketch else "box"
	out["make a box"] = out["box"]
	if in_sketch:
		out.merge(IN_SKETCH, true)
	var polar := "polar2d" if in_sketch else "polar3d"
	for k: String in ["rotational symmetry", "circular pattern", "round pattern", "pattern"]:
		out[k] = polar
	for k: String in out.keys():
		if k.contains("centre"):
			out[k.replace("centre", "center")] = out[k]
	return out

static func draw_icon(c: CanvasItem, at: Vector2, size: float, icon: Array, col: Color) -> void:
	var u := size / 8.0
	var o := at - Vector2(4, 4) * u
	var w := maxf(2.0, size * 0.075)
	for s: Array in icon:
		match s[0]:
			"l":
				var p := PackedVector2Array()
				for i in range(1, s.size(), 2):
					p.append(o + Vector2(s[i], s[i + 1]) * u)
				c.draw_polyline(p, col, w, true)
			"c":
				c.draw_arc(o + Vector2(s[1], s[2]) * u, s[3] * u, 0, TAU, 32, col, w, true)
			"a":
				c.draw_arc(o + Vector2(s[1], s[2]) * u, s[3] * u, deg_to_rad(s[4]), deg_to_rad(s[5]), 24, col, w, true)
			"d":
				c.draw_circle(o + Vector2(s[1], s[2]) * u, 0.75 * u, col)
