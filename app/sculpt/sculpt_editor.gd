# SPDX-License-Identifier: LGPL-2.1-or-later
# The sculpt mode: the user shapes digital clay with the hand. The VR interface calls this file in the same way as scan_editor.gd.
# Each sculpture is a VrClay node (sculpt/gdext) below the model, in millimetres. The part file keeps its data.
extends RefCounted

const U := preload("res://vr/util.gd")
const SlowHand := preload("res://vr/slow_hand.gd")
const AppLog := preload("res://app_log.gd")
const Display := preload("clay_display.gd")
const More := preload("more_tools.gd")
const Paint := preload("paint_tools.gd")
const LIST := {
	"clay_add": {"label": "Clay", "icon": [["c", 3.2,4.8,2.4], ["l", 6.2,0.9, 6.2,3.5], ["l", 4.9,2.2, 7.5,2.2]], "hint": "Adds clay, or removes it."},
	"clay_smooth": {"label": "Smooth clay", "icon": [["l", 0.8,5.6, 1.8,4.4, 3,3.6, 4.4,3.4, 5.8,3.8, 7.2,5], ["l", 1,7, 7,7], ["d", 4.4,1.6]], "hint": "Makes the surface smooth."},
	"clay_move": {"label": "Move clay", "icon": [["a", 2.8,4.4,2.3, 60,330], ["l", 4.4,4.4, 7.4,4.4], ["l", 6.2,3.2, 7.4,4.4, 6.2,5.6]], "hint": "Pulls or turns a part of the clay with your hand."},
	"clay_inflate": {"label": "Inflate", "icon": [["c", 4,4,1.5], ["l", 4,1.8, 4,0.6], ["l", 4,6.2, 4,7.4], ["l", 1.8,4, 0.6,4], ["l", 6.2,4, 7.4,4]], "hint": "Makes an area thicker or thinner."},
	"clay_flatten": {"label": "Flatten", "icon": [["l", 0.8,4, 7.2,4], ["l", 1.4,7, 1.4,4], ["l", 6.6,7, 6.6,4], ["l", 4,0.8, 4,2.8], ["l", 3,1.9, 4,2.9, 5,1.9]], "hint": "Makes an area flat."},
	"clay_crease": {"label": "Crease", "icon": [["l", 0.8,3, 2.8,3, 4,6.4, 5.2,3, 7.2,3]], "hint": "Makes a sharp groove or a sharp ridge."},
	"clay_pinch": {"label": "Pinch", "icon": [["l", 0.8,6.4, 3,5.6, 4,1.6, 5,5.6, 7.2,6.4], ["l", 0.8,3.4, 2.4,3.4], ["l", 7.2,3.4, 5.6,3.4]], "hint": "Pulls the surface together to an edge."},
	"clay_twist": {"label": "Twist", "icon": [["a", 4,4,3, 20,200], ["a", 4,4,1.5, 200,380], ["l", 6.8,5, 7.4,3.8], ["l", 6.8,5, 5.6,4.4]], "hint": "Turns the clay in the brush."},
	"clay_cut": {"label": "Cut clay", "icon": [["a", 4,4,3, 100,280], ["l", 5.4,0.6, 2.8,7.4], ["d", 6.6,3], ["d", 5.8,5.4]], "hint": "Removes the clay on one side of a plane."},
	"clay_tip": {"label": "Shape of the tip", "icon": [["c", 2.2,2.4,1.5], ["l", 4.6,0.9, 7.4,0.9, 7.4,3.7, 4.6,3.7, 4.6,0.9], ["l", 2.6,5.2, 5.4,5.2, 5.4,7.4, 2.6,7.4, 2.6,5.2]], "hint": "Selects a ball, a cube, a cylinder or your own stamp."},
	"clay_mask": {"label": "Mask", "icon": [["a", 4,4,3.2, 0,360], ["l", 2,2.6, 5.4,6], ["l", 1.4,4.2, 3.8,6.6], ["l", 3.2,1.6, 6.4,4.8]], "hint": "Protects an area. The brushes do not change it."},
	"clay_mask_invert": {"label": "Invert mask", "icon": [["a", 4,4,3.2, 0,360], ["l", 4,0.8, 4,7.2], ["l", 4,2.4, 6.6,2.4], ["l", 4,4, 7.2,4], ["l", 4,5.6, 6.6,5.6]], "hint": "Protects the free area, and makes the protected area free."},
	"clay_mask_grow": {"label": "Grow mask", "icon": [["c", 4,4,1.4], ["a", 4,4,3, 0,360], ["l", 5.4,4, 7,4], ["l", 2.6,4, 1,4]], "hint": "Makes the protected area larger."},
	"clay_mask_clear": {"label": "Clear mask", "icon": [["a", 4,4,3.2, 0,360], ["l", 2.6,2.6, 5.4,5.4], ["l", 5.4,2.6, 2.6,5.4]], "hint": "Removes the full mask."},
	"clay_mirror": {"label": "Mirror clay", "icon": [["l", 4,0.8, 4,2], ["l", 4,3, 4,5], ["l", 4,6, 4,7.2], ["a", 3,4,2.2, 90,270], ["a", 5,4,2.2, -90,90]], "hint": "Makes the same change on the other side."},
	"clay_solid": {"label": "Add solid to clay", "icon": [["l", 0.8,3.4, 4.2,3.4, 4.2,6.8, 0.8,6.8, 0.8,3.4], ["a", 5,3.4,2.4, 170,440]], "hint": "Adds the shape of a solid to the clay."},
	"clay_subtract": {"label": "Cut solid from clay", "icon": [["a", 4,4,3.2, 0,270], ["l", 4,0.8, 4,4, 7.2,4]], "hint": "Removes the shape of a solid from the clay."},
	"clay_to_solid": {"label": "Make solid from clay", "icon": [["a", 2.4,4,1.8, 0,360], ["l", 4.6,4, 5.4,4], ["l", 5.6,2.6, 7.4,2.6, 7.4,5.4, 5.6,5.4, 5.6,2.6]], "hint": "Makes a solid with flat faces for the part."},
	"clay_finer": {"label": "Finer clay", "icon": [["l", 1,1, 7,1, 7,7, 1,7, 1,1], ["l", 3,1, 3,7], ["l", 5,1, 5,7], ["l", 1,3, 7,3], ["l", 1,5, 7,5]], "hint": "Makes smaller details possible. The clay is then slower."},
	"clay_coarser": {"label": "Less fine clay", "icon": [["l", 1,1, 7,1, 7,7, 1,7, 1,1], ["l", 4,1, 4,7], ["l", 1,4, 7,4]], "hint": "Makes the clay faster, with fewer details."},
	"clay_size": {"label": "Size of the clay", "icon": [["l", 1,2, 1,6], ["l", 7,2, 7,6], ["l", 1,4, 7,4], ["l", 2.2,3, 1,4, 2.2,5], ["l", 5.8,3, 7,4, 5.8,5]], "hint": "Sets the size of the full clay."},
	"clay_place": {"label": "Move all clay", "icon": [["l", 4,0.8, 4,7.2], ["l", 0.8,4, 7.2,4], ["c", 4,4,1.6]], "hint": "Moves and turns the full clay."},
	"clay_smooth_all": {"label": "Smooth all", "icon": [["c", 4,4,3.2], ["l", 2.2,4.4, 3.2,3.6, 4.4,3.4, 5.8,4]], "hint": "Makes the full surface smoother."},
	"clay_loose": {"label": "Remove loose pieces", "icon": [["c", 3,4.6,2.2], ["d", 6.4,1.6], ["d", 7,3.4], ["d", 5.2,1]], "hint": "Removes small pieces that do not touch the clay."},
	"clay_color": {"label": "Color of the clay", "icon": [["c", 4,4,3.2], ["d", 2.6,3], ["d", 5,2.6], ["d", 5.6,4.8]], "hint": "Sets the next color."},
	"clay_hollow": {"label": "Hollow", "icon": [["c", 4,4,3.2], ["c", 4,4,2]], "hint": "Makes an empty space in the clay, or fills it again."},
	"clay_hole": {"label": "Hole for resin", "icon": [["a", 4,4,3.2, -250,70], ["a", 4,4,2, -235,55], ["l", 4,5, 4,7.6], ["l", 3.2,6.8, 4,7.6, 4.8,6.8]], "hint": "Makes an opening to the empty space."},
	"clay_inside": {"label": "Show the wall", "icon": [["a", 4,4,3.2, 90,270], ["a", 4,4,2, 90,270], ["l", 4,0.8, 4,2], ["l", 4,6, 4,7.2], ["l", 5.4,0.8, 5.4,7.2]], "hint": "Cuts the view, so that you see the wall and the empty space."},
	"clay_part": {"label": "Show the solids", "icon": [["l", 1,2.6, 4,1, 7,2.6, 7,5.8, 4,7.4, 1,5.8, 1,2.6], ["l", 1,2.6, 4,4.2, 7,2.6], ["l", 4,4.2, 4,7.4]], "hint": "Shows or hides the solids of the part."},
	"clay_build": {"label": "Build up", "icon": [["l", 0.8,7, 7.2,7], ["l", 1.4,5.4, 6.6,5.4], ["l", 2.2,3.8, 5.8,3.8], ["l", 4,2.6, 4,0.6], ["l", 3,1.6, 4,0.6, 5,1.6]], "hint": "Adds layers that follow the surface, or carves them away."},
	"clay_scrape": {"label": "Scrape", "icon": [["l", 0.8,5.4, 7.2,5.4], ["a", 3,5.4,1.6, 180,360], ["l", 5.2,0.8, 7.2,2.8, 5.4,4.6, 3.4,2.6, 5.2,0.8]], "hint": "Removes the hills of an area, or fills its hollows."},
	"clay_nudge": {"label": "Nudge", "icon": [["l", 0.8,6.6, 2.4,6.6, 4.4,2.6, 5.4,4.4, 7.2,6.6], ["l", 0.8,2, 3,2], ["l", 2.2,1.2, 3,2, 2.2,2.8]], "hint": "Pushes the surface in the direction of your hand."},
	"clay_texture": {"label": "Texture", "icon": [["a", 2.2,2.4,1.2, 0,360], ["a", 5.6,2.2,1.2, 0,360], ["a", 3.9,4.6,1.2, 0,360], ["a", 1.8,6.4,0.9, 0,360], ["a", 6.2,6,1.1, 0,360]], "hint": "Adds a pattern to the surface, such as skin, scales or stone."},
	"clay_pattern": {"label": "Pattern of the texture", "icon": [["l", 1,1, 7,1, 7,7, 1,7, 1,1], ["l", 1,4, 4,1], ["l", 1,7, 7,1], ["l", 4,7, 7,4]], "hint": "Selects the pattern for Texture."},
	"clay_line": {"label": "Line of clay", "icon": [["c", 1.8,6.2,1.1], ["c", 6.4,1.6,0.7], ["l", 1,5.4, 5.9,1.1], ["l", 2.6,7, 6.9,2.1]], "hint": "Makes a straight tube between two points."},
	"clay_steady": {"label": "Steady stroke", "icon": [["d", 1.2,6.4], ["l", 1.2,6.4, 3,4, 5,2.8], ["c", 6.2,2.2,1.2]], "hint": "The brush follows your hand slowly, for clean lines."},
	"clay_around": {"label": "Repeat around an axis", "icon": [["d", 4,4], ["c", 4,1.3,0.8], ["c", 6.3,2.7,0.8], ["c", 6.3,5.3,0.8], ["c", 4,6.7,0.8], ["c", 1.7,5.3,0.8], ["c", 1.7,2.7,0.8]], "hint": "Makes each change at some places around the vertical axis."},
	"clay_mask_shrink": {"label": "Smaller mask", "icon": [["c", 4,4,1.4], ["a", 4,4,3.2, 0,360], ["l", 7.2,4, 5.8,4], ["l", 0.8,4, 2.2,4]], "hint": "Makes the protected area smaller."},
	"clay_mask_soft": {"label": "Softer mask", "icon": [["c", 4,4,1.2], ["a", 4,4,2.2, 0,100], ["a", 4,4,2.2, 180,280], ["a", 4,4,3.2, 60,160], ["a", 4,4,3.2, 240,340]], "hint": "Makes the border of the mask wider, for a soft joint."},
	"clay_shell": {"label": "Shell from the mask", "icon": [["a", 4,5.4,3.4, 190,350], ["a", 4,5.4,2.4, 190,350], ["l", 0.7,4.8, 1.6,5], ["l", 7.3,4.8, 6.4,5]], "hint": "Makes armor or a cover from the area with the mask."},
	"clay_pose": {"label": "Pose", "icon": [["c", 4,1.4,0.9], ["l", 4,2.4, 4,5], ["l", 4,5, 2.4,7.4], ["l", 4,5, 5.6,7.4], ["l", 4,3.2, 1.6,4.4], ["l", 4,3.2, 6.6,1.6]], "hint": "Moves and turns all clay without the mask."},
	"clay_bend": {"label": "Bend clay", "icon": [["a", 7,7,5.8, 180,270], ["a", 7,7,3.6, 180,270], ["l", 1.2,7, 3.4,7], ["l", 7,1.2, 7,3.4]], "hint": "Bends all of the clay by an angle."},
	"clay_twist_all": {"label": "Twist all", "icon": [["l", 2,0.8, 6,2.9, 2,5, 6,7.2], ["l", 6,0.8, 2,2.9, 6,5, 2,7.2]], "hint": "Twists all of the clay by an angle."},
	"clay_taper": {"label": "Taper clay", "icon": [["l", 1,7, 7,7, 5.2,1, 2.8,1, 1,7]], "hint": "Makes one end of the clay smaller or larger."},
	"clay_stretch": {"label": "Stretch clay", "icon": [["l", 2.4,2.4, 5.6,2.4, 5.6,5.6, 2.4,5.6, 2.4,2.4], ["l", 4,2, 4,0.6], ["l", 4,6, 4,7.4], ["l", 3.2,1.4, 4,0.6, 4.8,1.4], ["l", 3.2,6.6, 4,7.4, 4.8,6.6]], "hint": "Makes the clay longer or shorter in one direction."},
	"clay_divide": {"label": "Divide clay", "icon": [["a", 3.4,4,2.8, 90,270], ["l", 3.4,1.2, 3.4,6.8], ["a", 4.8,4,2.8, -90,90], ["l", 4.8,1.2, 4.8,6.8]], "hint": "Makes two sculptures with a plane."},
	"clay_paint": {"label": "Paint", "icon": [["l", 6.8,0.8, 7.2,1.2, 4,4.8, 3.2,4, 6.8,0.8], ["a", 2.4,5.6,1.3, 0,360], ["l", 0.8,7.2, 1.6,6.6]], "hint": "Adds a color to the surface, or removes it."},
	"clay_ink": {"label": "Select a color", "icon": [["a", 4,4,3.2, 0,360], ["d", 2.4,3], ["d", 4,2], ["d", 5.6,3], ["d", 2.6,5], ["a", 5.2,5.4,0.8, 0,360]], "hint": "Selects the color for Paint and for new clay."},
	"clay_pick": {"label": "Pick a color", "icon": [["l", 1,7, 1.4,5.6, 4.6,2.4, 5.6,3.4, 2.4,6.6, 1,7], ["l", 4.2,1.8, 6.2,3.8], ["l", 5.4,2.6, 6.8,1.2]], "hint": "Takes the color from a point of the clay."},
	"clay_blend": {"label": "Soften colors", "icon": [["a", 2.8,4,2, 90,270], ["a", 5.2,4,2, -90,90], ["l", 3,2, 3,2.8], ["l", 4,3, 4,5], ["l", 5,5.2, 5,6]], "hint": "Makes the border between two colors soft."},
	"clay_paint_all": {"label": "Paint all", "icon": [["l", 1.6,2.8, 5,1, 7,4.4, 3.6,6.2, 1.6,2.8], ["l", 1.6,2.8, 7,4.4], ["d", 1.2,5], ["d", 1,6.6]], "hint": "Gives the color to all clay without the mask."},
	"clay_done": {"label": "Finish sculpture", "icon": [["l", 1,4.4, 3.2,6.6, 7,1.6]], "hint": "Keeps the sculpture in the part and goes back."},
}
const NAME := "clay"
const END := "clay_done"
const ALSO := ["save", "save_as"]   # Commands of the app that also operate in this mode
const WHEEL := [
	"clay_add",
	["Shape", "clay_inflate", ["clay_inflate", "clay_crease", "clay_pinch", "clay_twist", "clay_flatten", "clay_cut"]],
	"clay_smooth",
	["Solids", "clay_subtract", ["clay_solid", "clay_hollow", "clay_subtract", "clay_hole", "clay_to_solid", "clay_inside", "clay_part", "clay_shell"]],
	"clay_done",
	["Sculpture", "clay_place", ["clay_place", "clay_size", "clay_finer", "clay_smooth_all", "clay_coarser", "clay_loose", "clay_color", ["Deform", "clay_pose", ["clay_pose", "clay_bend", "clay_stretch", "clay_twist_all", "clay_taper", "clay_divide", "clay_mask_soft", "clay_mask_shrink"]]]],
	"clay_move",
	["Brush", "clay_mirror", ["clay_mirror", "clay_mask", "clay_mask_invert", "clay_mask_grow", "clay_tip", "clay_mask_clear",
		["Surface", "clay_build", ["clay_build", "clay_scrape", "clay_texture", "clay_pattern", "clay_nudge", "clay_line", "clay_steady", "clay_around"]],
		["Paint", "clay_paint", ["clay_paint", "clay_ink", "clay_pick", "clay_blend", "clay_paint_all"]]]],
]
## More words that a user can say in the sculpt mode.
const SPOKEN := {
	"add clay": "clay_add",
	"add": "clay_add",
	"smooth": "clay_smooth",
	"move": "clay_move",
	"grab": "clay_move",
	"pull": "clay_move",
	"make thicker": "clay_inflate",
	"flat": "clay_flatten",
	"line": "clay_crease",
	"swirl": "clay_twist",
	"cut": "clay_cut",
	"tip": "clay_tip",
	"change tip": "clay_tip",
	"protect": "clay_mask",
	"invert": "clay_mask_invert",
	"larger mask": "clay_mask_grow",
	"remove mask": "clay_mask_clear",
	"stamp": "clay_tip",
	"my shape": "clay_tip",
	"mirror": "clay_mirror",
	"symmetry": "clay_mirror",
	"add solid": "clay_solid",
	"cut solid": "clay_subtract",
	"subtract": "clay_subtract",
	"make solid": "clay_to_solid",
	"make hollow": "clay_hollow",
	"hole": "clay_hole",
	"opening": "clay_hole",
	"cut view": "clay_inside",
	"wall": "clay_inside",
	"more detail": "clay_finer",
	"finer": "clay_finer",
	"less detail": "clay_coarser",
	"size": "clay_size",
	"move sculpture": "clay_place",
	"change color": "clay_color",
	"next color": "clay_color",
	"show solids": "clay_part",
	"hide solids": "clay_part",
	"build": "clay_build",
	"add layers": "clay_build",
	"scrape clay": "clay_scrape",
	"polish": "clay_scrape",
	"push the surface": "clay_nudge",
	"smear": "clay_nudge",
	"add texture": "clay_texture",
	"pattern": "clay_pattern",
	"straight line": "clay_line",
	"tube": "clay_line",
	"steady": "clay_steady",
	"steady hand": "clay_steady",
	"repeat around": "clay_around",
	"radial symmetry": "clay_around",
	"shrink mask": "clay_mask_shrink",
	"soft mask": "clay_mask_soft",
	"blur mask": "clay_mask_soft",
	"make shell": "clay_shell",
	"make armor": "clay_shell",
	"pose clay": "clay_pose",
	"move free clay": "clay_pose",
	"bend": "clay_bend",
	"taper": "clay_taper",
	"stretch": "clay_stretch",
	"divide": "clay_divide",
	"split clay": "clay_divide",
	"paint clay": "clay_paint",
	"paint brush": "clay_paint",
	"select color": "clay_ink",
	"choose a color": "clay_ink",
	"palette": "clay_ink",
	"pick color": "clay_pick",
	"take this color": "clay_pick",
	"blend colors": "clay_blend",
	"paint everything": "clay_paint_all",
	"finish": "clay_done",
	"done": "clay_done",
}
## Words for functions that are not on the wheel
const SPOKEN_ONLY := {
	"remove clay": "say_remove",
	"remove": "say_remove",
	"erase": "say_remove",
	"carve clay": "say_carve",
	"carve": "say_carve",
	"fill hollows": "say_fill",
	"fill the hollows": "say_fill",
	"sharpen details": "say_sharpen",
	"sharpen": "say_sharpen",
	"paint red": "say_red",
	"red paint": "say_red",
	"paint orange": "say_orange",
	"orange paint": "say_orange",
	"paint yellow": "say_yellow",
	"yellow paint": "say_yellow",
	"paint green": "say_green",
	"green paint": "say_green",
	"paint blue": "say_blue",
	"blue paint": "say_blue",
	"paint purple": "say_purple",
	"purple paint": "say_purple",
	"paint pink": "say_pink",
	"pink paint": "say_pink",
	"paint brown": "say_brown",
	"brown paint": "say_brown",
	"paint white": "say_white",
	"white paint": "say_white",
	"paint black": "say_black",
	"black paint": "say_black",
	"remove paint": "say_no_paint",
	"remove color": "say_no_paint",
	"larger brush": "say_larger",
	"bigger brush": "say_larger",
	"larger": "say_larger",
	"bigger": "say_larger",
	"smaller brush": "say_smaller",
	"smaller": "say_smaller",
	"size of the brush": "say_brush",
	"brush size": "say_brush",
	"new sculpture": "say_new",
	"new clay": "say_new",
	"start again": "say_new",
	"start over": "say_new",
	"delete sculpture": "say_delete",
	"delete the sculpture": "say_delete",
	"delete clay": "say_delete",
	"delete all": "say_delete",
	"delete everything": "say_delete",
	"delete": "say_delete",
	"clear clay": "say_delete",
	"clear all": "say_delete",
	"close sculpture": "clay_done",
	"leave sculpture": "clay_done",
}
const BRUSH_MIN := 0.002        # Radius of the brush, in metres in the room
const BRUSH_MAX := 0.15
## The brush tools: the name in the library, and the function after a push of A. "" is no second function.
const BRUSH := {"clay_add": ["clay", "remove clay", "add clay"], "clay_smooth": ["smooth", "make the details stronger", "smooth the surface"], "clay_move": ["move", "", ""], "clay_inflate": ["inflate", "make thinner", "make thicker"],
	"clay_flatten": ["flatten", "", ""], "clay_crease": ["crease", "make a ridge", "make a groove"], "clay_pinch": ["pinch", "spread", "pinch"], "clay_twist": ["twist", "turn right", "turn left"],
	"clay_mask": ["mask", "remove the mask", "protect the clay"], "clay_build": ["build", "carve layers away", "add layers"], "clay_scrape": ["scrape", "fill the hollows", "remove the hills"],
	"clay_nudge": ["nudge", "", ""], "clay_texture": ["texture", "press the pattern in", "add the pattern"],
	"clay_paint": ["paint", "remove the paint", "paint"], "clay_blend": ["blend", "", ""]}
const BUSY := {"load": "Open the sculpture", "solid": "Calculate the solid", "resolution": "Change the resolution", "place": "Move the clay", "smooth": "Smooth the clay", "loose": "Find loose pieces", "cut": "Cut the clay", "write": "Calculate the triangles", "ball": "Make the clay", "inside": "Calculate the empty space", "pose": "Move the free clay", "deform": "Change the shape of the clay", "divide": "Divide the clay", "shell": "Make the shell"}
const FULL := "The memory for the clay is full. The app makes the clay less fine: %d %%."
## The function of a sculpture in the final part
const HOW := {"add": "Join", "cut": "Cut", "common": "Intersect", "": "Separate"}
const TIPS := ["ball", "cube", "cylinder", "stamp"]
const STAMP := 3                # The number of the stamp in TIPS
const STAMPS := 5               # The app keeps this number of stamps.
const STAMP_MOST := 50000       # Triangles of a stamp
const PICK := "pick_stamp"      # The user selects a solid for a stamp.
const COLORS := ["c27f61", "d9c9b0", "7f9fb8", "8db07a", "b98ac2", "8a8f98"]
const C_ADD := Color("ffb22e")
const C_REMOVE := Color("6db6ff")
const MOST := 10000000          # Triangles after "Finer clay". The display does not need this limit (levels of detail), but the calculation of finer clay takes too long with more.
const FAST := 4000000           # Triangles. With more, "Less fine clay" uses two times the step, because this is much faster.
const HOLLOW_MOST := 600000     # Triangles of clay that the app makes finer for a thin wall
const FINE := 1.4               # One step of the resolution
const SOLID_MOST := 4000        # Triangles of a solid for the CAD core. With more, its commands are too slow.
const KEEP := 20.0              # The part gets the clay after this time without a change, in seconds.
const KEEP_MOST := 120.0         # If the user does not stop, the part gets the clay after this time, between two strokes.
const STRAIGHT := 5.0           # The cut plane becomes parallel to a main plane below this angle, in degrees.

var ui: Node
var active := false
var tool := "clay_add"
var reverse := false
var mirror := false
var tip := 0
var radius := 0.02              # Of the brush, in metres in the room
var reach := 0.1
var show_part := true
var node: Node3D                # The VrClay that the user shapes
var id := 0                     # Its number in the part. 0: the part does not have it.
var state := {}
var can_undo := false
var can_redo := false
var views := {}                 # Number -> {node, stamp, color}
var replaced := {}              # Solids that are not visible, because a visible sculpture is a copy of them
var display := Display.new()    # Limits the triangles of the display.
var viewing := false            # The final part is visible in place of its objects.
var working := false            # The library calculates the final part.

var _stroke := false
var _color := COLORS[0]
var _mirror_x := 0.0
var _slow := SlowHand.new()
var _hold: Variant = null       # "Move all clay": the hand and the clay at the start
var _ball: MeshInstance3D       # The brush
var _plane: MeshInstance3D      # The cut plane, or the mirror plane
var _kept := -1                 # Version of the clay that the part has
var _seen := -1                 # Last version, and the time without a change
var _still := 0.0
var _unkept := 0.0              # The time since the first change that the part does not have
var _commit := ""               # "": no. "keep": the part gets the clay. "done": then the mode stops.
var _replaces: Array = []       # The solids of the new clay
var _title := ""               # The name of the new clay, or "" for the usual name
var _to_solid := false          # The next file is for the CAD core.
var _tick_t := 0.0
var _final: Array[MeshInstance3D] = []
var _last := 0                  # The last sculpture that the part got
var _text := ""                 # About the final part
var _turn := 0                  # A new number stops the last calculation of the final part.
var stamps: Array = []          # The newest one is first: {name, faces, mesh}. The largest size of the faces is 2, and the middle is at 0.
var stamp_on_surface := true    # The direction of a stamp: the surface, or the hand
var stamps_path := "user://stamps.dat"
var _stamps_read := false
var _stamp_at: Variant = null   # Position of the next stamp in the clay
var _wall := 2.0                # The last thickness and the last diameter that the user typed
var _hole := 4.0
var _rings: Array[MeshInstance3D] = []   # The openings
var _ring: MeshInstance3D       # The next opening
var _shown_holes: Array = []
var _inside: MeshInstance3D     # The clay with its empty space
var _inside_of := -1            # Version of the clay in this view. -1: none
var _inside_wait := false
var _inside_text := ""
var more := More.new(self)      # More tools
var paint := Paint.new(self)    # The colors
var _loads := 0                  # Number of the last file for a node

static func available() -> bool:
	return ClassDB.class_exists("VrClay")

static func phrases() -> Dictionary:
	var out := {}
	for i: String in LIST:
		out[(LIST[i]["label"] as String).to_lower()] = i
	out.merge(SPOKEN, true)
	out.merge(SPOKEN_ONLY, true)
	return out

# --- The sculptures of the part ---

func _make(color: String) -> Dictionary:
	var n: Node3D = ClassDB.instantiate("VrClay")
	AppLog.watch(n, "clay")
	var m := ShaderMaterial.new()
	m.shader = load("res://sculpt/clay.gdshader")
	m.set_shader_parameter("color", Color(color))
	n.set("material", m)
	ui.model.add_child(n)
	n.connect("finished", _on_finished.bind(n))
	return {"node": n, "stamp": 0, "color": color}

func _nodes() -> Array:
	return views.values().map(func(v: Dictionary) -> Node: return v["node"])

## Call in each frame, also if the mode is not active.
func update_display() -> void:
	if not views.is_empty() and display.update(_nodes(), ui.eye(), -ui.head.basis.z, active):
		ui.toast("The picture was slow, so the app shows the clay with fewer triangles. The clay does not change.")

func _drop(i: int) -> void:
	if views.has(i):
		_turn += 1
		working = false
		(views[i]["node"] as Node).queue_free()
		views.erase(i)

## Shows the sculptures of the document. A different stamp tells that the data is different, for example after Undo.
func load_state(st: Dictionary) -> void:
	replaced.clear()
	for s: Dictionary in st.get("sculptures", []):
		if not s["hidden"]:
			for b: Variant in s["replaces"]:
				replaced[int(b)] = true
	if not available():
		return
	var there := {}
	for s: Dictionary in st.get("sculptures", []):
		var i := int(s["id"])
		there[i] = true
		if not views.has(i):
			views[i] = _make(_color_of(s))
		var v: Dictionary = views[i]
		if v["stamp"] != int(s["stamp"]):
			v["stamp"] = int(s["stamp"])
			_loads += 1
			var path := OS.get_cache_dir().path_join("occucad_clay_load_%d_%d.txt" % [OS.get_process_id(), _loads])
			var r: Dictionary = ui.cad.exec({"cmd": "sculpture.get", "sculpture": i, "path": path})
			if r.get("ok", false):
				v["bad"] = false
				v["node"].call("exec", {"cmd": "load", "path": path, "remove": true})
		if not (active and i == id):
			if v["color"] != _color_of(s):
				v["color"] = _color_of(s)
				(v["node"].get("material") as ShaderMaterial).set_shader_parameter("color", Color(v["color"]))
	if active and id != 0 and not there.has(id):   # A different part
		_stop()
	for i: int in views.keys():
		if not there.has(i) and not (active and i == id):
			_drop(i)

static func _color_of(s: Dictionary) -> String:
	return str(s["color"]).trim_prefix("#") if str(s.get("color", "")) != "" else COLORS[0]

func _data(i: int) -> Dictionary:
	for s: Dictionary in ui.state.get("sculptures", []):
		if int(s["id"]) == i:
			return s
	return {}

## The sculptures that are not hidden
func listed() -> Array:
	return ui.state.get("sculptures", []).filter(func(s: Dictionary) -> bool: return not s["hidden"] and views.has(int(s["id"])))

## The nearest point of the visible sculptures on a ray in the model, or null. The library answers in a later frame.
func point_on(o: Vector3, d: Vector3) -> Variant:
	var out: Variant = null
	for s: Dictionary in listed():
		var n: Node = views[int(s["id"])]["node"]
		var st: Dictionary = n.call("get_state")
		if st.get("hit", false) and (out == null or o.distance_to(st["point"]) < o.distance_to(out)) and d.angle_to(st["point"] - o) < 0.05:
			out = st["point"]
		n.call("exec", {"cmd": "point", "from": o, "direction": d})
	return out

## The box around the visible sculptures. Its size is 0 if there are none.
func box() -> AABB:
	var all := AABB()
	for s: Dictionary in listed():
		var b: AABB = views[int(s["id"])]["node"].call("get_state")["box"]
		if b.size != Vector3.ZERO:
			all = b if all.size == Vector3.ZERO else all.merge(b)
	return all

## The user cannot see the solids now.
func hides_part() -> bool:
	return viewing or (active and not show_part)

## Each frame. off: the user sees only the scan.
func show_with(off: bool) -> void:
	for i: int in views:
		(views[i]["node"] as Node3D).visible = not off and not viewing and not (active and views[i]["node"] == node and _sees_inside()) and (active and views[i]["node"] == node or not _data(i).get("hidden", false))

## Box for the function "Fit view"
func bounds() -> AABB:
	var b: AABB = node.call("get_state")["box"] if node != null else AABB()
	return b if b.size != Vector3.ZERO else AABB(Vector3(-50, -50, -50), Vector3(100, 100, 100))

# --- The final part ---

func _result(n: Node, cmd: String) -> Dictionary:
	while true:
		var a: Array = await n.finished
		if a[0] == cmd:
			return a[1]
	return {}

## Combines the solids and the visible sculptures. They do not change. done gets {objects, unused}, or {} after an error.
## An object has: parts (numbers), name, color, body (its first solid, or 0), changed, path (a file with triangles, or ""), mesh (only with show).
func final(show: bool, done: Callable) -> void:
	if working:
		ui.toast("The app still calculates the final part.", true)
		return
	working = true
	_turn += 1
	var turn := _turn
	var dir := OS.get_cache_dir()
	var parts: Array = []
	var error := ""
	var closed: Array = []
	for b: int in ui.part.bodies:
		if ui.part.bodies[b]["full"] and not replaced.has(b) and error == "":
			var p := dir.path_join("occucad_solid_%d.ply" % b)
			var e: Dictionary = ui.cad.exec({"cmd": "export", "path": p, "body": b})
			parts.append({"id": b, "path": p, "solid": true})
			error = "" if e.get("ok", false) else str(e.get("error", ""))
	for s: Dictionary in listed():
		if error != "":
			break
		var i := int(s["id"])
		if views[i].get("bad", false):
			error = BAD % s["name"]
			break
		var n: Node = views[i]["node"]
		var p := dir.path_join("occucad_clay_%d.ply" % i)
		n.call("exec", {"cmd": "write", "path": p, "color": Color(_color_of(s))})
		var w: Dictionary = await _result(n, "write")
		if turn != _turn:
			return
		parts.append({"id": i, "path": p, "solid": false, "how": s["how"]})
		if w.has("step") and not show:
			ui.toast("%s is very large. In the file, its smallest detail is approximately %s." % [s["name"], U.length(float(w["step"]) * 2.0)])
		if int(w.get("closed", 0)) > 0:
			closed.append(s["name"])
		error = "" if w.get("ok", false) else str(w.get("error", ""))
	var r := {}
	if error == "":
		var n: Node = ClassDB.instantiate("VrClay")
		ui.model.add_child(n)
		n.call("exec", {"cmd": "combine", "parts": parts, "folder": dir, "show": show, "most": display.most})
		r = await _result(n, "combine")
		n.queue_free()
		if turn != _turn:
			return
		error = "" if r.get("ok", false) else str(r.get("error", ""))
	working = false
	var files := parts.map(func(q: Dictionary) -> String: return q["path"])
	if error != "":
		ui.toast(error, true)
		done.call({})
	else:
		for o: Dictionary in r["objects"]:
			var first := int(o["parts"][0])
			var solid: bool = ui.part.bodies.has(first)
			o["body"] = first if solid else 0
			o["name"] = ui.part.solid_name(first) if solid else str(_data(first)["name"])
			o["color"] = str(ui.part.look(first).get("color", "")) if solid else "#" + _color_of(_data(first))
			if not o.has("path"):
				o["path"] = "" if solid else files[parts.find_custom(func(q: Dictionary) -> bool: return q["id"] == first)]
			elif not o["path"] in files:
				files.append(o["path"])
		r["unused"] = r["unused"].map(func(i: int) -> String: return str(_data(i)["name"]))
		r["closed"] = closed
		done.call(r)
	for p: String in files:
		DirAccess.remove_absolute(p)

## A sculpture with "Cut" or "Intersect" that touches no solid, and a hollow sculpture without an opening
static func unused_text(r: Dictionary) -> String:
	return ("" if (r["unused"] as Array).is_empty() else " No effect, because it touches no solid: %s." % ", ".join(r["unused"])) + ("" if (r.get("closed", []) as Array).is_empty() else " Resin stays inside, because there is no opening: %s." % ", ".join(r["closed"]))

func view_final() -> void:
	if listed().is_empty():
		ui.toast("Make a sculpture first. The final part combines the solids and the sculptures.", true)
		return
	ui.toast("The app calculates the final part.")
	final(true, func(r: Dictionary) -> void:
		if r.is_empty() or active or ui.active != 0:
			return
		stop_view()
		for o: Dictionary in r["objects"]:
			var m := MeshInstance3D.new()
			var a := ArrayMesh.new()
			a.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, o["mesh"])
			m.mesh = a
			var c := ShaderMaterial.new()   # It also shows the paint.
			c.shader = load("res://sculpt/clay.gdshader")
			c.set_shader_parameter("color", Color(o["color"]) if o["color"] != "" else Color("9fb2c4"))
			m.material_override = c
			ui.model.add_child(m)
			_final.append(m)
		viewing = true
		ui._toast_t = 0.0
		var n: int = r["objects"].size()
		_text = "The final part: %s.%s" % ["1 object" if n == 1 else "%d objects" % n, unused_text(r)])

func stop_view() -> void:
	viewing = false
	for m in _final:
		m.queue_free()
	_final.clear()

# --- Start and stop ---

## New clay: a ball. It is in the middle of an empty part, or above the solids.
func start() -> void:
	if not _ready():
		return
	var r := 40.0
	var at := Vector3.ZERO
	var b := _solids_box()
	var clay := box()
	if clay.size != Vector3.ZERO:   # The ball must not be inside a different sculpture.
		b = clay if b.size == Vector3.ZERO else b.merge(clay)
	if b.size != Vector3.ZERO:
		r = maxf(5.0, b.get_longest_axis_size() * 0.25)
		at = Vector3(b.get_center().x, b.get_center().y, b.end.z + r)
	_new(r / 65.0)
	_replaces = []
	node.call("exec", {"cmd": "ball", "center": at, "radius": r})   # The user sees the progress. The display must not wait for the clay.
	_enter()
	if b.size == Vector3.ZERO:
		view_box(AABB(at - Vector3.ONE * r, Vector3.ONE * r * 2.0))

## New clay with the shape of these solids. The solids do not change.
func start_from(list: Array) -> void:
	if not _ready():
		return
	var faces := PackedVector3Array()
	for i: int in list:
		faces.append_array((ui.part.bodies[i]["mesh"] as Mesh).get_faces())
	if faces.is_empty():
		ui.toast("Select a solid first.", true)
		return
	start_from_faces(faces, "", list)
	ui.toast("The clay is a copy of the solid. The solid did not change, but it is hidden now.")

## New clay from the triangles of a closed surface, for example from a scan. title: its name in the history. replaces: the solids to hide.
func start_from_faces(faces: PackedVector3Array, title := "", replaces: Array = []) -> bool:
	if not _ready() or faces.is_empty():
		return false
	var b := AABB(faces[0], Vector3.ZERO)
	for p in faces:
		b = b.expand(p)
	_new(maxf(0.01, b.get_longest_axis_size() / 150.0))
	node.call("exec", {"cmd": "solid", "faces": faces})
	_replaces = replaces.duplicate()
	_title = title
	_enter()
	view_box(b)
	_keep("keep")
	return true

func edit(i: int) -> void:
	if not _ready() or not views.has(i):
		return
	if views[i].get("bad", false):   # The part keeps the data as it is.
		ui.toast(BAD % _data(i)["name"], true)
		return
	id = i
	node = views[i]["node"]
	_color = views[i]["color"]
	_enter()

func _ready() -> bool:
	if not available():
		ui.toast("This version of the app cannot make sculptures.", true)
	return available() and not active

func _solids_box() -> AABB:
	var b := AABB()
	for s: Dictionary in ui.part.bodies.values():
		if s["solid"]:
			var a := (s["mesh"] as Mesh).get_aabb()
			b = a if b.size == Vector3.ZERO else b.merge(a)
	return b

func _new(step: float) -> void:
	_drop(0)
	id = 0
	_title = ""
	_color = COLORS[0]
	views[0] = _make(_color)
	node = views[0]["node"]
	node.call("exec", {"cmd": "clear", "step": step})

func _enter() -> void:
	stop_view()
	active = true
	_to_solid = false
	tool = "clay_add"
	reverse = false
	mirror = false
	show_part = true
	_commit = ""
	_stroke = false
	_hold = null
	_still = 0.0
	_inside_of = -1
	_inside_wait = false
	_last = id
	_kept = -1 if id == 0 else int(node.call("get_state")["version"])
	_seen = _kept
	ui.exec({"cmd": "group.begin"})   # The next change is a new undo step of the part.
	ui.exec({"cmd": "group.end"})
	if _ball == null:
		_ball = _helper(16)
		_plane = _helper(15)
		var q := QuadMesh.new()
		q.size = Vector2.ONE
		_plane.mesh = q
	_read()

func view_box(b: AABB) -> void:
	ui.view.fit(b.get_center(), b.get_longest_axis_size() * 1.2, ui.head)

func _helper(priority: int) -> MeshInstance3D:
	var h := MeshInstance3D.new()
	var m := StandardMaterial3D.new()
	m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	m.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	m.cull_mode = BaseMaterial3D.CULL_DISABLED
	m.render_priority = priority
	h.material_override = m
	h.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	h.visible = false
	ui.model.add_child(h)
	return h

func _stop() -> void:
	active = false
	_stroke = false
	_hold = null
	_commit = ""
	if views.has(0):   # The part did not get this clay.
		_drop(0)
	if node != null and is_instance_valid(node):
		node.transform = Transform3D.IDENTITY
		_brush_on_clay(Vector3.ZERO, 0.0)
	_drop_inside()
	more.close()
	paint.close()
	_show_holes([])
	if _ring != null:
		_ring.queue_free()
		_ring = null
	node = null
	id = 0
	state = {}
	for h: MeshInstance3D in [_ball, _plane]:
		if h != null:
			h.visible = false
	ui.show_info(null, "", "")

## Gives the clay to the part. "done": the mode then stops.
func _keep(how: String) -> void:
	_end_stroke()
	if _commit != "":
		if how == "done":
			_commit = "done"
		return
	_commit = how
	node.call("exec", {"cmd": "data", "path": _data_file()})

## The data of a large sculpture goes through files, because a text in the app needs 4 bytes for each letter.
func _data_file() -> String:
	return OS.get_cache_dir().path_join("occucad_clay_data_%d.txt" % OS.get_process_id())

## Stops the mode. The part has the clay after this function. hide: the sculpture is then hidden.
func finish(hide := false) -> void:
	if not active:
		return
	_keep("done")
	_wait()
	if hide and _last != 0:
		ui.exec({"cmd": "sculpture.set", "sculpture": _last, "hidden": true})

## The headset can stop the app at any time after a pause. This gives the clay to the part immediately.
func keep_copy() -> void:
	if not active or node == null:
		return
	_read()
	if int(state["version"]) == _kept and not state["busy"] and not _stroke:
		return
	if _commit == "keep":   # This data does not have the last strokes.
		_end_stroke()
		_wait()
	_keep("keep")
	_wait()
	ui.save_needed.emit()

## Waits until the part has the clay. _on_data() can ask for the data a second time.
func _wait() -> void:
	for i in 3:
		if _commit == "" or node == null:
			return
		node.call("wait")

func _on_data(r: Dictionary) -> void:
	var how := _commit
	_commit = ""
	if not r.get("ok", false):
		ui.toast(str(r.get("error", "")), true)
		return
	if node.call("get_state")["empty"]:
		if how == "done":
			var gone := id
			_stop()
			if gone != 0:
				ui.exec({"cmd": "sculpture.delete", "sculpture": gone})
		return
	if int(r["version"]) != _kept or views[id]["color"] != _color_of(_data(id)):
		var cmd := {"cmd": "sculpture.set", "data_file": _data_file(), "color": "#" + _color, "hidden": false, "live": true, "format": r["format"]}
		if id != 0:
			cmd["sculpture"] = id
		else:
			cmd.merge({"how": "add", "replaces": _replaces})
			if _title != "":
				cmd["name"] = _title
		var a: Dictionary = ui.exec(cmd)
		DirAccess.remove_absolute(_data_file())
		if not a.get("ok", false):
			return   # The app shows the error, and the user keeps the clay.
		if id == 0:
			id = int(a["sculpture"])
			views[id] = views[0]
			views.erase(0)
		views[id]["stamp"] = int(a["stamp"])
		_last = id
		_kept = int(r["version"])
		_still = 0.0
		ui.sync()
	if how == "done" and active:
		_read()
		if int(state["version"]) != _kept or state["busy"]:   # The user changed the clay after the app asked for this data.
			_keep("done")
			return
		_stop()
		ui.toast("The sculpture is in the part. To change it again, open the history.")

# --- Commands ---

func undo() -> bool:
	return _step("undo")
func redo() -> bool:
	return _step("redo")
func _step(cmd: String) -> bool:
	_end_stroke()
	_drop_hold()
	_read()
	if not (can_undo if cmd == "undo" else can_redo):
		ui.toast("There is no earlier step of the clay. To go back in the part, select Finish sculpture first." if cmd == "undo" else "There is no step to do again.", true)
		return false
	node.call("exec", {"cmd": cmd})
	return true

func can(i: String) -> bool:
	match i:
		"clay_solid", "clay_subtract":
			return not _solids().is_empty()
		"clay_part":
			return not ui.part.bodies.is_empty()
		"clay_to_solid", "clay_size", "clay_place", "clay_loose", "clay_smooth_all", "clay_cut", "clay_hollow", "clay_mask", "clay_mask_invert", "clay_build", "clay_scrape", "clay_nudge", "clay_texture", "clay_around", "clay_bend", "clay_twist_all", "clay_taper", "clay_stretch", "clay_divide", "clay_paint", "clay_blend", "clay_pick", "clay_paint_all":
			return not state.get("empty", true)
		"clay_mask_grow", "clay_mask_clear", "clay_mask_shrink", "clay_mask_soft", "clay_shell", "clay_pose":
			return state.get("mask", false)
		"clay_hole", "clay_inside":
			return not state.get("empty", true) and float(state.get("wall", 0.0)) > 0.0
	return true

## The visible solids
func _solids() -> Array:
	return ui.part.bodies.keys().filter(func(b: int) -> bool: return ui.part.bodies[b]["solid"])

func action(i: String) -> void:
	_end_stroke()
	_drop_hold()
	if not can(i):
		ui.toast("There is no mask. Select Mask first, and paint on the clay." if i in ["clay_mask_grow", "clay_mask_clear", "clay_mask_shrink", "clay_mask_soft", "clay_shell", "clay_pose"] and not state.get("empty", true) else "Make a solid in the part first." if i in ["clay_solid", "clay_subtract", "clay_part"] else "Make the sculpture hollow first." if i in ["clay_hole", "clay_inside"] and not state.get("empty", true) else "There is no clay.", true)
		return
	if more.action(i) or paint.action(i):
		return
	match i:
		_ when BRUSH.has(i):
			tool = i
			reverse = false
		"clay_cut":
			tool = i
			reverse = false
		"clay_place":
			tool = i
		"clay_hollow":
			if float(state["wall"]) > 0.0:
				node.call("exec", {"cmd": "hollow", "wall": 0.0})
				if tool in ["clay_hole", "clay_inside"]:
					tool = "clay_add"
				ui.toast("The clay is full again.")
			else:
				_ask("Thickness of the wall", _wall, _make_hollow)
		"clay_hole":
			tool = i
			_ask("Diameter of the opening", _hole, _set_hole)
		"clay_inside":
			tool = "clay_add" if tool == i else i
			_cut_at_middle()
		"clay_solid", "clay_subtract":
			if _solids().size() == 1:
				_use_solid(_solids()[0], i)
			else:
				tool = i
				show_part = true
		"clay_part":
			show_part = not show_part
			ui.toast("The solids are visible." if show_part else "The solids are hidden.")
		"clay_tip":
			_ask_tip()
		"clay_mask_invert":
			node.call("exec", {"cmd": "mask.invert"})
		"clay_mask_grow":
			node.call("exec", {"cmd": "mask.grow", "steps": 3})
		"clay_mask_clear":
			node.call("exec", {"cmd": "mask.clear"})
		"clay_mirror":
			mirror = not mirror
			if mirror:   # In the middle of the clay. If the middle is near X = 0, the plane is exactly there.
				var b := bounds()
				_mirror_x = b.get_center().x
				if absf(_mirror_x) < b.size.x * 0.1:
					_mirror_x = 0.0
			ui.toast("Each change is also on the other side." if mirror else "The mirror is off.")
		"clay_finer":
			if int(state["triangles"]) * FINE * FINE > MOST:
				ui.toast("The clay cannot be finer. The calculation would take too long.", true)
			else:
				node.call("exec", {"cmd": "resolution", "step": float(state["step"]) / FINE})
		"clay_coarser":
			node.call("exec", {"cmd": "resolution", "step": float(state["step"]) * (2.0 if int(state["triangles"]) > FAST else FINE)})
			ui.toast("Small details can go away. Push X to undo.")
		"clay_smooth_all":
			node.call("exec", {"cmd": "smooth", "times": 3})
		"clay_loose":
			node.call("exec", {"cmd": "loose"})
		"clay_color":
			_color = COLORS[(COLORS.find(_color) + 1) % COLORS.size()]
			views[id]["color"] = _color
			(node.get("material") as ShaderMaterial).set_shader_parameter("color", Color(_color))
			_kept = -1
		"clay_size":
			var b := bounds()
			var l := b.get_longest_axis_size()
			_ask("Largest size of the clay", l, func(v: float) -> void:
				var k := v / l
				node.call("exec", {"cmd": "place", "transform": Transform3D(Basis.from_scale(Vector3.ONE * k), b.get_center() * (1.0 - k))}))
		"clay_to_solid":
			_to_solid = true
			node.call("exec", {"cmd": "write", "path": _solid_file(), "most": SOLID_MOST})
		"clay_done":
			_keep("done")
		"say_remove":
			tool = "clay_add"
			reverse = true
		"say_larger", "say_smaller":
			radius = clampf(radius * (1.5 if i == "say_larger" else 1.0 / 1.5), BRUSH_MIN, BRUSH_MAX)
			ui.toast("Radius of the brush: %s" % U.length(radius * _mm()))
		"say_brush":
			if not BRUSH.has(tool):
				tool = "clay_add"
			next()
		"say_new":   # The part keeps this sculpture.
			finish()
			if not active:
				ui.action("sculpture")
		"say_delete":
			_delete()

## Deletes this sculpture. The part gets the last strokes first. Thus one Undo gives all of the clay back.
func _delete() -> void:
	finish()
	if active:   # The part did not get the clay. The user sees the error.
		return
	if not _data(_last).is_empty():
		ui.exec({"cmd": "sculpture.delete", "sculpture": _last})
	ui.toast("The sculpture is deleted. Push X to undo.")

# --- Stamps ---

func _ask_tip() -> void:
	_read_stamps()
	var l := []
	for i in STAMP:
		l.append([(TIPS[i] as String).capitalize(), _set_tip.bind(i)])
	for s: String in More.SHAPES:
		l.append([s, more.set_shape.bind(s)])
	for i in stamps.size():
		l.append(["Stamp: %s" % stamps[i]["name"], _set_stamp.bind(i)])
	l.append(["My shape: a new stamp from a solid", _pick_stamp, Color("20734a")])
	if not stamps.is_empty():
		l.append(["The stamps follow %s. Change this." % ("the surface" if stamp_on_surface else "your hand"), func() -> void:
			stamp_on_surface = not stamp_on_surface
			_ask_tip()])
	ui.message("Shape of the tip", "Select the shape for the tool Clay. A stamp can be a solid, a mesh or a text with a height.", l)

func _set_tip(i: int) -> void:
	ui.table.visible = false
	if active:
		tool = "clay_add"
		tip = i
		more.shape = {}

## The stamp that the user selected
func _stamp_now() -> Dictionary:
	return stamps[0] if more.shape.is_empty() else more.shape

func _set_stamp(i: int) -> void:
	var s: Dictionary = stamps.pop_at(i)
	stamps.push_front(s)
	_save_stamps()
	_stamp_at = null
	_set_tip(STAMP)

func _pick_stamp() -> void:
	ui.table.visible = false
	if not active:
		return
	match _solids().size():
		0:
			ui.toast("Make a solid in the part first. For a text, use Text and Pad in a sketch.", true)
		1:
			_use_solid(_solids()[0], PICK)
		_:
			tool = PICK
			show_part = true

## A new stamp. The Z axis of the solid is the direction out of the surface.
func add_stamp(faces: PackedVector3Array, title: String) -> bool:
	if faces.size() < 12 or faces.size() > STAMP_MOST * 3:
		ui.toast("A stamp can have a maximum of %d triangles." % STAMP_MOST if faces.size() >= 12 else "This shape has no surface.", true)
		return false
	var b := AABB(faces[0], Vector3.ZERO)
	for p in faces:
		b = b.expand(p)
	var k := 2.0 / maxf(b.get_longest_axis_size(), 1e-6)
	_read_stamps()
	_put_stamp(Transform3D(Basis.from_scale(Vector3.ONE * k), -b.get_center() * k) * faces, title, 0)
	stamps.resize(mini(stamps.size(), STAMPS))
	_save_stamps()
	return true

func _put_stamp(faces: PackedVector3Array, title: String, at: int) -> void:
	var a := []
	a.resize(Mesh.ARRAY_MAX)
	a[Mesh.ARRAY_VERTEX] = faces
	var m := ArrayMesh.new()
	m.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, a)
	stamps.insert(at, {"name": title, "faces": faces, "mesh": m})

func _read_stamps() -> void:
	if _stamps_read:
		return
	_stamps_read = true
	var f := FileAccess.open_compressed(stamps_path, FileAccess.READ, FileAccess.COMPRESSION_ZSTD)
	var l: Variant = f.get_var() if f != null else null
	if l is Array:
		for s: Variant in l:
			if s is Dictionary and s.get("faces") is PackedVector3Array and s.get("name") is String and s["faces"].size() >= 12 and s["faces"].size() <= STAMP_MOST * 3 and s["faces"].size() % 3 == 0 and stamps.size() < STAMPS:
				_put_stamp(s["faces"], s["name"], stamps.size())

func _save_stamps() -> void:
	var f := FileAccess.open_compressed(stamps_path, FileAccess.WRITE, FileAccess.COMPRESSION_ZSTD)
	if f != null:
		f.store_var(stamps.map(func(s: Dictionary) -> Dictionary: return {"name": s["name"], "faces": s["faces"]}))

func _stamp_pose(pose: Transform3D, r: float) -> Transform3D:
	if not stamp_on_surface:
		return Transform3D(pose.basis.orthonormalized().scaled(Vector3.ONE * r), pose.origin)
	var z: Vector3 = state["normal"]
	var x := pose.basis.x - z * z.dot(pose.basis.x)   # The hand turns the stamp on the surface.
	x = (x if x.length() > 0.1 else pose.basis.y - z * z.dot(pose.basis.y)).normalized()
	return Transform3D(Basis(x, z.cross(x), z).scaled(Vector3.ONE * r), state["point"])

## at: the position of the stamp in the clay
func put_stamp(at: Transform3D) -> void:
	node.call("exec", paint.fields(more.fields({"cmd": "solid", "faces": at * (_stamp_now()["faces"] as PackedVector3Array), "how": "cut" if reverse else "add", "masked": true, "mirror": mirror, "mirror_x": _mirror_x})))

func _stamp(main: Variant, free: bool, from: Vector3, direction: Vector3, pose: Transform3D) -> void:
	if stamp_on_surface:
		var inv: Transform3D = ui.model.global_transform.affine_inverse()
		node.call("exec", {"cmd": "point", "from": inv * from, "direction": inv.basis * direction})
	_stamp_at = _stamp_pose(pose, radius * _mm()) if not stamp_on_surface or state["hit"] else null
	if free and main.trigger_down:
		if _stamp_at == null:
			ui.toast("Point to the clay.", true)
		else:
			put_stamp(_stamp_at)
			ui.tick(0.5)

# --- Hollow clay ---

const BAD := "This version of the app cannot read the clay of %s. The part keeps its data."

func _make_hollow(wall: float) -> void:
	_wall = wall
	var step := float(state["step"])
	if wall >= step * 2.0:
		node.call("exec", {"cmd": "hollow", "wall": wall})
		tool = "clay_inside"
		_cut_at_middle()
		return
	var finer := wall / 2.05
	if int(state["triangles"]) * pow(step / finer, 2.0) > HOLLOW_MOST:
		ui.toast("The wall must be %s or more for this clay." % U.length(ceilf(step * 20.0) / 10.0), true)
		return
	ui.message("The clay is not fine enough", "This clay can have a wall of %s or more. For a wall of %s, the app can make the clay finer. The clay is then slower." % [U.length(ceilf(step * 20.0) / 10.0), U.length(wall)], [
		["Make finer clay", func() -> void:
			ui.table.visible = false
			if active and not state["empty"]:
				node.call("exec", {"cmd": "resolution", "step": finer})
				node.call("exec", {"cmd": "hollow", "wall": wall})
				tool = "clay_inside"
				_cut_at_middle(), Color("20734a")],
		["Cancel", func() -> void: ui.table.visible = false]])

func _set_hole(d: float) -> void:
	var least := float(state["step"]) * 3.0
	if d < least:
		ui.toast("The opening must be %s or more for this clay." % U.length(ceilf(least * 10.0) / 10.0), true)
		return
	_hole = d

## The user sees the clay with its empty space in place of the full clay.
func _sees_inside() -> bool:
	return _inside != null and _inside.visible

func _drop_inside() -> void:
	_inside_of = -1
	_inside_wait = false
	if _inside != null:
		_inside.queue_free()
		_inside = null

var _cut_at := Vector4(0, 0, 0, -1)

## The plane goes through the middle of the clay. The side near the user is hidden.
func _cut_at_middle() -> void:
	var c := bounds().get_center()
	var v: Vector3 = ui.model.to_local(ui.eye()) - c
	var n := Vector3.ZERO
	n[v.abs().max_axis_index()] = 1.0
	n *= signf(v.dot(n))
	_cut_at = Vector4(n.x, n.y, n.z, -n.dot(c))

func _on_inside(r: Dictionary) -> void:
	_inside_wait = false
	if tool != "clay_inside" or int(r["version"]) != int(state["version"]) or not r.has("mesh"):
		return
	_inside_of = int(r["version"])
	if _inside == null:
		_inside = MeshInstance3D.new()
		var m := ShaderMaterial.new()
		m.shader = load("res://sculpt/inside.gdshader")
		_inside.material_override = m
		_inside.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		ui.model.add_child(_inside)
	var a := ArrayMesh.new()
	a.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, r["mesh"])
	_inside.mesh = a
	_inside_text = inside_text(r)
	if _inside_text != "":
		ui.toast(_inside_text, true)

static func inside_text(r: Dictionary) -> String:
	if not r["space"] and int(r["unused"]) == 0:
		return "The wall is too thick. There is no empty space."
	var out := ""
	if int(r["closed"]) > 0:
		out = "Resin stays inside. Make an opening with Hole for resin." if int(r["closed"]) == 1 else "Resin stays inside. %d empty spaces have no opening." % int(r["closed"])
	if int(r["unused"]) > 0:
		out += (" " if out != "" else "") + "%d of the openings have no empty space below them." % int(r["unused"])
	return out

## The view of the wall. Hold the trigger: the plane follows the hand.
func _look_inside(main: Variant, free: bool, pose: Transform3D) -> void:
	if free and main.trigger_held:
		var p := _cut_plane(pose)
		var n := p.basis.z
		_cut_at = Vector4(n.x, n.y, n.z, -n.dot(p.origin))
	if not state["busy"] and not _inside_wait and _inside_of != int(state["version"]):
		_inside_wait = true
		node.call("exec", {"cmd": "inside", "most": display.most})
	if _inside != null:
		_inside.visible = _inside_of == int(state["version"])
		var m := _inside.material_override as ShaderMaterial
		m.set_shader_parameter("cut", _cut_at)
		m.set_shader_parameter("color", Color(_color))

func _ring_mesh(h: MeshInstance3D, at: Vector3, normal: Vector3, r: float) -> void:
	if h.mesh == null:
		var t := TorusMesh.new()
		t.inner_radius = 0.92
		t.outer_radius = 1.08
		t.rings = 32
		t.ring_segments = 6
		h.mesh = t
	var x := (Vector3.RIGHT if absf(normal.x) < 0.9 else Vector3.UP).cross(normal).normalized()
	h.transform = Transform3D(Basis(x, normal, x.cross(normal)).scaled(Vector3.ONE * r), at)   # The axis of the ring is Y.

## Rings at the openings. They move together with the clay.
func _show_holes(l: Array) -> void:
	if l == _shown_holes:
		return
	_shown_holes = l
	for h in _rings:
		h.queue_free()
	_rings.clear()
	for q: Dictionary in l:
		var h := _helper(14)
		h.reparent(node, false)
		h.visible = true
		(h.material_override as StandardMaterial3D).albedo_color = C_REMOVE
		_ring_mesh(h, q["point"], -(q["direction"] as Vector3), q["radius"])
		_rings.append(h)

## The opening below the pointer, or -1
func _hole_at(p: Vector3) -> int:
	for i in (state["holes"] as Array).size():
		if p.distance_to(state["holes"][i]["point"]) < float(state["holes"][i]["radius"]):
			return i
	return -1

func _point_hole(main: Variant, free: bool, from: Vector3, direction: Vector3) -> void:
	var inv: Transform3D = ui.model.global_transform.affine_inverse()
	node.call("exec", {"cmd": "point", "from": inv * from, "direction": inv.basis * direction})
	if _ring == null:
		_ring = _helper(16)
	_ring.visible = free and state["hit"]
	if not _ring.visible:
		if free and main.trigger_down:
			ui.toast("Point to the clay.", true)
		return
	var old := _hole_at(state["point"])
	(_ring.material_override as StandardMaterial3D).albedo_color = Color("ff6b5e") if old >= 0 else C_ADD
	_ring_mesh(_ring, state["point"], state["normal"], _hole / 2.0)
	if not main.trigger_down:
		return
	ui.tick(0.5)
	if old >= 0:
		node.call("exec", {"cmd": "hole.remove", "number": old})
		ui.toast("The opening is removed.")
	else:
		node.call("exec", {"cmd": "hole", "point": state["point"], "direction": -(state["normal"] as Vector3), "radius": _hole / 2.0})

func _solid_file() -> String:
	return OS.get_cache_dir().path_join("sculpture.ply")

## Asks for a size. The user can type an expression with variables.
func _ask(title: String, value: float, done: Callable, zero := false) -> void:
	ui.ask(title, U.expr(snappedf(value, 0.01)), func(e: String) -> void:
		var r: Dictionary = ui.cad.exec({"cmd": "eval", "expr": e})
		var v := float(r.get("value", 0.0))
		if active and r.get("ok", false) and (v > 0.0 or (zero and v == 0.0)):
			done.call(v)
		else:
			ui.toast("The value must be more than 0.", true))

func _use_solid(b: int, how: String) -> void:
	tool = "clay_add"
	var faces := (ui.part.bodies[b]["mesh"] as Mesh).get_faces()
	if how == PICK:
		if add_stamp(faces, ui.part.solid_name(b)):
			_set_tip(STAMP)
			ui.toast("The stamp is ready. Pull the trigger one time for each stamp.")
		return
	if how == "clay_solid":
		var add := func(protect: bool) -> void:
			ui.table.visible = false
			if active:
				node.call("exec", {"cmd": "solid", "faces": faces, "protect": protect})
				ui.toast("%s is now also clay. The solid did not change." % ui.part.solid_name(b))
		ui.message("Add %s to the clay" % ui.part.solid_name(b), "With a mask, the brushes do not change the area of the solid.", [["Add with a mask", add.bind(true), Color("20734a")], ["Add", add.bind(false)], ["Cancel", func() -> void: ui.table.visible = false]])
		return
	var most := float(state["step"]) * 2.5
	_ask("Space around the solid (0 to %s)" % U.length(most), 0.0, func(v: float) -> void:
		node.call("exec", {"cmd": "solid", "faces": faces, "how": "cut", "gap": minf(v, most)})
		ui.toast("The clay has a space for %s." % ui.part.solid_name(b)), true)

func _on_finished(cmd: String, r: Dictionary, from: Node3D) -> void:
	if cmd == "load":
		for v: Dictionary in views.values():
			if v["node"] == from:
				v["bad"] = not r.get("ok", false)
				if v["bad"] and active and from == node:   # The user opened it before the app read its data. Without this, "Finish" would delete it.
					_stop()
	if int(r.get("ms", 0)) > 100:
		AppLog.write("Clay: %s %d ms" % [cmd, r["ms"]])
	if from != node or not active:
		if not r.get("ok", false):
			ui.toast(str(r.get("error", "")), true)
		return
	_read()
	if cmd == "data":
		_on_data(r)
		return
	if cmd == "place":
		node.transform = Transform3D.IDENTITY
	if not r.get("ok", false):
		if cmd == "inside":   # Do not start it again immediately.
			_inside_wait = false
			tool = "clay_add"
		more.failed(cmd)
		ui.toast(str(r.get("error", "")), true)
		ui.tick(0.9, 0.12)
		return
	if cmd in ["stroke.end", "coarser", "resolution", "undo", "redo"]:
		display.write(_nodes())
	more.finished(cmd, r)
	paint.finished(cmd, r)
	match cmd:
		"ball":
			ui.toast("Hold the trigger to add clay. Push A to remove clay.")
		"inside":
			_on_inside(r)
		"write":
			if _to_solid:
				_to_solid = false
				ui.import_clay(_solid_file())
		"loose":
			ui.toast("%d loose pieces removed." % r["count"] if r["count"] > 0 else "There are no loose pieces.")
		"coarser":
			ui.toast("The memory for the clay is full. Its smallest detail is now approximately %s. Undo cannot go back before this." % U.length(float(state["step"]) * 2.0), true)
		"resolution", "place":
			ui.toast("Size: %s. Smallest detail: approximately %s." % [_size(), U.length(float(state["step"]) * 2.0)])

func _size() -> String:
	var s := bounds().size
	return "%s x %s x %s" % [U.length(s.x), U.length(s.y), U.length(s.z)]

func _read() -> void:
	state = node.call("get_state")
	can_undo = state["can_undo"]
	can_redo = state["can_redo"]

# --- Each frame ---

func _brush_on_clay(at: Vector3, r: float) -> void:
	var m := node.get("material") as ShaderMaterial
	m.set_shader_parameter("brush", Vector4(at.x, at.y, at.z, r))
	m.set_shader_parameter("brush_color", paint.ink if tool == "clay_paint" and not reverse and paint.ink != null else C_ADD)

## The part gets the clay after a pause, or after 2 minutes, so that a stop of the app does not lose much work.
func _keep_in_time(dt: float) -> void:
	_read()
	if int(state["version"]) != _seen or _stroke or state["busy"]:
		_seen = int(state["version"])
		_still = 0.0
	else:
		_still += dt
	_unkept = _unkept + dt if _seen != _kept else 0.0
	if _still > (KEEP if _unkept < KEEP_MOST else 0.3):
		if _seen != _kept and _commit == "" and not state["empty"]:
			_keep("keep")

func update(main: Variant, free: bool, dt: float) -> void:
	if viewing and free and main.trigger_down:
		stop_view()
	if not active or node == null:
		return
	_read()
	_keep_in_time(dt)
	var o: Vector3 = _slow.pose(main.aim, main.squeeze_held, main.trigger_held or main.trigger_up, free).origin
	var d: Vector3 = -main.aim.basis.z.normalized()
	if free and _hold == null and not main.muted:
		if absf(main.stick.y) > 0.3 and absf(main.stick.y) > absf(main.stick.x):
			radius = clampf(radius * exp(main.stick.y * dt * 1.6), BRUSH_MIN, BRUSH_MAX)
		elif absf(main.stick.x) > 0.3 and not _stroke:
			reach = clampf(reach + main.stick.x * dt * 0.3, 0.02, 0.8)
	var at := o + d * reach
	var brush: bool = BRUSH.has(tool)
	if main.low_down and free and not _stroke and (tool in ["clay_cut", "clay_divide", "clay_line"] or (brush and BRUSH[tool][1] != "")):
		reverse = not reverse
		ui.tick(0.4)
	var pose: Transform3D = ui.model.global_transform.affine_inverse() * Transform3D(main.aim.basis.orthonormalized(), at)
	if brush:
		pose = more.follow(pose, dt)
		at = ui.model.global_transform * pose.origin
	_show_brush(at, main, (brush or tool == "clay_line") and (free or _stroke))
	if brush and tool == "clay_add" and tip == STAMP:
		_stamp(main, free, o, d, pose)
	elif brush:
		_draw(main, free, pose, dt)
	elif tool == "clay_hole":
		_point_hole(main, free, o, d)
	elif tool == "clay_inside":
		_look_inside(main, free, pose)
	elif tool == "clay_place":
		_place(main, free, pose)
	elif tool in ["clay_cut", "clay_divide"]:
		_cut(main, free, pose)
	elif tool in ["clay_line", "clay_pose", "clay_pick"]:
		pass   # more.update(), paint.update()
	elif free:   # Select a solid.
		var inv: Transform3D = ui.model.global_transform.affine_inverse()
		var h: Dictionary = ui.part.pick._find_body(inv * o, (inv.basis * d).normalized())
		ui.show_info(null if h.is_empty() else ui.model.global_transform * (h["p"] as Vector3), "" if h.is_empty() else ui.part.solid_name(h["body"]), "")
		if main.trigger_down:
			if h.is_empty():
				ui.toast("Point to a solid.", true)
			else:
				ui.show_info(null, "", "")
				_use_solid(h["body"], tool)
	more.update(main, free, pose)
	paint.update(main, free, o, d)
	_show_plane(tool in ["clay_cut", "clay_divide"] and free)
	_show_holes(state["holes"])
	if _ring != null and tool != "clay_hole":
		_ring.visible = false
	if _inside != null and tool != "clay_inside":
		_drop_inside()

func _mm() -> float:   # Millimetres in the clay for each metre in the room
	return 1.0 / ui.model.global_basis.x.length()

func _show_brush(at: Vector3, main: Variant, on: bool) -> void:
	_ball.visible = on
	var stamp := tool == "clay_add" and tip == STAMP
	_brush_on_clay(ui.model.to_local(at), radius * _mm() if on and not stamp else 0.0)
	if not on:
		return
	var shape: String = TIPS[tip] if tool == "clay_add" else "ball"
	if stamp:
		_ball.set_meta("shape", shape)
		_ball.mesh = _stamp_now()["mesh"]
		_ball.visible = _stamp_at != null
		if _ball.visible:
			_ball.transform = _stamp_at
		(_ball.material_override as StandardMaterial3D).albedo_color = Color(C_REMOVE if reverse else C_ADD, 0.3)
		return
	if str(_ball.get_meta("shape", "")) != shape:
		_ball.set_meta("shape", shape)
		match shape:   # Radius 1. The cube and the cylinder have 0.8, the same as in the library.
			"ball":
				var m := SphereMesh.new()
				m.radius = 1.0
				m.height = 2.0
				m.radial_segments = 32
				m.rings = 16
				_ball.mesh = m
			"cube":
				var m := BoxMesh.new()
				m.size = Vector3.ONE * 1.6
				_ball.mesh = m
			_:
				var m := CylinderMesh.new()
				m.top_radius = 0.8
				m.bottom_radius = 0.8
				m.height = 1.6
				_ball.mesh = m
	var b: Basis = main.aim.basis.orthonormalized()
	if shape == "cylinder":   # The axis of the mesh is Y. The axis of the tip is the pointer.
		b = b * Basis(Vector3.RIGHT, PI / 2.0)
	_ball.global_transform = Transform3D(b.scaled(Vector3.ONE * radius), at)
	(_ball.material_override as StandardMaterial3D).albedo_color = Color(C_REMOVE if reverse else paint.ink if tool == "clay_paint" and paint.ink != null else C_ADD, 0.16)

func _draw(main: Variant, free: bool, pose: Transform3D, dt: float) -> void:
	if not _stroke:
		if not free or not main.trigger_down:
			return
		_stroke = true
		node.call("exec", paint.fields(more.fields({"cmd": "stroke.begin", "tool": BRUSH[tool][0], "tip": TIPS[tip] if tool == "clay_add" else "ball", "reverse": reverse, "mirror": mirror, "mirror_x": _mirror_x})))
	elif not free or not main.trigger_held:
		_end_stroke()
		return
	# The trigger is on at 0.4 to 0.6. A stronger pull gives more clay.
	var force := clampf((main.trigger - 0.4) / 0.55, 0.0, 1.0)
	var r := radius * _mm()
	node.call("exec", {"cmd": "stroke.move", "pose": pose, "radius": r * lerpf(0.45, 1.0, force) if tool == "clay_add" else r, "strength": lerpf(0.3, 1.0, force) * minf(dt, 0.05)})
	_tick_t -= dt
	if _tick_t <= 0.0 and float(state["touch"]) < 0.0:   # The brush touches the clay.
		_tick_t = 0.08
		ui.tick(0.08 + 0.2 * force)

func _end_stroke() -> void:
	if _stroke:
		_stroke = false
		node.call("exec", {"cmd": "stroke.end"})

## The clay follows the hand. At the end, the library calculates the new position.
func _place(main: Variant, free: bool, pose: Transform3D) -> void:
	if _hold == null:
		if free and main.trigger_down and not state["busy"]:
			_hold = pose.orthonormalized()
		return
	node.transform = pose.orthonormalized() * (_hold as Transform3D).affine_inverse()
	if main.trigger_held:
		return
	_hold = null
	node.call("exec", {"cmd": "place", "transform": node.transform})

func _cut_plane(pose: Transform3D) -> Transform3D:
	var n := pose.basis.z.normalized()
	for axis: Vector3 in [Vector3.RIGHT, Vector3.UP, Vector3.BACK]:
		if absf(n.dot(axis)) > cos(deg_to_rad(STRAIGHT)):
			n = axis * signf(n.dot(axis))
	var x := (Vector3.RIGHT if absf(n.x) < 0.9 else Vector3.UP).cross(n).normalized()
	return Transform3D(Basis(x, n.cross(x), n), pose.origin)

func _cut(main: Variant, free: bool, pose: Transform3D) -> void:
	var p := _cut_plane(pose)
	var s := bounds().get_longest_axis_size() * 1.4
	_plane.transform = Transform3D(p.basis.scaled(Vector3.ONE * s), p.origin)
	(_plane.material_override as StandardMaterial3D).albedo_color = Color(C_REMOVE if reverse else C_ADD, 0.3)
	if free and main.trigger_down:
		if tool == "clay_divide":   # The new sculpture gets the far side. The user continues with the near side.
			if not state["busy"]:
				node.call("exec", {"cmd": "divide", "point": p.origin, "normal": p.basis.z if reverse else -p.basis.z, "path": more._file()})
		else:
			node.call("exec", {"cmd": "cut", "point": p.origin, "normal": -p.basis.z if reverse else p.basis.z})
		ui.tick(0.5)

func _show_plane(cut: bool) -> void:
	_plane.visible = cut or (mirror and BRUSH.has(tool))
	if _plane.visible and not cut:
		var b := bounds()
		var s := maxf(b.size.y, b.size.z) * 1.15
		_plane.transform = Transform3D(Basis(Vector3.UP, PI / 2.0).scaled(Vector3.ONE * s), Vector3(_mirror_x, b.get_center().y, b.get_center().z))
		(_plane.material_override as StandardMaterial3D).albedo_color = Color(1, 1, 1, 0.07)

## The function that opens the number pad for the number that the user can change now. It is not valid if there is no number.
func number_field() -> Callable:
	return next if BRUSH.has(tool) or tool in ["clay_hole", "clay_line"] else Callable()

## Push of the thumbstick: type the size of the brush.
func next() -> void:
	if BRUSH.has(tool) or tool == "clay_line":
		_ask("Radius of the brush", radius * _mm(), func(v: float) -> void: radius = clampf(v / _mm(), BRUSH_MIN, BRUSH_MAX))
	elif tool == "clay_hole":
		_ask("Diameter of the opening", _hole, _set_hole)

## The movement of all clay stops, and the clay goes back.
func _drop_hold() -> void:
	more.drop()
	if _hold != null:
		_hold = null
		node.transform = Transform3D.IDENTITY

## B while the trigger operates. Gives false if there is no stroke and no movement.
func stop_pull() -> bool:
	return active and (_stroke or _hold != null or more.busy()) and back()

## Gives true if it stopped something. If not, the wheel opens.
func back() -> bool:
	if viewing:
		stop_view()
		return true
	if _stroke:
		_end_stroke()
		return true
	if _hold != null or more.busy():
		_drop_hold()
		return true
	if BUSY.has(state.get("command", "")):
		node.call("exec", {"cmd": "cancel"})
		return true
	if tool != "clay_add" or reverse:
		tool = "clay_add"
		reverse = false
		return true
	return false

func prompt() -> String:
	if viewing:
		return _text + " Trigger: go back."
	if state.get("command", "") == "coarser":
		return FULL % int(float(state["progress"]) * 100.0)
	if BUSY.has(state.get("command", "")):
		return "%s: %d %%. Push B to stop." % [BUSY[state["command"]], int(float(state["progress"]) * 100.0)]
	if _commit == "done":
		return "The app saves the sculpture in the part."
	var text: String = more.prompt() + paint.prompt()
	if text != "":
		return text
	match tool:
		PICK:
			return "Select a solid for the stamp."
		"clay_add" when tip == STAMP:
			return "Pull the trigger to %s the stamp. A: %s. Thumbstick up or down: size." % (["cut", "add"] if reverse else ["add", "cut"])
		"clay_add":
			return "Remove: hold the trigger and move through the clay. A: add clay." if reverse else "Hold the trigger to add clay. A: remove clay."
		"clay_nudge":
			return "Hold the trigger and push the surface to a side."
		"clay_move":
			return "Hold the trigger on the clay. Pull it with your hand, or turn your hand."
		"clay_flatten":
			return "Hold the trigger on the surface. The first contact gives the plane."
		"clay_cut":
			return "Move the plane with your hand. The trigger removes the clay on %s side. A: the other side." % ("the far" if reverse else "your")
		"clay_place":
			return "Hold the trigger and move all of the clay."
		"clay_hole":
			return "Pull the trigger to remove this opening." if state.get("hit", false) and _hole_at(state["point"]) >= 0 else "Point to the clay. The trigger makes an opening of %s. Push the thumbstick in to change it." % U.length(_hole)
		"clay_inside":
			return ("Wall: %s. " % U.length(float(state["wall"]))) + (_inside_text + " " if _inside_text != "" and _sees_inside() else "") + "Hold the trigger to move the cut. B: go back."
		"clay_solid", "clay_subtract":
			return "Select a solid."
	return "Hold the trigger to %s. A: %s." % [BRUSH[tool][1 if reverse else 2], BRUSH[tool][2 if reverse else 1]]

func suggestions() -> Array[String]:
	if viewing:
		return ["files"]
	if tool in ["clay_hole", "clay_inside"]:
		var l: Array[String] = ["clay_hole", "clay_inside", "clay_hollow", "clay_add", "clay_done"]
		l.erase(tool)
		return l
	if tool in ["clay_mask", "clay_pose"]:
		var l: Array[String] = ["clay_mask", "clay_pose", "clay_mask_soft", "clay_mask_invert", "clay_shell", "clay_mask_clear", "clay_add"]
		l.erase(tool)
		return l + (["clay_done"] as Array[String])
	if tool in ["clay_build", "clay_scrape", "clay_texture"]:
		var l: Array[String] = ["clay_build", "clay_scrape", "clay_texture", "clay_smooth", "clay_move", "clay_mirror", "clay_add"]
		l.erase(tool)
		return l + (["clay_done"] as Array[String])
	if tool in ["clay_paint", "clay_pick", "clay_blend"]:
		var l: Array[String] = ["clay_paint", "clay_ink", "clay_pick", "clay_blend", "clay_paint_all", "clay_mask", "clay_add"]
		l.erase(tool)
		return l + (["clay_done"] as Array[String])
	var out: Array[String] = ["clay_add", "clay_build", "clay_smooth", "clay_move", "clay_mirror"]
	out.erase(tool)
	if can("clay_subtract"):
		out.append("clay_subtract")
	else:
		out.append("clay_flatten")
	out.append("clay_done")
	return out

## The text on the hand panel if there are no tools to show
func hint() -> String:
	return "Clay: %d triangles. Hold B for the clay tools." % int(state.get("triangles", 0))

## The texts at the controller. a: the name of the button A or X.
func labels(a: String) -> Array:
	if viewing:
		return ["Trigger: go back"]
	var own: Array = more.labels(a) + paint.labels()
	if not own.is_empty():
		return own
	if not BRUSH.has(tool):
		return ["Trigger, hold: move the clay"] if tool == "clay_place" else ["Trigger: make or remove an opening", "Thumbstick, push in: type the diameter"] if tool == "clay_hole" else ["Trigger, hold: move the cut"] if tool == "clay_inside" else ["Trigger: cut", "%s: other side" % a, "Thumbstick left or right: distance"] if tool == "clay_cut" else ["Trigger: select a solid"]
	if tool == "clay_add" and tip == STAMP:
		return ["Trigger: %s the stamp" % ("cut" if reverse else "add"), "%s: %s" % [a, "add" if reverse else "cut"], "Thumbstick up or down: size of the stamp", "Thumbstick, push in: type the size"]
	var l := ["Trigger, hold: %s" % (BRUSH[tool][1 if reverse else 2] if BRUSH[tool][1] != "" else (LIST[tool]["label"] as String).to_lower()), "Thumbstick up or down: size of the brush", "Thumbstick left or right: distance", "Thumbstick, push in: type the size"]
	if BRUSH[tool][1] != "":
		l.append("%s: %s" % [a, BRUSH[tool][2 if reverse else 1]])
	return l
