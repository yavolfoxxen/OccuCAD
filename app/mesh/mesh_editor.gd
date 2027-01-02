# SPDX-License-Identifier: LGPL-2.1-or-later
# The mesh mode: the user changes the points, the edges and the faces of a mesh. The VR interface calls this file in the same way as scan_editor.gd.
# A mesh is a feature of the part. VrMesh (mesh/gdext) has the tools, and the core gets the mesh after each change. Refer to docs/MESH_EDITING.md.
extends RefCounted

const U := preload("res://vr/util.gd")
const SlowHand := preload("res://vr/slow_hand.gd")
const AppLog := preload("res://app_log.gd")
const LIST := {
	"mesh_point": {"label": "Points", "icon": [["l", 1.2,6.6, 4,1.4, 6.8,6.6, 1.2,6.6], ["d", 1.2,6.6], ["d", 4,1.4], ["d", 6.8,6.6]], "hint": "Selects points."},
	"mesh_edge": {"label": "Edges", "icon": [["l", 1.2,6.6, 4,1.4], ["l", 1.6,6.8, 4.2,1.8], ["l", 4,1.4, 6.8,6.6, 1.2,6.6]], "hint": "Selects edges."},
	"mesh_face": {"label": "Faces", "icon": [["l", 1.2,6.6, 4,1.4, 6.8,6.6, 1.2,6.6], ["l", 2.6,5.6, 4,3, 5.4,5.6, 2.6,5.6], ["d", 4,4.8]], "hint": "Selects faces."},
	"mesh_all": {"label": "Select all", "icon": [["l", 1,1, 7,1, 7,7, 1,7, 1,1], ["l", 1,4, 7,4], ["l", 4,1, 4,7], ["d", 2.5,2.5], ["d", 5.5,2.5], ["d", 2.5,5.5], ["d", 5.5,5.5]], "hint": "Selects all elements of the mesh."},
	"mesh_loop": {"label": "Select loop", "icon": [["l", 0.8,2, 7.2,2], ["l", 0.8,6, 7.2,6], ["l", 0.8,4, 7.2,4], ["d", 0.8,4], ["d", 4,4], ["d", 7.2,4]], "hint": "Selects the line of edges or the band of faces around the mesh."},
	"mesh_ring": {"label": "Select ring", "icon": [["l", 0.8,2, 7.2,2], ["l", 0.8,6, 7.2,6], ["l", 1.6,2, 1.6,6], ["l", 4,2, 4,6], ["l", 6.4,2, 6.4,6]], "hint": "Selects the edges that are opposite each other around the mesh."},
	"mesh_path": {"label": "Select path", "icon": [["d", 1.2,6.6], ["l", 1.2,6.6, 1.2,3.8, 4,3.8, 4,1.4, 6.8,1.4], ["d", 6.8,1.4]], "hint": "Selects the shortest way between the last two selected elements."},
	"mesh_flat_area": {"label": "Select flat area", "icon": [["l", 0.8,5.2, 3,2.8, 7.2,2.8, 5,5.2, 0.8,5.2], ["l", 2.8,5.2, 5,2.8], ["d", 4,4]], "hint": "Selects all connected faces that have the same direction."},
	"mesh_border": {"label": "Select border", "icon": [["l", 1,1, 7,1, 7,7, 1,7, 1,1], ["l", 1.6,1.6, 6.4,1.6, 6.4,6.4, 1.6,6.4, 1.6,1.6]], "hint": "Selects the edges around the selected faces."},
	"mesh_corners": {"label": "Select corner edges", "icon": [["l", 1,2.6, 4,1, 7,2.6, 7,5.8, 4,7.4, 1,5.8, 1,2.6], ["l", 1,2.6, 4,4.2, 7,2.6], ["l", 4,4.2, 4,7.4], ["d", 4,4.2]], "hint": "Selects all edges where the surface has a corner."},
	"mesh_ball": {"label": "Select with ball", "icon": [["c", 4,4,2.8], ["d", 3,3.4], ["d", 5,3.4], ["d", 4,5.2]], "hint": "Selects all elements that a ball at the pointer touches."},
	"mesh_grow": {"label": "Select more", "icon": [["c", 4,4,1.4], ["c", 4,4,3.2], ["l", 4,3.2, 4,4.8], ["l", 3.2,4, 4.8,4]], "hint": "Adds the adjacent elements to the selection."},
	"mesh_shrink": {"label": "Select less", "icon": [["c", 4,4,1.4], ["c", 4,4,3.2], ["l", 3.2,4, 4.8,4]], "hint": "Removes the elements at the limit of the selection."},
	"mesh_linked": {"label": "Select connected", "icon": [["c", 2.6,4,1.8], ["c", 5.4,4,1.8]], "hint": "Selects all elements that connect to the selection."},
	"mesh_invert": {"label": "Invert selection", "icon": [["l", 1,1, 7,1, 7,7, 1,7, 1,1], ["l", 1,7, 7,1], ["d", 5.4,5.4]], "hint": "Selects the other elements in place of the selected ones."},
	"mesh_extrude": {"label": "Extrude", "icon": [["l", 1,5.4, 4,4, 7,5.4, 4,6.8, 1,5.4], ["l", 4,5.4, 4,0.8], ["l", 2.8,2, 4,0.8, 5.2,2]], "hint": "Pulls the selected faces or edges out of the mesh."},
	"mesh_inset": {"label": "Inset", "icon": [["l", 1,1, 7,1, 7,7, 1,7, 1,1], ["l", 2.6,2.6, 5.4,2.6, 5.4,5.4, 2.6,5.4, 2.6,2.6], ["l", 1,1, 2.6,2.6], ["l", 7,7, 5.4,5.4]], "hint": "Makes a smaller face in each selected face."},
	"mesh_bevel": {"label": "Bevel", "icon": [["l", 1,7, 1,3.6, 3.6,1, 7,1], ["l", 2.6,7, 2.6,4.4, 4.4,2.6, 7,2.6]], "hint": "Makes flat faces at the selected edges."},
	"mesh_divide": {"label": "Divide", "icon": [["l", 1,1, 7,1, 7,7, 1,7, 1,1], ["l", 4,1, 4,7], ["l", 1,4, 7,4]], "hint": "Divides each selected edge and face into smaller ones."},
	"mesh_loop_cut": {"label": "Loop cut", "icon": [["l", 1,2.6, 4,1, 7,2.6, 7,5.8, 4,7.4, 1,5.8, 1,2.6], ["l", 1,4.2, 4,5.8, 7,4.2], ["d", 1,4.2], ["d", 4,5.8], ["d", 7,4.2]], "hint": "Cuts a band of faces around the mesh."},
	"mesh_plane": {"label": "Cut with plane", "icon": [["l", 1.6,2, 6.4,2, 6.4,7, 1.6,7, 1.6,2], ["l", 0.6,6, 7.4,2.8]], "hint": "Cuts the mesh along a plane."},
	"mesh_knife": {"label": "Knife", "icon": [["l", 1,7, 5.6,2.4, 7,1, 7,3.2, 4,5.4, 2.8,5.2], ["d", 1,7]], "hint": "Cuts faces from point to point, where you pull the trigger."},
	"mesh_poke": {"label": "Point in face", "icon": [["l", 1,1, 7,1, 7,7, 1,7, 1,1], ["l", 1,1, 7,7], ["l", 1,7, 7,1], ["d", 4,4]], "hint": "Adds a point in the middle of each selected face."},
	"mesh_triangles": {"label": "Make triangles", "icon": [["l", 1,1, 7,1, 7,7, 1,7, 1,1], ["l", 1,7, 7,1]], "hint": "Divides the selected faces, or all faces, into triangles."},
	"mesh_connect": {"label": "Connect points", "icon": [["l", 1,1, 7,1, 7,7, 1,7, 1,1], ["l", 1,7, 7,1], ["d", 1,7], ["d", 7,1]], "hint": "Makes edges between the selected points."},
	"mesh_add_point": {"label": "Add points", "icon": [["l", 1,6.6, 4,5, 7,6.6], ["d", 4,5], ["l", 4,0.8, 4,3.2], ["l", 2.8,2, 5.2,2]], "hint": "Adds a point on an edge or a face."},
	"mesh_fill": {"label": "Fill", "icon": [["l", 1,1.6, 7,1.6, 6,6.6, 2,6.6, 1,1.6], ["l", 2.4,3, 3.6,5.4], ["l", 4,2.6, 5,5.4]], "hint": "Makes a face between the selected points or edges."},
	"mesh_bridge": {"label": "Bridge", "icon": [["l", 1,1.4, 1,6.6], ["l", 7,1.4, 7,6.6], ["l", 1,2.4, 7,2.4], ["l", 1,5.6, 7,5.6]], "hint": "Connects two faces or two holes with new faces."},
	"mesh_merge": {"label": "Merge", "icon": [["d", 4,4], ["l", 1,1, 3,3], ["l", 7,1, 5,3], ["l", 1,7, 3,5], ["l", 7,7, 5,5]], "hint": "Joins the selected elements into one point."},
	"mesh_dissolve": {"label": "Dissolve", "icon": [["l", 1,1, 7,1, 7,7, 1,7, 1,1], ["l", 4,1.6, 4,2.4], ["l", 4,3.6, 4,4.4], ["l", 4,5.6, 4,6.4]], "hint": "Removes the selected elements, but keeps the surface."},
	"mesh_delete": {"label": "Delete elements", "icon": [["l", 1.5,2, 6.5,2], ["l", 2.2,2, 2.7,7.2, 5.3,7.2, 5.8,2], ["l", 3.2,2, 3.2,1, 4.8,1, 4.8,2]], "hint": "Removes the selected elements and leaves a hole."},
	"mesh_turn": {"label": "Turn elements", "icon": [["a", 4,4,3, -60,210], ["l", 5.6,3, 5.4,1.2, 7.2,1.2], ["d", 4,4]], "hint": "Turns the selected elements."},
	"mesh_scale": {"label": "Scale elements", "icon": [["l", 1,4.4, 3.6,4.4, 3.6,7, 1,7, 1,4.4], ["l", 1,3, 1,1, 7,1, 7,7, 5,7], ["l", 3.8,4.2, 6,2]], "hint": "Makes the selected elements larger or smaller."},
	"mesh_move": {"label": "Move by distance", "icon": [["d", 1.4,4], ["l", 1.4,4, 7.2,4], ["l", 6,2.8, 7.2,4, 6,5.2], ["l", 1.4,1.4, 1.4,2.6], ["l", 7.2,1.4, 7.2,2.6]], "hint": "Moves the selected elements by a distance that you type."},
	"mesh_copy": {"label": "Copy elements", "icon": [["l", 1,3.4, 4.6,3.4, 4.6,7, 1,7, 1,3.4], ["l", 3.2,2.2, 3.2,1, 7,1, 7,4.8, 5.8,4.8]], "hint": "Makes a copy of the selected elements."},
	"mesh_slide": {"label": "Slide", "icon": [["l", 1.4,0.8, 1.4,7.2], ["l", 6.6,0.8, 6.6,7.2], ["l", 1.4,5.6, 6.6,5.6], ["l", 4,4.8, 4,1.4], ["l", 3,2.4, 4,1.4, 5,2.4]], "hint": "Moves points or edges along the adjacent edges."},
	"mesh_circle": {"label": "Make circle", "icon": [["c", 4,4,3], ["d", 7,4], ["d", 1,4], ["d", 4,1], ["d", 4,7]], "hint": "Puts the border of the selection on a circle."},
	"mesh_flatten": {"label": "Make flat", "icon": [["l", 0.8,5, 7.2,5], ["l", 1.4,2.6, 1.4,4], ["l", 4,1, 4,4], ["l", 6.6,2, 6.6,4]], "hint": "Moves the selected points to one flat plane."},
	"mesh_relax": {"label": "Relax", "icon": [["l", 0.8,3, 2.4,1.4, 4,3, 5.6,1.4, 7.2,3], ["l", 0.8,6.2, 2.4,5.6, 4,6.2, 5.6,5.6, 7.2,6.2]], "hint": "Makes the distances between the selected points more equal."},
	"mesh_soft": {"label": "Soft movement", "icon": [["l", 0.8,6.6, 2,6.2, 3,4, 4,1.6, 5,4, 6,6.2, 7.2,6.6], ["d", 4,1.6]], "hint": "Also moves the points near the selection, but less."},
	"mesh_mirror": {"label": "Mirror edits", "icon": [["l", 4,0.8, 4,2], ["l", 4,3, 4,5], ["l", 4,6, 4,7.2], ["l", 2.8,2, 0.8,6, 2.8,6, 2.8,2], ["l", 5.2,2, 7.2,6, 5.2,6, 5.2,2]], "hint": "Makes each change on the two sides at the same time."},
	"mesh_symmetry": {"label": "Copy to other side", "icon": [["l", 4,0.8, 4,7.2], ["l", 3,2, 0.8,6, 3,6, 3,2], ["l", 5,4, 7,4], ["l", 6.2,3.2, 7,4, 6.2,4.8]], "hint": "Copies one side of the mesh to the other side."},
	"mesh_smooth": {"label": "Smooth surface", "icon": [["l", 1,1, 7,1, 7,7, 1,7, 1,1], ["c", 4,4,2.7]], "hint": "Calculates a round surface from the points of the mesh."},
	"mesh_sharp": {"label": "Sharp edge", "icon": [["l", 1,7, 1,1, 7,1], ["a", 7,7,4, 180,270], ["d", 1,1]], "hint": "Keeps the selected edges sharp in the smooth surface."},
	"mesh_close": {"label": "Close holes", "icon": [["l", 1,1, 7,1, 7,7, 1,7, 1,1], ["c", 4,4,1.8], ["l", 2.8,5.2, 5.2,2.8]], "hint": "Fills the holes of the mesh with faces."},
	"mesh_open": {"label": "Show open edges", "icon": [["l", 1,5, 1,7, 7,7, 7,1, 5,1], ["l", 1,5, 5,1], ["d", 1,5], ["d", 5,1]], "hint": "Selects the edges that prevent a solid."},
	"mesh_outside": {"label": "Outside", "icon": [["c", 4,4,1.6], ["l", 4,1.6, 4,0.6], ["l", 4,6.4, 4,7.4], ["l", 1.6,4, 0.6,4], ["l", 6.4,4, 7.4,4]], "hint": "Turns all faces to the correct side."},
	"mesh_flip": {"label": "Turn faces over", "icon": [["l", 0.8,4, 7.2,4], ["l", 2.4,3, 2.4,0.8], ["l", 1.6,1.6, 2.4,0.8, 3.2,1.6], ["l", 5.6,5, 5.6,7.2], ["l", 4.8,6.4, 5.6,7.2, 6.4,6.4]], "hint": "Turns the selected faces over."},
	"mesh_weld": {"label": "Join near points", "icon": [["d", 3.2,4], ["d", 4.8,4], ["l", 0.8,4, 2.2,4], ["l", 5.8,4, 7.2,4], ["c", 4,4,2.2]], "hint": "Joins the points that are very near each other."},
	"mesh_quads": {"label": "Join triangles", "icon": [["l", 1,1, 7,1, 7,7, 1,7, 1,1], ["l", 1.8,6.2, 2.8,5.2], ["l", 3.6,4.4, 4.4,3.6], ["l", 5.2,2.8, 6.2,1.8]], "hint": "Joins triangles in pairs, so that the mesh has fewer edges."},
	"mesh_reduce": {"label": "Fewer faces", "icon": [["l", 0.8,1, 3.4,1, 3.4,3.6, 0.8,3.6, 0.8,1], ["l", 2.1,1, 2.1,3.6], ["l", 0.8,2.3, 3.4,2.3], ["l", 4.4,4.4, 7.2,4.4, 7.2,7.2, 4.4,7.2, 4.4,4.4]], "hint": "Makes the same shape with fewer faces."},
	"mesh_spin": {"label": "Spin", "icon": [["l", 4,0.6, 4,7.4], ["l", 5.4,2.4, 7.2,2.4, 7.2,5.6, 5.4,5.6, 5.4,2.4], ["a", 4,4,3, 120,240]], "hint": "Turns faces or edges about an axis and fills their way."},
	"mesh_thick": {"label": "Thicken", "icon": [["l", 0.8,3, 7.2,3], ["l", 0.8,5, 7.2,5], ["l", 4,0.6, 4,2.2], ["l", 4,7.4, 4,5.8]], "hint": "Makes a plate from a surface, or walls from a closed mesh."},
	"mesh_wire": {"label": "Wire frame", "icon": [["l", 1,1, 7,1, 7,7, 1,7, 1,1], ["l", 1,1, 7,7], ["l", 1,7, 7,1], ["l", 2,1.6, 6,1.6], ["l", 2,6.4, 6,6.4]], "hint": "Makes bars at the edges, and openings in the faces."},
	"mesh_grid": {"label": "Fill with grid", "icon": [["l", 1,1, 7,1, 7,7, 1,7, 1,1], ["l", 3,1, 3,7], ["l", 5,1, 5,7], ["l", 1,3, 7,3], ["l", 1,5, 7,5]], "hint": "Fills a hole or a face with faces that have four corners."},
	"mesh_rip": {"label": "Rip", "icon": [["l", 1,1, 3.4,3, 2.6,5, 3.4,7], ["l", 7,1, 4.6,3, 5.4,5, 4.6,7], ["l", 1,1, 7,1]], "hint": "Opens the mesh along the selected edges."},
	"mesh_separate": {"label": "Separate", "icon": [["l", 0.8,2, 3.2,2, 3.2,6, 0.8,6, 0.8,2], ["l", 4.8,2, 7.2,2, 7.2,6, 4.8,6, 4.8,2]], "hint": "Makes a new mesh from the selected faces."},
	"mesh_bend": {"label": "Bend", "icon": [["a", 7,7,5.6, 180,270], ["a", 7,7,3.4, 180,270]], "hint": "Bends the selection along one direction."},
	"mesh_twist": {"label": "Twist", "icon": [["l", 2,1, 6,3, 2,5, 6,7], ["l", 6,1, 2,3, 6,5, 2,7]], "hint": "Turns one end of the selection about its length."},
	"mesh_taper": {"label": "Taper", "icon": [["l", 1,7, 2.8,1, 5.2,1, 7,7, 1,7]], "hint": "Makes one end of the selection smaller or larger."},
	"mesh_lean": {"label": "Lean", "icon": [["l", 1,7, 3.4,1, 7,1, 4.6,7, 1,7]], "hint": "Moves one end of the selection to the side."},
	"mesh_to_ball": {"label": "Make ball", "icon": [["c", 4,4,3], ["a", 4,4,1.4, 0,360], ["l", 1,4, 7,4]], "hint": "Moves the selected points to a ball."},
	"mesh_similar": {"label": "Select similar", "icon": [["l", 0.8,0.8, 3.2,0.8, 3.2,3.2, 0.8,3.2, 0.8,0.8], ["l", 4.8,4.8, 7.2,4.8, 7.2,7.2, 4.8,7.2, 4.8,4.8], ["d", 2,2], ["d", 6,6]], "hint": "Selects all elements with a similar size."},
	"mesh_second": {"label": "Select every second", "icon": [["d", 1.2,4], ["c", 3,4,0.5], ["d", 4.8,4], ["c", 6.6,4,0.5]], "hint": "Keeps every second element of the selection."},
	"mesh_hide": {"label": "Hide elements", "icon": [["a", 4,7,5, 220,320], ["a", 4,1,5, 40,140], ["l", 1.4,7, 6.6,1]], "hint": "Hides the selected faces until you show them again."},
	"mesh_hide_others": {"label": "Hide others", "icon": [["a", 4,7,5, 220,320], ["a", 4,1,5, 40,140], ["d", 4,4], ["l", 0.8,0.8, 2,2], ["l", 7.2,0.8, 6,2]], "hint": "Shows only the selected faces."},
	"mesh_show": {"label": "Show hidden", "icon": [["a", 4,7,5, 220,320], ["a", 4,1,5, 40,140], ["c", 4,4,1.1]], "hint": "Shows all hidden faces again."},
	"mesh_part": {"label": "Show other solids", "icon": [["l", 1,2.6, 4,1, 7,2.6, 7,5.8, 4,7.4, 1,5.8, 1,2.6], ["l", 1,2.6, 4,4.2, 7,2.6], ["l", 4,4.2, 4,7.4]], "hint": "Hides or shows the solids of the part while you edit."},
	"mesh_done": {"label": "Finish mesh", "icon": [["l", 1,4.4, 3.2,6.6, 7,1.6]], "hint": "Ends the mesh mode. The part keeps the mesh."},
}
const NAME := "mesh"
const END := "mesh_done"
## More commands of the app that operate in this mode. A mesh is a feature, so its changes are steps of the part.
const ALSO := ["save", "save_as", "undo", "redo", "history"]
const WHEEL := [
	"mesh_extrude",
	["Shape", "mesh_inset", ["mesh_inset", "mesh_bevel", "mesh_divide", ["Build", "mesh_bridge", ["mesh_bridge", "mesh_spin", "mesh_thick", "mesh_wire"]], ["Fill", "mesh_fill", ["mesh_fill", "mesh_grid"]], "mesh_merge", "mesh_dissolve", "mesh_connect"]],
	["Cut", "mesh_loop_cut", ["mesh_loop_cut", "mesh_knife", "mesh_plane", "mesh_poke", "mesh_add_point", ["Split", "mesh_rip", ["mesh_rip", "mesh_separate", "mesh_triangles"]]]],
	["Move", "mesh_turn", ["mesh_turn", "mesh_scale", "mesh_move", "mesh_copy", "mesh_soft", ["Align", "mesh_flatten", ["mesh_flatten", "mesh_to_ball", "mesh_circle", "mesh_relax"]], ["Form", "mesh_bend", ["mesh_bend", "mesh_twist", "mesh_taper", "mesh_lean"]], "mesh_slide"]],
	"mesh_done",
	["Surface", "mesh_smooth", ["mesh_smooth", "mesh_sharp", "mesh_mirror", "mesh_symmetry", ["Repair", "mesh_close", ["mesh_close", "mesh_open", "mesh_outside", "mesh_flip", "mesh_weld", "mesh_quads", "mesh_reduce"]], ["View", "mesh_part", ["mesh_part", "mesh_hide", "mesh_hide_others", "mesh_show"]]]],
	"mesh_delete",
	["Select", "mesh_face", [["Type", "mesh_face", ["mesh_point", "mesh_edge", "mesh_face"]], "mesh_all", "mesh_loop", "mesh_ring", "mesh_linked", "mesh_grow", "mesh_shrink", ["More", "mesh_path", ["mesh_invert", "mesh_path", "mesh_flat_area", "mesh_border", "mesh_corners", "mesh_ball", "mesh_similar", "mesh_second"]]]],
]
## More words that a user can say in the mesh mode.
const SPOKEN := {
	"vertices": "mesh_point",
	"point": "mesh_point",
	"edge": "mesh_edge",
	"face": "mesh_face",
	"polygons": "mesh_face",
	"loop": "mesh_loop",
	"ring": "mesh_ring",
	"pull": "mesh_extrude",
	"push pull": "mesh_extrude",
	"chamfer": "mesh_bevel",
	"round edge": "mesh_bevel",
	"round bevel": "mesh_bevel",
	"lathe": "mesh_spin",
	"revolve": "mesh_spin",
	"screw": "mesh_spin",
	"make thick": "mesh_thick",
	"make walls": "mesh_thick",
	"solidify": "mesh_thick",
	"wireframe": "mesh_wire",
	"grid": "mesh_grid",
	"grid fill": "mesh_grid",
	"split edges": "mesh_rip",
	"detach": "mesh_separate",
	"shear": "mesh_lean",
	"to sphere": "mesh_to_ball",
	"make round ball": "mesh_to_ball",
	"similar": "mesh_similar",
	"every second": "mesh_second",
	"checker": "mesh_second",
	"hide": "mesh_hide",
	"only these": "mesh_hide_others",
	"isolate": "mesh_hide_others",
	"show all": "mesh_show",
	"unhide": "mesh_show",
	"subdivide": "mesh_divide",
	"edge loop": "mesh_loop_cut",
	"slice": "mesh_plane",
	"cut": "mesh_plane",
	"cut by hand": "mesh_knife",
	"cut from point to point": "mesh_knife",
	"poke": "mesh_poke",
	"add middle point": "mesh_poke",
	"triangulate": "mesh_triangles",
	"edge slide": "mesh_slide",
	"vertex slide": "mesh_slide",
	"slide edge": "mesh_slide",
	"slide points": "mesh_slide",
	"circle": "mesh_circle",
	"make round": "mesh_circle",
	"path": "mesh_path",
	"shortest path": "mesh_path",
	"flat area": "mesh_flat_area",
	"border": "mesh_border",
	"corner edges": "mesh_corners",
	"select sharp edges": "mesh_corners",
	"ball": "mesh_ball",
	"circle select": "mesh_ball",
	"select loop of points": "mesh_loop",
	"connect": "mesh_connect",
	"add point": "mesh_add_point",
	"new point": "mesh_add_point",
	"make face": "mesh_fill",
	"new face": "mesh_fill",
	"collapse": "mesh_merge",
	"delete": "mesh_delete",
	"remove": "mesh_delete",
	"turn": "mesh_turn",
	"rotate": "mesh_turn",
	"scale": "mesh_scale",
	"resize": "mesh_scale",
	"move": "mesh_move",
	"duplicate": "mesh_copy",
	"copy": "mesh_copy",
	"flat": "mesh_flatten",
	"proportional editing": "mesh_soft",
	"soft": "mesh_soft",
	"mirror": "mesh_mirror",
	"symmetry": "mesh_mirror",
	"smooth": "mesh_smooth",
	"round surface": "mesh_smooth",
	"sharp": "mesh_sharp",
	"crease": "mesh_sharp",
	"close mesh": "mesh_close",
	"fill holes": "mesh_close",
	"find holes": "mesh_open",
	"weld": "mesh_weld",
	"simplify": "mesh_reduce",
	"finish": "mesh_done",
	"done": "mesh_done",
}
## These tools show their result while the hand moves. The trigger accepts it.
const PULL := ["mesh_extrude", "mesh_inset", "mesh_bevel", "mesh_turn", "mesh_scale", "mesh_slide", "mesh_thick", "mesh_wire", "mesh_bend", "mesh_twist", "mesh_taper", "mesh_lean", "mesh_to_ball"]
## These tools of PULL change the form of the selection. The command of VrMesh is "deform".
const FORMS := {"mesh_bend": "bend", "mesh_twist": "twist", "mesh_taper": "taper", "mesh_lean": "lean", "mesh_to_ball": "ball"}
## The commands of VrMesh that have a distance
const DISTANCES := {"mesh_extrude": "extrude", "mesh_inset": "inset", "mesh_bevel": "bevel", "mesh_thick": "thicken", "mesh_wire": "wire.frame"}
## These tools make their change immediately: the command of VrMesh.
const NOW := {"mesh_divide": "divide", "mesh_bridge": "bridge", "mesh_merge": "merge", "mesh_dissolve": "dissolve", "mesh_connect": "connect", "mesh_delete": "delete", "mesh_flatten": "flatten", "mesh_relax": "relax", "mesh_flip": "flip", "mesh_poke": "poke", "mesh_triangles": "split.triangles", "mesh_rip": "rip", "mesh_grid": "fill.grid"}
const CHOOSE := {"mesh_loop": "loop", "mesh_ring": "ring", "mesh_grow": "grow", "mesh_shrink": "shrink", "mesh_linked": "linked", "mesh_invert": "invert", "mesh_path": "path", "mesh_flat_area": "flat", "mesh_border": "border", "mesh_corners": "corners", "mesh_similar": "similar", "mesh_second": "second"}
const KINDS := ["point", "edge", "face"]
const AXES := [Vector3.ZERO, Vector3.RIGHT, Vector3.UP, Vector3.BACK]
const AXIS_COLORS := [Color("ffb22e"), Color("f25a5a"), Color("66d966"), Color("5a8cff"), Color("ffb22e")]
const AXIS_NAMES := ["free", "only X", "only Y", "only Z", "straight out"]
const MIRRORS := ["X", "Y", "Z"]
const SHAPES := {"Box": "box", "Cylinder": "cylinder", "Ball": "ball", "Cone": "cone", "Ring": "torus"}
const START := 0.01            # The hand must move this distance, in metres at the element, before a click becomes a pull.
const DOUBLE := 450            # Milliseconds. A second click on the same element in this time selects its loop.
const COPY_MOST := 6000        # Triangles of a copied solid. With more, each change is slow.
const C_FACE := Color("9fb4c8")
const C_LINE := Color("202c3a")
const C_OPEN := Color("ff4b3e")
const C_SHARP := Color("6fd3ff")

var ui: Node
var active := false
var feature := 0               # The mesh feature that the user edits
var tool := "mesh_select"
var node: RefCounted           # VrMesh
var root: Node3D               # The pictures, in millimetres. It is a child of the model.
var state := {}
var smooth := 0
var mirror := -1               # 0 to 2: each change also occurs on the other side of this axis.
var soft := 0.0                # Radius of the soft movement, in millimetres. 0: off
var show_part := true
var reach := 0.25
var hover := {}                # The element below the pointer
var axis := 0                  # Refer to AXIS_NAMES.
var each := false              # Extrude and inset: each face separately
var cuts := 1
var rounds := 1                # Bevel: the number of steps. 2 or more: round
var other := false             # Bend and lean: to the other side direction
var again := "mesh_extrude"    # The tool that A starts
var can_undo: bool:
	get: return ui.state.get("can_undo", false)
var can_redo: bool:
	get: return ui.state.get("can_redo", false)

var _id := -1                  # Number of the mesh data. If the core has a different number, the editor reads it again.
var _faces: MeshInstance3D
var _lines: MeshInstance3D
var _points: MeshInstance3D
var _over := ArrayMesh.new()
var _glass: StandardMaterial3D # For the solid that the mesh changes
var _old := true               # Draw the mesh again.
var _press := {}               # The start of a trigger pull: {hit, tip, paint}
var _drag := {}                # A movement of the selection: {from, reach}
var _pull := {}                # A tool of PULL: {tip, turn, middle, normal, value, good}
var _last := {}                # The last click: {key, time, mode}
var _from := -1                # Knife: the point where the next cut starts, or -1
var _from_at := Vector3.ZERO
var _ball := 0.0               # Radius of the ball that selects, in millimetres
var _preview: Array = []       # Lines of the loop cut
var _preview_for: Array = []
var _slow := SlowHand.new()
var _tip := Vector3.ZERO
var _bad := ""
var _sending := false

static func available() -> bool:
	return ClassDB.class_exists("VrMesh")

func setup() -> void:
	if node != null or not available():
		return
	node = ClassDB.instantiate("VrMesh")
	AppLog.watch(node, "mesh")
	root = Node3D.new()
	root.name = "MeshEditor"
	ui.model.add_child(root)
	var skin := StandardMaterial3D.new()
	skin.vertex_color_use_as_albedo = true
	skin.roughness = 0.6
	skin.cull_mode = BaseMaterial3D.CULL_DISABLED
	_faces = _part(skin)
	for dot: bool in [false, true]:
		var m := ShaderMaterial.new()
		m.shader = load("res://mesh/lines.gdshader")
		m.set_shader_parameter("is_point", dot)
		m.set_shader_parameter("width", 0.007 if dot else 0.0013)
		if dot:
			_points = _part(m)
		else:
			_lines = _part(m)
	_part(U.flat_material(true, 6)).mesh = _over
	_glass = StandardMaterial3D.new()
	_glass.albedo_color = Color(0.62, 0.7, 0.78, 0.25)
	_glass.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	root.visible = false

func _part(m: Material) -> MeshInstance3D:
	var n := MeshInstance3D.new()
	n.material_override = m
	n.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	root.add_child(n)
	return n

# --- Start and end ---

## A new mesh with a simple shape.
func start(shape: String, size: float) -> bool:
	if not _library():
		return false
	var b: AABB = ui.part.bounds()
	var at := Vector3(0, 0, size * 0.5)
	if not ui.part.bodies.is_empty():   # At the side of the other solids
		at = Vector3(b.end.x + size, b.get_center().y, b.position.z + size * 0.5)
	return _make({"cmd": "shape", "shape": shape, "size": size, "height": size if shape != "torus" else size * 0.3, "at": at}, {"op": "new"})

## A mesh that takes the place of a solid. The history keeps the features of the solid.
func start_from(body: int) -> bool:
	if not _library():
		return false
	var t: PackedVector3Array = ui.cad.face_triangles(body, 0)
	if not _make({"cmd": "triangles", "triangles": t, "join": "flat", "most": COPY_MOST}, {"op": "replace", "body": body}):
		return false
	var fewer := " It has fewer triangles than the solid, so small details can be different." if t.size() / 3 > COPY_MOST else ""
	ui.toast("The mesh is in the place of the solid.%s To get the exact solid back, hide the mesh in the history." % fewer)
	return true

## A mesh from triangles, for example from clay.
func start_with(triangles: PackedVector3Array) -> bool:
	return _library() and _make({"cmd": "triangles", "triangles": triangles, "join": "quads", "most": COPY_MOST}, {"op": "new"})

## The triangles of a file that is not a solid take the place of its import. mesh: the result of mesh.read.
func start_file(id: int, name_: String, mesh: Dictionary) -> bool:
	if not _library():
		return false
	ui.exec({"cmd": "group.begin", "name": "Repair the mesh"})
	var r: Dictionary = ui.exec({"cmd": "feature.delete", "feature": id})
	if r.get("ok", false):
		r = ui.exec({"cmd": "feature.add", "type": "mesh", "op": "new", "mesh": mesh})
		if r.get("ok", false):
			ui.exec({"cmd": "feature.rename", "feature": r["feature"], "name": name_}, true)
	ui.exec({"cmd": "group.end" if r.get("ok", false) else "group.cancel"}, true)
	if not r.get("ok", false) or not edit(int(r["feature"])):
		return false
	if mesh.get("fewer", false):
		ui.toast("The mesh has fewer triangles than the file, so small details can be different.")
	return true

func _library() -> bool:
	setup()
	if node == null:
		ui.toast("This version of the app cannot edit meshes.", true)
	return node != null

func _make(shape: Dictionary, how: Dictionary) -> bool:
	if active:
		finish()
	var r: Dictionary = node.call("exec", shape)
	if not r.get("ok", false):
		ui.toast(str(r.get("error", "")), true)
		return false
	r = ui.exec({"cmd": "feature.add", "type": "mesh", "mesh": node.call("exec", {"cmd": "get"})}.merged(how))
	return r.get("ok", false) and edit(int(r["feature"]))

## Opens the mode for a mesh feature.
func edit(id: int) -> bool:
	if not _library():
		return false
	if active:
		finish()
	feature = id
	_id = -1
	if ui._feature(id).get("type") != "mesh":
		ui.toast("Select a mesh first.", true)
		return false
	active = true
	tool = "mesh_select"
	mirror = -1   # These are for the last mesh.
	soft = 0.0
	show_part = true
	node.call("exec", {"cmd": "show"})
	node.call("exec", {"cmd": "select.clear"})
	load_state()
	if not active:
		return false
	root.visible = true
	ui.fit()
	return true

## Stops the mode. The part already has all changes.
func finish() -> void:
	if not active:
		return
	stop()
	active = false
	root.visible = false
	hover = {}
	for id: int in ui.part.bodies:
		ui.part.display._paint(id)
	ui.show_info(null, "", "")

## The document changed: an edit, Undo, Redo or a different part.
func load_state() -> void:
	if not active or _sending:
		return
	var f: Dictionary = ui._feature(feature)
	if f.get("type") != "mesh" or ui.active != 0:
		finish()
		return
	smooth = int(f.get("smooth", 0))
	_old = true
	if int(f["mesh_id"]) == _id:
		return
	stop()
	var r: Dictionary = ui.cad.exec({"cmd": "mesh.get", "feature": feature})
	if r.get("ok", false) and node.call("exec", {"cmd": "set", "mesh": r}).get("ok", false):
		_id = int(f["mesh_id"])
		_changed()
	else:
		finish()

## Gives the mesh to the core. This is one step for Undo.
func _send(name_: String) -> void:
	_sending = true
	ui.exec({"cmd": "group.begin", "name": name_}, true)
	var r: Dictionary = ui.exec({"cmd": "feature.edit", "feature": feature, "mesh": node.call("exec", {"cmd": "get"})})
	ui.exec({"cmd": "group.end"}, true)
	_sending = false
	if r.get("ok", false):
		_id = int(ui._feature(feature).get("mesh_id", -1))
	else:
		_id = -1
		load_state()
	_changed()

func _changed() -> void:
	state = node.call("get_state")
	_old = true
	hover = {}
	_preview_for = []

## Stops the tool that operates now, without a change.
func stop() -> void:
	if not _pull.is_empty() or not _drag.is_empty():
		node.call("exec", {"cmd": "back"})
		_changed()
	_pull = {}
	_drag = {}
	_press = {}
	_last = {}
	_from = -1
	_bad = ""
	tool = "mesh_select"

# --- Commands ---

static func phrases() -> Dictionary:
	var out := {}
	for id: String in LIST:
		out[(LIST[id]["label"] as String).to_lower()] = id
	out.merge(SPOKEN, true)
	return out

func undo() -> bool:
	stop()
	return ui.exec({"cmd": "undo"}).get("ok", false)

func redo() -> bool:
	stop()
	return ui.exec({"cmd": "redo"}).get("ok", false)

func bounds() -> AABB:
	return state.get("box", AABB(Vector3.ONE * -10.0, Vector3.ONE * 20.0))

func _count() -> int:
	return int(state.get("selected", 0))

func can(id: String) -> bool:
	var n := _count()
	var kind: String = state.get("kind", "face")
	match id:
		"mesh_extrude", "mesh_delete", "mesh_grow", "mesh_shrink", "mesh_linked", "mesh_copy", "mesh_move", "mesh_flatten", "mesh_relax", "mesh_divide", "mesh_turn", "mesh_scale", "mesh_dissolve", "mesh_merge", "mesh_circle", "mesh_similar", "mesh_hide", "mesh_hide_others":
			return n > 0 and not (id == "mesh_divide" and kind == "point") and not (id == "mesh_extrude" and kind == "point")
		"mesh_inset", "mesh_flip", "mesh_poke", "mesh_flat_area", "mesh_border":
			return n > 0 and kind == "face"
		"mesh_slide":
			return n > 0 and kind != "face"
		"mesh_separate":
			return n > 0 and n < int(state.get("faces", 0)) and kind == "face"
		"mesh_spin":
			return n > 0 and kind != "point"
		"mesh_rip":
			return n > (0 if kind == "face" else 1)
		"mesh_grid":
			return n == 1 if kind == "face" else n > 3
		"mesh_bend", "mesh_twist", "mesh_taper", "mesh_lean", "mesh_to_ball":
			return n > (1 if kind == "point" else 0)
		"mesh_second":
			return n > 2
		"mesh_show":
			return int(state.get("hidden", 0)) > 0
		"mesh_path":
			return n > 1
		"mesh_bevel":
			return n > 0 and kind != "point"
		"mesh_loop", "mesh_sharp":
			return (n > 1 if kind == "point" else n > 0) if id == "mesh_loop" else n > 0 and kind == "edge"
		"mesh_ring":
			return n > 0 and kind == "edge"
		"mesh_bridge":
			return n > 1 and kind != "point"
		"mesh_connect":
			return n > 1 and kind == "point"
		"mesh_fill":
			return n > 1 and kind != "face"
		"mesh_close", "mesh_open":
			return int(state.get("open", 0)) > 0
		"mesh_part":
			return ui.part.bodies.size() > 0
	return LIST.has(id)

func action(id: String) -> void:
	var was := tool
	stop()
	if not can(id):
		ui.toast(need(id), true)
		return
	if id in PULL or id in ["mesh_divide", "mesh_dissolve", "mesh_merge", "mesh_connect", "mesh_loop_cut", "mesh_poke"]:
		again = id
	if id in PULL:
		_begin(id)
	elif NOW.has(id):
		_do({"cmd": NOW[id]}, LIST[id]["label"])
	elif CHOOSE.has(id):
		_choose({"cmd": "select." + CHOOSE[id]})
	else:
		match id:
			"mesh_point", "mesh_edge", "mesh_face":
				_kind(id.trim_prefix("mesh_"))
			"mesh_all":   # A second push selects nothing.
				var all: int = {"point": state["points"], "face": state["faces"]}.get(state["kind"], -1)
				var before := _count()
				_choose({"cmd": "select.all"})
				if before > 0 and (before == all or before == _count()):
					_choose({"cmd": "select.clear"})
			"mesh_open":
				_choose({"cmd": "select.open"})
				ui.toast("%d open edges. Select Close holes, or Fill for one hole." % _count())
			"mesh_loop_cut", "mesh_plane", "mesh_add_point", "mesh_knife", "mesh_ball", "mesh_spin":
				if was != id:
					tool = id
				if id == "mesh_ball" and _ball <= 0.0:
					_ball = maxf(0.5, bounds().get_longest_axis_size() * 0.15)
				if id == "mesh_add_point":
					_kind("point")
			"mesh_fill":
				_do({"cmd": "fill", "view": (_local(ui.eye()) - bounds().get_center()).normalized()}, "Fill")
			"mesh_close":
				var r := _do({"cmd": "close"}, "Close holes")
				if r.get("ok", false):
					ui.toast("%d holes closed." % int(r["count"]) if int(r["count"]) != 1 else "1 hole closed.")
			"mesh_hide", "mesh_hide_others":
				_choose({"cmd": "hide", "others": id == "mesh_hide_others"})
				if int(state.get("hidden", 0)) > 0:
					ui.toast("%d faces are hidden. They stay in the mesh. Select Show hidden to see them again." % int(state["hidden"]))
			"mesh_show":
				_choose({"cmd": "show"})
			"mesh_separate":
				_separate()
			"mesh_outside":
				_do({"cmd": "outward"}, "Outside")
			"mesh_quads":
				_do({"cmd": "join.quads"}, "Join triangles")
			"mesh_copy":
				if _do({"cmd": "duplicate"}, "Copy elements").get("ok", false):
					ui.toast("The copy is selected. Pull it to its position.")
			"mesh_circle":
				var q: Dictionary = node.call("exec", {"cmd": "circle.radius"})
				if q.get("ok", false):
					_ask("Radius of the circle", U.num(float(q["value"]), 2), func(v: float) -> void: _do({"cmd": "circle", "radius": v}, LIST["mesh_circle"]["label"]))
				else:
					ui.toast(str(q["error"]) + ".", true)
			"mesh_weld":
				_ask("Largest distance between the points", U.num(maxf(0.01, bounds().get_longest_axis_size() * 0.001), 2), func(v: float) -> void:
					var r := _do({"cmd": "weld", "distance": v}, "Join near points")
					if r.get("ok", false):
						ui.toast("%d points joined." % int(r["count"])))
			"mesh_reduce":
				_ask("Largest number of triangles", str(maxi(4, int(state["triangles"]) / 2)), func(v: float) -> void: _do({"cmd": "reduce", "most": v}, "Fewer faces"), "")
			"mesh_move":
				_ask_move(0, Vector3.ZERO)
			"mesh_sharp":
				var on: bool = not node.call("exec", {"cmd": "selection"}).get("sharp", false)
				if _do({"cmd": "sharp", "on": on}, "Sharp edge").get("ok", false):
					ui.toast("The edges stay sharp in the smooth surface." if on else "The edges are smooth again.")
			"mesh_soft":
				if soft > 0.0:
					soft = 0.0
					ui.toast("Soft movement is off.")
				else:
					_ask("Radius of the soft movement", U.num(maxf(0.1, bounds().get_longest_axis_size() * 0.25), 1), func(v: float) -> void:
						soft = v
						ui.toast("The points near the selection move too. Thumbstick up or down: radius."))
			"mesh_mirror":
				mirror = mirror + 1 if mirror < 2 else -1
				ui.toast("Mirror edits is off." if mirror < 0 else "Each change also occurs on the other side of the plane %s = 0. Select again for the next axis." % MIRRORS[mirror])
			"mesh_symmetry":
				var a := maxi(mirror, 0)
				_do({"cmd": "symmetry", "axis": a, "positive": _local(ui.eye())[a] >= 0.0}, "Copy to other side")   # The side near the user stays.
			"mesh_smooth":
				var n := (smooth + 1) % 4
				var most: int = int(state["triangles"]) * 6 * int(pow(4, n - 1)) if n > 0 else 0
				if most > 20000:
					ui.toast("The mesh has too many faces for the next smooth level." if smooth == 0 else "The surface is not smooth now. The mesh has too many faces for the next level.", smooth == 0)
					n = 0
				if n != smooth:
					set_smooth(ui, feature, n)
					load_state()
					if n > 0 or most <= 20000:
						ui.toast("Smooth level %d. Select again for the next level." % n if n > 0 else "The surface is not smooth.")
			"mesh_part":
				show_part = not show_part
				ui.toast("The other solids are visible." if show_part else "Only the mesh is visible.")
			"mesh_done":
				var text := _wrong()
				finish()
				if text != "":
					ui.toast("The mesh is in the part, but it is not a solid. " + text, true)
	if not id in ["mesh_done"]:
		_old = true

## One step for Undo with a clear name
static func set_smooth(ui_: Node, id: int, level: int) -> void:
	ui_.exec({"cmd": "group.begin", "name": LIST["mesh_smooth"]["label"]}, true)
	ui_.exec({"cmd": "feature.edit", "feature": id, "smooth": level})
	ui_.exec({"cmd": "group.end"}, true)

## The reason why a tool is dim.
func need(id: String) -> String:
	if id in ["mesh_close", "mesh_open"]:
		return "The mesh has no open edges."
	if id == "mesh_part":
		return "There is no solid."
	if id in ["mesh_connect", "mesh_fill"]:
		return "Select two points or more first." if id == "mesh_connect" else "Select points or edges around the new face first."
	if id == "mesh_bridge":
		return "Select two faces, or the edges of two holes, first."
	if id == "mesh_show":
		return "No face is hidden."
	if id == "mesh_separate":
		return "Select some faces, but not all, first."
	if id == "mesh_grid":
		return "Select one face, or the edges around a hole, first."
	if id == "mesh_rip":
		return "Select a line of edges, or faces, first."
	if id == "mesh_second":
		return "Select three elements or more first."
	if id == "mesh_spin":
		return "Select faces or edges first."
	if id == "mesh_slide":
		return "Select points or edges first."
	if id == "mesh_path":
		return "Select two elements first."
	if id == "mesh_loop" and state.get("kind") == "point":
		return "Select two adjacent points first, or pull the trigger two times on a point."
	if id in ["mesh_inset", "mesh_flip", "mesh_poke", "mesh_flat_area", "mesh_border"]:
		return "Select one face or more first."
	if id in ["mesh_ring", "mesh_sharp"]:
		return "Select one edge or more first."
	if id in ["mesh_bevel", "mesh_loop", "mesh_extrude", "mesh_divide"]:
		return "Select one edge or one face first."
	return "Select one element or more first."

func _kind(k: String) -> void:
	node.call("exec", {"cmd": "kind", "kind": k})
	_changed()

func _choose(cmd: Dictionary) -> void:
	var r: Dictionary = node.call("exec", cmd)
	if not r.get("ok", false):
		ui.toast(str(r["error"]), true)
	_changed()

func _do(cmd: Dictionary, name_: String) -> Dictionary:
	cmd["mirror"] = mirror
	var r: Dictionary = node.call("exec", cmd)
	if r.get("ok", false):
		_send(name_)
	else:
		ui.toast(str(r["error"]) + ".", true)
		ui.tick(0.9, 0.12)
	return r

## The selected faces become a mesh feature of their own. This is one step for Undo.
func _separate() -> void:
	var r: Dictionary = node.call("exec", {"cmd": "separate"})
	if not r.get("ok", false):
		ui.toast(str(r["error"]) + ".", true)
		return
	_sending = true
	ui.exec({"cmd": "group.begin", "name": LIST["mesh_separate"]["label"]}, true)
	var a: Dictionary = ui.exec({"cmd": "feature.edit", "feature": feature, "mesh": node.call("exec", {"cmd": "get"})})
	if a.get("ok", false):
		a = ui.exec({"cmd": "feature.add", "type": "mesh", "op": "new", "mesh": r["mesh"]})
	ui.exec({"cmd": "group.end" if a.get("ok", false) else "group.cancel"}, true)
	_sending = false
	_id = int(ui._feature(feature).get("mesh_id", -1)) if a.get("ok", false) else -1
	if a.get("ok", false):
		ui.toast("The faces are a new mesh in the history. The two meshes have open edges. Select Close holes for a solid.")
	else:
		load_state()
	_changed()

## Spin: asks for the angle, the height and the number of steps.
func _ask_spin(point: Vector3, direction: Vector3) -> void:
	_ask("Angle of the spin", "360", func(angle: float) -> void:
		_ask("Height of the spin. 0: flat", "0", func(rise: float) -> void:
			_ask("Number of steps", str(clampi(ceili(absf(angle) / 15.0), 1, 200)), func(steps: float) -> void:
				if _do({"cmd": "spin", "point": point, "axis": direction, "angle": angle, "rise": rise, "steps": roundi(steps)}, LIST["mesh_spin"]["label"]).get("ok", false):
					stop(), "")
			, "mm", true)
		, "\u00b0", true)

## Asks for a value. The user can type an expression with variables.
func _ask(title: String, value: String, done: Callable, unit := "mm", any := false) -> void:
	ui.ask(title, U.start_value(value, unit) if not any else U.pad_value(value, unit), func(e: String) -> void:
		var r: Dictionary = ui.cad.exec({"cmd": "eval", "expr": e})
		if r.get("ok", false) and (any or float(r.get("value", 0.0)) > 0.0):
			done.call(float(r["value"]))
		else:
			ui.toast("The value must be more than 0." if r.get("ok", false) else "The value is not correct.", true), unit)

func _ask_move(i: int, v: Vector3) -> void:
	if i == 3:
		if v != Vector3.ZERO and _start_move(bounds().get_center()):
			node.call("exec", {"cmd": "move.to", "transform": Transform3D(Basis.IDENTITY, v)})
			node.call("exec", {"cmd": "move.end"})
			_drag = {}
			_send("Move %s" % _names())
		return
	_ask("Distance along %s" % MIRRORS[i], "0", func(x: float) -> void:
		v[i] = x
		_ask_move(i + 1, v), "mm", true)

func _names() -> String:
	return "%ss" % state.get("kind", "element")

# --- Pull tools ---

func _local(p: Vector3) -> Vector3:
	return root.global_transform.affine_inverse() * p

## Millimetres for each metre in the room
func _mm() -> float:
	return 1.0 / root.global_basis.x.length()

func _begin(id: String) -> void:
	var s: Dictionary = node.call("exec", {"cmd": "selection"})
	var m: Vector3 = s["middle"]
	reach = clampf(ui.main.aim.origin.distance_to(root.global_transform * m), 0.05, 1.5)
	tool = id
	axis = 0
	if id in ["mesh_bend", "mesh_twist", "mesh_taper", "mesh_lean"]:   # The longest direction of the selection
		axis = (s["box"] as AABB).size.max_axis_index() + 1
	each = false
	other = false
	rounds = 1
	node.call("exec", {"cmd": "keep"})
	_pull = {"tip": null, "turn": null, "middle": m, "normal": s.get("normal", Vector3.BACK), "value": 0.0, "good": 0.0, "text": ""}
	if id in ["mesh_turn", "mesh_scale"] and not _start_move(m):
		_pull = {}
		tool = "mesh_select"

func _start_move(grab: Vector3) -> bool:
	node.call("exec", {"cmd": "keep"})
	var r: Dictionary = node.call("exec", {"cmd": "move.begin", "radius": soft, "mirror": mirror, "grab": grab})
	if not r.get("ok", false):
		ui.toast(str(r["error"]) + ".", true)
	return r.get("ok", false)

## A step of a value: 1, 2 or 5 times a power of 10.
func _step(v: float) -> float:
	return snappedf(v, U.grid_step(1.0 / _mm()))

func _update_pull(main: Variant, basis: Basis) -> void:
	if _pull["tip"] == null:
		_pull["tip"] = _tip
		_pull["turn"] = basis
	var d: Vector3 = _tip - _pull["tip"]
	match tool:
		"mesh_extrude":
			var v: float = d.dot(_pull["normal"])
			_try(_step(v) if main.low else v)
		"mesh_inset", "mesh_bevel", "mesh_wire":
			var v := d.length()
			if tool == "mesh_bevel":
				v = minf(v, float(node.call("exec", {"cmd": "bevel.most"}).get("value", v)) * 0.98) if _pull["value"] == 0.0 else v
			_try(_step(v) if main.low else v)
		"mesh_thick":   # To the user: outside
			var n: Vector3 = (_local(ui.eye()) - _pull["middle"]).normalized()
			var v := -d.dot(n)
			_try(_step(v) if main.low else v)
		"mesh_bend", "mesh_twist", "mesh_taper", "mesh_lean", "mesh_to_ball":   # In metres of the room: up, or to the side away from the start
			var v := _form_value((root.global_basis * d).y)
			_form(snappedf(v, 10.0 if tool in ["mesh_taper", "mesh_to_ball"] else 15.0) if main.low else v)
		"mesh_slide":
			_slide(d, -1.0, main.low)
		"mesh_scale":
			var up: float = (root.global_basis * d).y
			var k := exp(up / 0.12)
			_transform_by(k if not main.low else maxf(0.1, snappedf(k, 0.1)))
		"mesh_turn":
			var inv := root.global_basis.orthonormalized().inverse()
			var q := (inv * basis * (_pull["turn"] as Basis).inverse() * inv.inverse()).get_rotation_quaternion()
			if axis == 0 and not main.low:
				_pull["text"] = "%d\u00b0" % roundi(rad_to_deg(q.get_angle() if q.get_angle() <= PI else TAU - q.get_angle()))
				_pull["value"] = q.get_angle()
				_move_to(Basis(q))
			else:
				var a := axis
				if a == 0:   # A holds the turn about the nearest main axis.
					var x := Vector3(q.x, q.y, q.z).abs()
					a = x.max_axis_index() + 1
				var n: Vector3 = AXES[a]
				var angle := wrapf(2.0 * atan2(Vector3(q.x, q.y, q.z).dot(n), q.w), -PI, PI)
				_turn_by(snappedf(rad_to_deg(angle), 15.0) if main.low else rad_to_deg(angle), a)

func _turn_by(degrees: float, a: int) -> void:
	_pull["value"] = degrees
	_pull["text"] = "%s\u00b0 about %s" % [U.num(degrees, 1), MIRRORS[a - 1]]
	_move_to(Basis(AXES[a], deg_to_rad(degrees)))

## d: the movement of the hand. part: 0 to 1 of the adjacent edge, or -1 for the movement of the hand
func _slide(d: Vector3, part: float, steps := false) -> void:
	_pull["way"] = d
	var cmd := {"cmd": "slide", "grab": _pull["tip"] if _pull["tip"] != null else _pull["middle"], "to": d, "part": part, "mirror": mirror}
	node.call("exec", {"cmd": "back"})
	var r: Dictionary = node.call("exec", cmd)
	if steps and r.get("ok", false):
		node.call("exec", {"cmd": "back"})
		r = node.call("exec", cmd.merged({"part": snappedf(absf(float(r["value"])), 0.1)}, true))
	_bad = "" if r.get("ok", false) or (d == Vector3.ZERO and part < 0.0) else str(r["error"])
	_pull["value"] = float(r.get("value", 0.0))
	_pull["text"] = "%d %%" % roundi(absf(_pull["value"]) * 100.0)
	_old = true

## The value of a tool of FORMS for a movement of the hand, in degrees or percent
func _form_value(up: float) -> float:
	match tool:
		"mesh_taper":
			return 100.0 * exp(up / 0.12)
		"mesh_to_ball":
			return clampf(absf(up) / 0.15 * 100.0, 0.0, 100.0)
		"mesh_lean":
			return clampf(up * 300.0, -80.0, 80.0)
	return clampf(up * 600.0, -360.0, 360.0)

## v: degrees or percent. If it is not possible, the last correct form stays.
func _form(v: float) -> void:
	var part := tool in ["mesh_taper", "mesh_to_ball"]
	node.call("exec", {"cmd": "back"})
	var r: Dictionary = node.call("exec", {"cmd": "deform", "form": FORMS[tool], "axis": axis - 1, "other": other, "value": v / 100.0 if part else v})
	_bad = "" if r.get("ok", false) else str(r["error"])
	_pull["hand"] = v
	_pull["value"] = v - 100.0 if tool == "mesh_taper" else v
	_pull["text"] = "%d %%" % roundi(v) if part else "%s\u00b0" % U.num(v, 1)
	_old = true

func _transform_by(k: float) -> void:
	_pull["value"] = k - 1.0
	_pull["text"] = "%d %%" % roundi(k * 100.0)
	_move_to(Basis.from_scale(Vector3.ONE * k if axis == 0 else Vector3.ONE + AXES[axis] * (k - 1.0)))

func _move_to(b: Basis) -> void:
	var m: Vector3 = _pull["middle"]
	node.call("exec", {"cmd": "move.to", "transform": Transform3D(b, m - b * m)})
	_old = true

## Shows the tool with this value. If it is not possible, the last correct value stays.
func _try(v: float) -> void:
	if absf(v - _pull["value"]) < 1e-4 and _pull["value"] != 0.0:
		return
	node.call("exec", {"cmd": "back"})
	_pull["value"] = v
	_bad = ""
	if absf(v) >= 0.01:
		var r := _run_pull(v)
		if r.get("ok", false):
			_pull["good"] = v
		else:
			_bad = str(r["error"])
			node.call("exec", {"cmd": "back"})
	else:
		_pull["good"] = 0.0
	_pull["text"] = U.length(v, 2)
	_old = true

func _run_pull(v: float) -> Dictionary:
	return node.call("exec", {"cmd": DISTANCES[tool], "distance": v, "each": each, "steps": rounds, "mirror": mirror})

func accept() -> void:
	if _pull.is_empty():
		return
	var name_: String = LIST[tool]["label"]
	if _bad != "":
		ui.toast(_bad + ".", true)
		return
	if absf(_pull["value"]) < (0.01 if DISTANCES.has(tool) else 1e-4):
		ui.toast("Move the hand first, or push the thumbstick in to type a value.", true)
		return
	if tool in ["mesh_turn", "mesh_scale"]:
		node.call("exec", {"cmd": "move.end"})
	_pull = {}
	tool = "mesh_select"
	_send(name_)

## A typed or a spoken value for the tool that operates now
func size(v: float) -> void:
	if _pull.is_empty():
		return
	match tool:
		"mesh_turn":
			_turn_by(v, axis if axis > 0 else 3)
		"mesh_scale":
			if v < 0.0 or v == 0.0 and axis == 0:   # With one direction, 0 makes the selection flat.
				ui.toast("The value must be more than 0.", true)
				return
			_transform_by(v / 100.0)
		"mesh_slide":
			_slide(_pull.get("way", Vector3.ZERO), clampf(v / 100.0, 0.0, 1.0))
		"mesh_bend", "mesh_twist", "mesh_taper", "mesh_lean", "mesh_to_ball":
			_form(v)
		_:
			_pull["value"] = INF
			_try(v)
	accept()

# --- Each frame ---

func update(main: Variant, free: bool, _dt: float) -> void:
	if not active or node == null:
		return
	var hand := _slow.pose(Transform3D(main.aim.basis.orthonormalized(), main.aim.origin), main.squeeze_held, main.trigger_held or main.trigger_up, free, true)
	var o := hand.origin
	var basis := hand.basis
	var d := -basis.z.normalized()
	var inv := root.global_transform.affine_inverse()
	var from: Vector3 = inv * o
	var dir: Vector3 = (inv.basis * d).normalized()
	if tool in ["mesh_plane", "mesh_add_point", "mesh_spin"] and free and not main.muted and absf(main.stick.y) > 0.3 and absf(main.stick.y) > absf(main.stick.x):
		reach = clampf(reach + main.stick.y * _dt * 0.3, 0.03, 1.5)
	_tip = inv * (o + d * reach)
	hover = {}
	if not free:
		if not _drag.is_empty() or not _press.is_empty():
			_end_press(false)
	elif not _pull.is_empty():
		_update_pull(main, basis)
		if main.step.x != 0:
			if tool in ["mesh_extrude", "mesh_inset"]:
				each = not each
				_pull["value"] = INF
			elif FORMS.has(tool) and tool != "mesh_to_ball":
				axis = posmod(axis - 1 + main.step.x, 3) + 1
			elif tool in ["mesh_turn", "mesh_scale"]:
				axis = posmod(axis + main.step.x, 4)
		elif main.step.y != 0:
			if tool == "mesh_bevel":
				rounds = clampi(rounds + main.step.y, 1, 12)
				_pull["value"] = INF
			elif tool in ["mesh_bend", "mesh_lean"]:
				other = not other
		if main.trigger_down:
			accept()
	else:
		match tool:
			"mesh_select":
				_select(main, from, dir)
			"mesh_loop_cut":
				_loop_cut(main, from, dir)
			"mesh_plane":
				if main.trigger_down:
					var n := _plane_normal(main.low)
					if _do({"cmd": "cut", "point": _tip, "normal": n}, "Cut with plane").get("ok", false):
						tool = "mesh_select"
			"mesh_add_point":
				_add_point(main, from, dir)
			"mesh_knife":
				_knife(main, from, dir)
			"mesh_ball":
				_select_ball(main, from, dir, _dt)
			"mesh_spin":
				_spin(main, from, dir)
	_draw()

func _plane_normal(straight: bool) -> Vector3:
	var n: Vector3 = (root.global_basis.inverse() * ui.main.aim.basis.y).normalized()
	return AXES[n.abs().max_axis_index() + 1] if straight else n

func _pick(from: Vector3, dir: Vector3, kind: String) -> Dictionary:
	var r: Dictionary = node.call("exec", {"cmd": "pick", "kind": kind, "from": from, "direction": dir, "angle": 0.03})
	return r if r.has("item") or r.has("edge") else {}

func _select(main: Variant, from: Vector3, dir: Vector3) -> void:
	if not _drag.is_empty():
		_move(main)
		return
	var kind: String = state.get("kind", "face")
	hover = _pick(from, dir, kind)
	if not hover.is_empty():
		reach = clampf(float(hover["distance"]) / _mm(), 0.03, 2.0)
	if not _press.is_empty():
		if not main.trigger_held:
			_end_press(true)
		elif _press["hit"].is_empty():   # The trigger started on an empty area: the pointer selects all elements that it touches.
			if not hover.is_empty() and not hover["selected"]:
				_press["paint"] = true
				_toggle(hover, "add")
		else:
			var tip: Vector3 = from + dir * float(_press["hit"]["distance"])
			if tip.distance_to(_press["tip"]) > U.pull_start(START, float(_press["hit"]["distance"]) / _mm()) * _mm():
				var hit: Dictionary = _press["hit"]
				reach = float(hit["distance"]) / _mm()
				_tip = tip
				if not hit["selected"]:
					_toggle(hit, "replace")
				axis = 0
				if _start_move(hit["at"]):
					_drag = {"from": _press["tip"]}   # The element stays below the pointer.
					hover = {}
					_move(main)
				_press = {}
		return
	if main.trigger_down:
		_press = {"hit": hover, "tip": from + dir * float(hover.get("distance", 0.0)), "paint": false, "from": from, "dir": dir}
	elif main.low_down and _count() > 0:
		action(again)
	elif main.step.x != 0:
		_kind(KINDS[posmod(KINDS.find(kind) + main.step.x, 3)])
		ui.tick(0.3)
	elif main.step.y != 0 and soft > 0.0:
		soft *= 1.25 if main.step.y > 0 else 0.8

func _toggle(hit: Dictionary, mode: String) -> void:
	var c := {"cmd": "select", "mode": mode}
	c["edge" if state["kind"] == "edge" else "item"] = hit["edge" if state["kind"] == "edge" else "item"]
	node.call("exec", c)
	state["selected"] = int(node.call("get_state")["selected"])
	_old = true
	ui.tick(0.2)

## A click changes the selection of one element. A second click immediately after it does the same with the loop through this element.
func _click(hit: Dictionary, from: Vector3, dir: Vector3) -> void:
	var key := [state["kind"], hit["item"], hit["edge"]]
	var now := Time.get_ticks_msec()
	if _last.get("key") == key and now - int(_last["time"]) < DOUBLE:
		_choose({"cmd": "select.loop", "item": hit["item"], "edge": hit["edge"], "from": from, "direction": dir, "mode": _last["mode"]})
		_last = {}
		ui.tick(0.4)
		return
	_last = {"key": key, "time": now, "mode": "remove" if hit["selected"] else "add"}
	_toggle(hit, "toggle")

func _end_press(click: bool) -> void:
	if not _drag.is_empty():
		_drag = {}
		if click:
			node.call("exec", {"cmd": "move.end"})
			_send("Move %s" % _names())
		else:
			node.call("exec", {"cmd": "back"})
			_changed()
	elif click and not _press.is_empty():
		if not _press["hit"].is_empty():
			_click(_press["hit"], _press["from"], _press["dir"])
		elif not _press["paint"] and _count() > 0:
			_choose({"cmd": "select.clear"})
	_press = {}

func _move(main: Variant) -> void:
	if not main.trigger_held:
		_end_press(true)
		return
	if main.step.x != 0:
		axis = posmod(axis + main.step.x, 5)
		ui.tick(0.2)
	var d: Vector3 = _tip - _drag["from"]
	if axis == 4:
		var v := _step(d.dot(_out())) if main.low else d.dot(_out())
		_drag["text"] = U.length(v, 2)
		node.call("exec", {"cmd": "move.to", "distance": v})
	else:
		var a := axis
		if a == 0 and main.low:   # A holds the movement on the nearest main axis.
			a = d.abs().max_axis_index() + 1
		if a > 0:
			var v := d.dot(AXES[a])
			d = AXES[a] * (_step(v) if main.low else v)
		_drag["axis"] = a
		_drag["text"] = U.length(d.length(), 2) if a == 0 else "%s %s" % [MIRRORS[a - 1], U.length(d[a - 1], 2)]
		node.call("exec", {"cmd": "move.to", "transform": Transform3D(Basis.IDENTITY, d)})
	_old = true

func _out() -> Vector3:
	if not _drag.has("out"):
		_drag["out"] = node.call("exec", {"cmd": "selection"}).get("normal", Vector3.BACK)
	return _drag["out"]

func _loop_cut(main: Variant, from: Vector3, dir: Vector3) -> void:
	if main.step.y != 0:
		cuts = clampi(cuts + main.step.y, 1, 20)
	hover = _pick(from, dir, "edge")
	if hover.is_empty():
		_preview = []
		_preview_for = []
		return
	reach = clampf(float(hover["distance"]) / _mm(), 0.03, 2.0)
	var at: float = hover.get("position", 0.5)
	if main.low or cuts > 1 or absf(at - 0.5) < 0.08:
		at = 0.5
	at = clampf(at, 0.02, 0.98)
	hover["position"] = at
	var key := [hover["edge"], cuts, snappedf(at, 0.005)]
	if key != _preview_for:
		_preview_for = key
		_preview = node.call("exec", {"cmd": "loop.lines", "edge": hover["edge"], "cuts": cuts, "position": at}).get("lines", [])
	if main.trigger_down:
		_do({"cmd": "loop", "edge": hover["edge"], "cuts": cuts, "position": at}, "Loop cut")

func _add_point(main: Variant, from: Vector3, dir: Vector3) -> void:
	hover = _pick(from, dir, "point")
	if hover.is_empty():
		hover = _pick(from, dir, "edge")
	if not main.trigger_down:
		return
	if hover.has("item") and not hover.has("position"):   # A point that is there: select it for the new face.
		_toggle(hover, "toggle")
		return
	var chosen: Array = [] if hover.has("position") else _chosen_points()
	var r := _do({"cmd": "add.point", "edge": hover["edge"], "position": hover["position"]} if hover.has("position") else {"cmd": "add.point", "at": _tip}, "Add point")
	if r.get("ok", false):
		for i: int in chosen:
			node.call("exec", {"cmd": "select", "item": i, "mode": "add"})
		_changed()

func _knife(main: Variant, from: Vector3, dir: Vector3) -> void:
	hover = _pick(from, dir, "point")
	if hover.is_empty():
		hover = _pick(from, dir, "edge")
	if hover.is_empty():
		return
	reach = clampf(float(hover["distance"]) / _mm(), 0.03, 2.0)
	if hover.has("position") and (main.low or absf(hover["position"] - 0.5) < 0.05):
		hover["position"] = 0.5
		hover["at"] = (hover["points"][0] + hover["points"][1]) * 0.5
	if not main.trigger_down:
		return
	var at: Vector3 = hover["at"] if hover.has("position") else hover["points"][0]
	var c := {"cmd": "knife", "from": _from, "mirror": mirror}
	c.merge({"edge": hover["edge"], "position": hover["position"]} if hover.has("position") else {"item": hover["item"]})
	var r: Dictionary = node.call("exec", c)
	if not r.get("ok", false):
		ui.toast(str(r["error"]) + ".", true)
		ui.tick(0.9, 0.12)
		return
	if r["changed"]:
		_send(LIST["mesh_knife"]["label"])
	else:
		_changed()
	_from = int(r["point"])
	_from_at = at
	ui.tick(0.3)

## The axis of the spin: the edge below the pointer, or a line through the tip
func _spin(main: Variant, from: Vector3, dir: Vector3) -> void:
	if main.step.x != 0:
		axis = posmod(maxi(axis, 1) - 1 + main.step.x, 3) + 1
	hover = {} if main.low else _pick(from, dir, "edge")
	if not hover.is_empty():
		reach = clampf(float(hover["distance"]) / _mm(), 0.03, 2.0)
	if main.trigger_down:
		var l := _spin_axis(main.low)
		_ask_spin(l[0], l[1])

## A point of the axis, and its direction
func _spin_axis(steps: bool) -> Array:
	if hover.has("points"):
		return [hover["points"][0], (hover["points"][1] - hover["points"][0]).normalized()]
	return [Vector3(_step(_tip.x), _step(_tip.y), _step(_tip.z)) if steps else _tip, AXES[maxi(axis, 1)]]

func _select_ball(main: Variant, from: Vector3, dir: Vector3, dt: float) -> void:
	if not main.muted and absf(main.stick.y) > 0.3 and absf(main.stick.y) > absf(main.stick.x):
		_ball = clampf(_ball * exp(main.stick.y * dt * 1.5), 0.1, 1000.0)
	elif main.step.x != 0:
		_kind(KINDS[posmod(KINDS.find(state["kind"]) + main.step.x, 3)])
	var hit := _pick(from, dir, "face")
	if not hit.is_empty():   # The ball stays on the surface. Without a surface, it keeps its distance.
		reach = clampf(float(hit["distance"]) / _mm(), 0.03, 2.0)
		_tip = hit["at"]
	if main.trigger_held:
		var n := _count()
		var r: Dictionary = node.call("exec", {"cmd": "select.sphere", "center": _tip, "radius": _ball, "mode": "remove" if main.low else "add"})
		if int(r.get("count", n)) != n:
			state["selected"] = int(r["count"])
			_old = true
			ui.tick(0.1)

func _chosen_points() -> Array:
	return node.call("exec", {"cmd": "selection"}).get("items", [])

## Push of the thumbstick: type the value.
func next() -> void:
	if not _pull.is_empty():
		var title: String = {"mesh_turn": "Angle", "mesh_scale": "Size in percent", "mesh_slide": "Part of the edge in percent", "mesh_bend": "Angle", "mesh_twist": "Angle", "mesh_lean": "Angle", "mesh_taper": "Size of the end in percent", "mesh_to_ball": "Part of the ball in percent"}.get(tool, "Distance")
		var v: float = {"mesh_turn": 90.0, "mesh_scale": 150.0, "mesh_slide": 50.0, "mesh_bend": 90.0, "mesh_twist": 90.0, "mesh_lean": 15.0, "mesh_taper": 50.0, "mesh_to_ball": 100.0}.get(tool, maxf(1.0, _step(absf(_pull["good"]))))
		_ask(title, U.num(v, 2), size, {"mesh_turn": "\u00b0", "mesh_scale": "%", "mesh_slide": "%", "mesh_bend": "\u00b0", "mesh_twist": "\u00b0", "mesh_lean": "\u00b0", "mesh_taper": "%", "mesh_to_ball": "%"}.get(tool, "mm"), true)
	elif tool == "mesh_loop_cut":
		_ask("Number of cuts", str(cuts), func(v: float) -> void: cuts = clampi(roundi(v), 1, 20), "")
	elif tool == "mesh_select" and _count() > 0:
		_ask_move(0, Vector3.ZERO)

## The function that opens the number pad for the number that the user can change now. It is not valid if there is no number.
func number_field() -> Callable:
	return next if not _pull.is_empty() or tool == "mesh_loop_cut" else Callable()

## True if the tool follows the hand without the trigger
func follows() -> bool:
	return not _pull.is_empty()

## B during a pull: the elements go back. Gives false if there is no pull.
func stop_pull() -> bool:
	return active and not _drag.is_empty() and back()

## Gives true if it stopped something. If not, the wheel opens.
func back() -> bool:
	if tool == "mesh_knife" and _from >= 0:   # The next cut starts at a different point.
		_from = -1
		return true
	if tool != "mesh_select" or not _drag.is_empty():
		stop()
		return true
	if _count() > 0:
		_choose({"cmd": "select.clear"})
		return true
	return false

# --- Display ---

## Call after part.show_mode(), which hides all solids.
func show() -> void:
	if not active:
		return
	var f: Dictionary = ui._feature(feature)
	var own: int = feature if f.get("op", "new") == "new" else int(f.get("body", 0))
	for id: int in ui.part.bodies:
		var n: MeshInstance3D = ui.part.bodies[id]["node"]
		var ghost: bool = id == own and f.get("op") in ["add", "cut"]
		n.visible = show_part and not ui.part.is_hidden(id) and (id != own or ghost)
		if ghost and n.material_override != _glass:
			n.material_override = _glass

func _draw() -> void:
	if _old:
		_old = false
		var c := U.C_ACCENT.srgb_to_linear()
		_faces.mesh = node.call("faces_mesh", smooth, C_FACE, U.C_ACCENT)
		_lines.mesh = node.call("lines_mesh", C_LINE.srgb_to_linear(), c, C_OPEN.srgb_to_linear(), C_SHARP.srgb_to_linear())
		_points.mesh = node.call("points_mesh", C_LINE.srgb_to_linear(), c)
	var r := U.Ribbons3.new()
	r.eye = _local(ui.eye())
	var w := 0.005
	if hover.has("points"):
		var p: PackedVector3Array = hover["points"]
		if p.size() == 1:
			r.dot3(p[0], 0.009, Color.WHITE)
		else:
			if p.size() > 2:
				p.append(p[0])
			r.path3(p, w, Color.WHITE)
	if tool == "mesh_loop_cut" and hover.has("position"):
		for l: PackedVector3Array in _preview:
			r.path3(l, w, U.C_ACCENT)
	var size_ := maxf(1.0, bounds().get_longest_axis_size())
	if mirror >= 0:
		_square(r, bounds().get_center() * (Vector3.ONE - AXES[mirror + 1]), AXES[mirror + 1], size_ * 0.65, Color(AXIS_COLORS[mirror + 1], 0.6), false)
	if tool == "mesh_plane":
		_square(r, _tip, _plane_normal(ui.main.low), size_ * 0.7, Color(U.C_ACCENT, 0.7), true)
	if tool == "mesh_add_point" and hover.is_empty():
		r.dot3(_tip, 0.009, U.C_ACCENT)
	elif tool in ["mesh_add_point", "mesh_knife"] and hover.has("position"):
		r.dot3(hover["at"], 0.009, U.C_ACCENT)
	if tool == "mesh_knife" and _from >= 0:
		r.seg3(_from_at, hover["at"] if not hover.is_empty() else _tip, w, U.C_ACCENT)
		r.dot3(_from_at, 0.009, U.C_ACCENT)
	if tool == "mesh_spin":
		var l := _spin_axis(ui.main.low)
		r.seg3(l[0] - l[1] * size_, l[0] + l[1] * size_, w, U.C_ACCENT)
	if tool == "mesh_ball":
		for n: Vector3 in [Vector3.RIGHT, Vector3.UP, Vector3.BACK]:
			_ring(r, _tip, n, _ball)
	var a := int(_drag.get("axis", axis)) if not _drag.is_empty() else axis if tool in ["mesh_turn", "mesh_scale", "mesh_bend", "mesh_twist", "mesh_taper", "mesh_lean"] else 0
	if a in [1, 2, 3]:
		var m: Vector3 = _pull.get("middle", _drag.get("from", Vector3.ZERO))
		r.seg3(m - AXES[a] * size_, m + AXES[a] * size_, 0.003, AXIS_COLORS[a])
	r.commit(_over)
	var t: String = _pull.get("text", _drag.get("text", ""))
	if tool == "mesh_loop_cut" and hover.has("position"):
		t = "%d cuts" % cuts if cuts > 1 else "%d %%" % roundi(hover["position"] * 100.0)
	ui.show_info(root.to_global(_tip) if t != "" else null, t, "")

static func _square(r: U.Ribbons3, at: Vector3, n: Vector3, half: float, c: Color, full: bool) -> void:
	var x := (Vector3.RIGHT if absf(n.x) < 0.9 else Vector3.UP).cross(n).normalized() * half
	var y := n.cross(x)
	var p := PackedVector3Array([at - x - y, at + x - y, at + x + y, at - x + y, at - x - y])
	if full:
		r.quad3(p[0], p[1], p[2], p[3], Color(c, 0.18))
	r.path3(p, 0.003, c)

static func _ring(r: U.Ribbons3, at: Vector3, n: Vector3, radius: float) -> void:
	var x := Vector3(n.y, n.z, n.x) * radius
	var y := n.cross(x)
	var p := PackedVector3Array()
	for i in 33:
		p.append(at + x * cos(TAU * i / 32.0) + y * sin(TAU * i / 32.0))
	r.path3(p, 0.003, U.C_ACCENT)

## What the user must correct before the mesh is a solid, or "".
func _wrong() -> String:
	if int(state.get("faces", 0)) == 0:
		return "The mesh has no faces."
	if int(state.get("open", 0)) > 0:
		return "Open edges (red): %d. Select Close holes." % int(state["open"])
	if int(state.get("crowded", 0)) > 0:
		return "Edges with more than two faces: %d. Delete the faces that are not necessary." % int(state["crowded"])
	if int(state.get("turned", 0)) > 0:
		return "Some faces are turned over. Select Outside."
	if state.get("crossing", false):
		return "Some faces go through each other. Move them apart."
	return ""

func prompt() -> String:
	var kind: String = state.get("kind", "face")
	match tool:
		"mesh_extrude":
			return _bad + "." if _bad != "" else "Move the hand to pull the %ss. Trigger: accept. Thumbstick left or right: %s." % [kind, "each one separately" if not each else "all together"]
		"mesh_inset":
			return _bad + "." if _bad != "" else "Move the hand away to make the inner faces smaller. Trigger: accept."
		"mesh_bevel":
			return _bad + "." if _bad != "" else "Move the hand away to make the bevel wider. Trigger: accept. Thumbstick up or down: %s." % ("flat" if rounds == 1 else "round, %d steps" % rounds)
		"mesh_thick":
			return _bad + "." if _bad != "" else "Pull to you for the outside, or push for the inside. Trigger: accept."
		"mesh_wire":
			return _bad + "." if _bad != "" else "Move the hand away to make the bars wider. Trigger: accept."
		"mesh_bend", "mesh_lean":
			return _bad + "." if _bad != "" else "Move the hand up or down. Trigger: accept. Thumbstick left or right: %s. Up or down: the other side." % AXIS_NAMES[axis]
		"mesh_twist", "mesh_taper":
			return _bad + "." if _bad != "" else "Move the hand up or down. Trigger: accept. Thumbstick left or right: %s." % AXIS_NAMES[axis]
		"mesh_to_ball":
			return _bad + "." if _bad != "" else "Move the hand up. Trigger: accept."
		"mesh_spin":
			return "Point to an edge, or hold A for a free axis. Trigger: use this axis. Thumbstick left or right: %s." % AXIS_NAMES[maxi(axis, 1)]
		"mesh_slide":
			return _bad + "." if _bad != "" else "Move the hand along the adjacent edges. Trigger: accept. Hold A for steps of 10 %."
		"mesh_knife":
			return "Trigger: start at an edge or a point. Hold A for the middle." if _from < 0 else "Trigger: cut to a point or an edge of the same face. B: start at a different point."
		"mesh_ball":
			return "Trigger: select with the ball. Hold A and the trigger: remove. Thumbstick up or down: size."
		"mesh_turn":
			return "Turn the hand. Trigger: accept. Thumbstick left or right: %s. Hold A for steps of 15\u00b0." % AXIS_NAMES[axis]
		"mesh_scale":
			return "Move the hand up or down. Trigger: accept. Thumbstick left or right: %s." % AXIS_NAMES[axis]
		"mesh_loop_cut":
			return "Point to an edge. Trigger: cut. Thumbstick up or down: %d cut%s." % [cuts, "" if cuts == 1 else "s"]
		"mesh_plane":
			return "Hold the plane through the mesh. Trigger: cut. Hold A for a straight plane."
		"mesh_add_point":
			return "Trigger: a point on an edge, or a free point at the tip. Then select Fill to make a face."
	if not _drag.is_empty():
		return "Release the trigger to accept. Thumbstick left or right: %s. Hold A for steps." % AXIS_NAMES[axis]
	var w := _wrong()
	if w != "":
		return w
	var n := _count()
	if n > 0:
		return "%d %s selected. Pull to move. A: %s." % [n, kind if n == 1 else kind + "s", LIST[again]["label"]]
	return "Point to a %s. Trigger: select, or pull to move. Thumbstick left or right: points, edges or faces." % kind

func suggestions() -> Array[String]:
	var out: Array[String] = []
	if int(state.get("open", 0)) > 0:
		out.append("mesh_close")
	if int(state.get("hidden", 0)) > 0:
		out.append("mesh_show")
	if _count() == 0:
		out.append_array(["mesh_loop_cut", "mesh_knife", "mesh_all", "mesh_smooth", "mesh_mirror", "mesh_add_point", "mesh_done"])
	else:
		match state["kind"]:
			"face":
				out.append_array(["mesh_extrude", "mesh_inset", "mesh_bevel", "mesh_divide", "mesh_turn", "mesh_scale", "mesh_delete"])
			"edge":
				out.append_array(["mesh_bevel", "mesh_slide", "mesh_loop", "mesh_ring", "mesh_bridge" if _count() > 1 else "mesh_sharp", "mesh_extrude", "mesh_delete"])
			_:
				out.append_array(["mesh_connect", "mesh_fill", "mesh_merge", "mesh_slide", "mesh_path", "mesh_scale", "mesh_soft", "mesh_delete"])
	return out.filter(func(t: String) -> bool: return can(t)).slice(0, 7)

func hint() -> String:
	return "%d points, %d faces. Hold B for the mesh tools." % [int(state.get("points", 0)), int(state.get("faces", 0))]

## The functions of the buttons, for the labels on the controller. a: the name of the button A or X
func labels(a: String) -> Array:
	if not _pull.is_empty():
		var l := ["Trigger: accept", "Thumbstick, push in: type the value", "%s, hold: steps" % a]
		if tool in ["mesh_extrude", "mesh_inset"]:
			l.append("Thumbstick left or right: together or separate")
		elif axis > 0 or tool in ["mesh_turn", "mesh_scale"]:
			l.append("Thumbstick left or right: direction")
		if tool == "mesh_bevel":
			l.append("Thumbstick up or down: flat or round")
		elif tool in ["mesh_bend", "mesh_lean"]:
			l.append("Thumbstick up or down: the other side")
		return l
	match tool:
		"mesh_loop_cut":
			return ["Trigger: cut", "Thumbstick up or down: number of cuts", "%s, hold: in the middle" % a]
		"mesh_plane":
			return ["Trigger: cut", "Thumbstick up or down: distance", "%s, hold: straight plane" % a]
		"mesh_add_point":
			return ["Trigger: add a point", "Thumbstick up or down: distance"]
		"mesh_knife":
			return ["Trigger: start, or cut to here", "%s, hold: middle of the edge" % a, "B: start at a different point"]
		"mesh_spin":
			return ["Trigger: use this axis", "%s, hold: free axis, in steps" % a, "Thumbstick left or right: direction"]
		"mesh_ball":
			return ["Trigger: select with the ball", "%s and trigger: remove" % a, "Thumbstick up or down: size", "Thumbstick left or right: points, edges, faces"]
	var out := ["Trigger: select, or pull to move", "Trigger two times: select the loop", "Trigger on an empty area: select more", "Thumbstick left or right: points, edges, faces"]
	if _count() > 0:
		out.append_array(["Thumbstick, push in: type a movement", "%s: %s" % [a, LIST[again]["label"]]])
	return out
