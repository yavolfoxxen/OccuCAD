# Feature ideas, in order of value

Date: 2026-12-31. We compared each idea with interface version 1 (`docs/INTERFACE.md`).

- We compared the state of all ideas with the source of version 0.5.0 on 2026-12-31. We did no test of the app.
- **State.** "In the app": complete. "Issue": the issue has the current state and the remaining work. Do not write the state here.
- **Work.** S, M, L: small, medium, large. These are estimates.
- **Source.** A link shows a page that we read. "GK" is general knowledge of the program, which we did not verify.
- The order is our opinion. A test by the project owner in the headset is better evidence.

## Level 1: do these first

| # | Idea | Why it helps | Source | State | Work | Owner |
|---|---|---|---|---|---|---|
| 1 | **Show only the tools that fit the selection.** Select a closed shape: show Pad, Pocket, Revolve. Select an edge: show Fillet, Chamfer. Put all other tools behind "More". | The user does not search in menus. | [Shapr3D](https://support.shapr3d.com/hc/en-us/articles/7873882619548) | **In the app**: the hand panel | M | VR |
| 2 | **Flick selection on the wheel.** Open the wheel, look and select. Or make a fast flick without a look. Keep each tool in the same direction. | The hand learns the direction. | [Inventor](https://help.autodesk.com/cloudhelp/2026/ENU/Inventor-Help/files/GUID-4B081B74-45EA-451E-84BE-9FFE0E2ACAE3.htm) | **In the app** | S | VR |
| 3 | **Automatic constraints with a visible guide.** Show a dotted line for horizontal, vertical, parallel and perpendicular. Highlight the reference line. Hold a button to stop them. | A sketch becomes correct while you draw. | [Onshape](https://cad.onshape.com/help/Content/Sketch/automatic_inferencing.htm), [SolveSpace](https://solvespace.com/ref.pl) | **In the app** | S | VR |
| 4 | **Ask for the size immediately after a shape.** Open the number pad and voice entry. The user can also ignore them. | Fewer steps for exact parts | [SolveSpace](https://solvespace.com/ref.pl) | **In the app** | S | VR, Voice |
| 5 | **Use model edges in a sketch.** Project an edge, a corner or a hole center from the solid. | You can put a hole relative to an existing edge. | [FreeCAD 1.1](https://reqrefusion.github.io/FreeCAD-Documentation-html/wiki/Release_notes_1.1.html) | **In the app** | L | Core, VR |
| 6 | **Pull handles with a transparent preview.** Pull an arrow on a pad or a fillet. Show red for a cut. Touch the number to type a value. | You see the result before you accept it. | [FreeCAD 1.1](https://reqrefusion.github.io/FreeCAD-Documentation-html/wiki/Release_notes_1.1.html), [Rhino](https://www.rhino3d.com/features/gumball/) | **In the app** | M | VR |
| 7 | **Help with bad constraints.** Name the constraints that conflict. Highlight each one. Let the user remove it with one press. | This is a difficult problem for new users. | [SolveSpace](https://solvespace.com/ref.pl) | **In the app**: red constraints and a text on the hand panel | S | VR |
| 8 | **Steady hand.** Lock an axis or a plane with the second hand. Snap rotation to 15°. Add a smoothing filter near a target. | Hands move in the air. A test user said that snap helped with this. | [TinkerXR](https://arxiv.org/html/2410.06113v4) | **In the app** | M | VR |
| 9 | **Color for free and fixed geometry.** Show the number of free movements. Let the user pull free points to see what moves. | The user knows when the sketch is complete. | GK: most sketchers | **In the app** | S | VR |
| 10 | **Autosave and restore.** Save after each command. Offer the last model at the start. | The headset can go to sleep or lose power. | GK | **In the app**: `app/main.gd` | S | Core |

## Level 2: do these next

| # | Idea | Why it helps | Source | State | Work | Owner |
|---|---|---|---|---|---|---|
| 11 | **Pad or pocket up to a face.** | The part stays correct when a size changes. | GK: FreeCAD | **In the app** | M | Core |
| 12 | **History strip.** Show the features in a row. Select one to edit it. Move a marker to see an earlier state. Change the order. | This is the center of parametric work. | [Shapr3D](https://www.shapr3d.com/content-library/shapr3d-history-based-parametric-modeling) | **In the app** | M | Core, VR |
| 13 | **Offset a sketch curve.** | Walls and clearances | GK | **In the app** | S | VR |
| 14 | **Hole feature.** Clearance, thread, counterbore and countersink from a table of screw sizes. | Most printed parts have screw holes. | [FreeCAD 1.1](https://reqrefusion.github.io/FreeCAD-Documentation-html/wiki/Release_notes_1.1.html) | **In the app**, see [SCREW_SIZES.md](SCREW_SIZES.md) | M | Core |
| 15 | **Measure.** Distance, angle, diameter, volume. Make a variable from a result. | The user can examine the part in the headset. | FreeCAD 1.1 "Quick Measure" (same page as #5), [Onshape](https://cad.onshape.com/help/Content/Primer/mass_properties_measure.htm) (page not read) | **In the app** | M | Core, VR |
| 16 | **List of near items.** When items overlap, use the thumbstick to go through them. | You can select small or hidden edges. | FreeCAD 1.1 "Clarify Selection" (same page as #5) | **In the app** | S | Core, VR |
| 17 | **Section view with a hand-held plane.** | You can see internal shapes. | GK | **In the app** | S | VR |
| 18 | **Magnifier.** Make the area near the hand larger, or change the scale with two hands. | Users in a test had problems with small objects. | [TinkerXR](https://arxiv.org/html/2410.06113v4) | **In the app** | M | VR |
| 19 | **Repeat the last command** with one button. | Fast work with many equal steps | GK: Fusion | **In the app** | S | VR |
| 20 | **Name a dimension and use it as a variable.** Example: `sketch1.width`. | You do not make each variable first. | GK: FreeCAD | **In the app** | M | Core |
| 21 | **Voice for the unit and the variable.** Example: "width equals forty". Always show the text before you accept it. | One step sets the name and the value. | Our idea | **In the app** | M | Voice |
| 22 | **3MF export** with the unit | STL files have no unit. | GK | **In the app** | S | Core |

## Level 3: later

| # | Idea | Source | State | Work |
|---|---|---|---|---|
| 23 | Pattern along a path | GK | **In the app** | M |
| 24 | Draft angle for faces | GK: FreeCAD | **In the app** | S |
| 25 | Helix and thread | [SolveSpace](https://solvespace.com/ref.pl) | **In the app** | M |
| 26 | STEP import | GK | **In the app**, also IGES, BREP, STL, 3MF, OBJ, PLY and DXF | M |
| 27 | Text and engraving | GK | **In the app** | M |
| 28 | Datum plane at an angle, or through three points | GK: FreeCAD | **In the app** | M |
| 29 | Pull a face by hand, and see sizes nearest to the hand position | [VR-CAD paper](https://arxiv.org/pdf/2402.09406) (no test results) | **In the app** | L |
| 30 | Ellipse, and constraints on splines | GK: FreeCAD | **In the app** | M |
| 31 | Passthrough: see the part on the real table at full size | GK | **In the app** | M |

## Second list: functions of FreeCAD that are missing

On 2026-12-31, we compared `docs/TOOLS.md` and the source of the core with the commands of Part Design, Sketcher and Part in FreeCAD 26.3. All ideas of the first three levels are in the app. This list has the missing functions that help most to model real parts. The most useful is first. Each issue has the necessary function, the source and the license.

| # | Function | Why it helps | Source | State | Owner |
|---|---|---|---|---|---|
| 32 | Pad, Pocket and Revolve in two directions, with two sizes | This is one of the most frequent options in Part Design. A sketch on a main plane can then make a shape that is not symmetrical, with one step in the history. | FreeCAD 26.3 | **In the app** ([issue 228](https://github.com/yavolfoxxen/OccuCAD/issues/228)) | Core, VR |
| 33 | Show a size in a sketch without setting it (reference dimension) | The user can examine a wall or a gap while the sketch changes. Other sizes can use the result, for example the length of an inclined line. | FreeCAD 26.3 | **In the app** ([issue 229](https://github.com/yavolfoxxen/OccuCAD/issues/229)) | Core, VR |
| 34 | Put a solid on a different solid: face on face, axis on axis | An imported part, a saved part or a copy must often sit on a face or in a hole. In VR, the user points to two faces, and no number is necessary. | FreeCAD 26.3 | **In the app** ([issue 230](https://github.com/yavolfoxxen/OccuCAD/issues/230)) | Core, VR |
| 35 | Split a solid with a plane, a face or a sketch | A large part must often be divided to fit on a 3D printer. A box and its lid can come from one solid. | FreeCAD 26.3 | **In the app** ([issue 231](https://github.com/yavolfoxxen/OccuCAD/issues/231)) | Core, VR |
| 36 | Put a sketch on a different plane or face, and copy a sketch | This repairs a part after a large change. It also lets the user draw a shape one time and use it in two places, for example for a loft. | FreeCAD 26.3 | **In the app** ([issue 232](https://github.com/yavolfoxxen/OccuCAD/issues/232)) | Core, VR |
| 37 | Make walls and ribs from an open line (thin pad) | Brackets, boxes, clips and ribs are frequent in printed parts. One line and one thickness are enough. | GK: Fusion, SolidWorks | **In the app** ([issue 233](https://github.com/yavolfoxxen/OccuCAD/issues/233)) | Core, VR |
| 38 | Remove or move faces of an imported solid | Many users start with a STEP file from a different person. A small change must not need a new model. | FreeCAD 26.3 | **In the app** ([issue 234](https://github.com/yavolfoxxen/OccuCAD/issues/234)) | Core, VR |
| 39 | Hole: pockets for nuts, and holes for heat-set inserts | Printed parts frequently use nuts and inserts, because printed threads are weak. | GK | **In the app** ([issue 235](https://github.com/yavolfoxxen/OccuCAD/issues/235)) | Core, VR |
| 40 | Show where two solids overlap | Parts that must fit together, such as a lid and a box, need this test before the user prints them. | GK | **In the app** ([issue 236](https://github.com/yavolfoxxen/OccuCAD/issues/236)) | Core, VR |
| 41 | Cut the model at the plane of an open sketch | In VR, the user looks at the sketch from near. Material in front of the sketch is a larger problem than on a flat screen. | FreeCAD 26.3 | **In the app** ([issue 237](https://github.com/yavolfoxxen/OccuCAD/issues/237)) | Core, VR |
| 42 | Pad and Pocket with inclined sides | One angle makes a part for a mold, a funnel, or a raised letter. | FreeCAD 26.3 | **In the app** ([issue 238](https://github.com/yavolfoxxen/OccuCAD/issues/238)) | Core, VR |
| 43 | Loft through more than two sketches, or to a point | Handles, bottles, ducts and hulls need more sections. A loft to a point makes a tip. | FreeCAD 26.3 | **In the app** ([issue 239](https://github.com/yavolfoxxen/OccuCAD/issues/239)) | Core, VR |
| 44 | Sweep along the edges of a solid, with twist and a changing size | A groove for a seal, a decorative edge, a handle or a pipe in three dimensions needs a path that is not flat. | FreeCAD 26.3 | **In the app** ([issue 240](https://github.com/yavolfoxxen/OccuCAD/issues/240)) | Core, VR |
| 45 | Sketch plane between two faces, on a round face, or across a line | A middle plane keeps a hole and a mirror in the centre when a size changes. A round face needs a tangent plane for a hole or a text. A sweep needs a plane across the start of its path. | FreeCAD 26.3 | **In the app** ([issue 241](https://github.com/yavolfoxxen/OccuCAD/issues/241)) | Core, VR |
| 46 | Chamfer with two sizes, or with a size and an angle | Lead-in edges for bearings and pins, and printed parts without supports, need different sizes. | FreeCAD 26.3 | **In the app** ([issue 242](https://github.com/yavolfoxxen/OccuCAD/issues/242)) | Core, VR |
| 47 | Copy a feature to each point of a sketch | Bosses, pins and pockets at irregular positions need one step for each position now. | FreeCAD 26.3 | **In the app** ([issue 243](https://github.com/yavolfoxxen/OccuCAD/issues/243)) | Core, VR |
| 48 | More shapes in a sketch: box at an angle, curved slot, closed spline | Each of these needs many constraints now, or is not possible. | FreeCAD 26.3 | **In the app** ([issue 244](https://github.com/yavolfoxxen/OccuCAD/issues/244)) | Core, VR |
| 49 | Change the scale of a solid | The user can correct the shrinkage of a print or a casting, and make a model at a different scale. | FreeCAD 26.3 | **In the app** ([issue 245](https://github.com/yavolfoxxen/OccuCAD/issues/245)) | Core, VR |
| 50 | Show the weight and the centre of gravity | The user can estimate the material for a print, and see if a part stands or falls. | FreeCAD 26.3 | **In the app** ([issue 246](https://github.com/yavolfoxxen/OccuCAD/issues/246)) | Core, VR |
| 51 | Show the faces that need support on a 3D printer | The user can turn the part or change an angle before the print. In VR, it is easy to look below the part. | GK: 3D print programs | **In the app** ([issue 247](https://github.com/yavolfoxxen/OccuCAD/issues/247)) | VR |
| 52 | Make a gear | Gears are frequent in printed machines, and a correct tooth is difficult to draw. | FreeCAD 26.3 | **In the app** ([issue 248](https://github.com/yavolfoxxen/OccuCAD/issues/248)) | Core, VR |

**Not in the list.** We made no issue for these commands, because few parts need them, or because the app already has a different way:

- knots and degree of a B-spline, parabola and hyperbola, the refraction constraint (Snell's law)
- ruled surfaces, cross sections, compounds and mesh conversion
- the shaft wizard and the sprocket

A second comparison of the Sketcher on 2027-01-01 found two more functions. "Scale" and "Split" are **in the app** ([issue 366](https://github.com/yavolfoxxen/OccuCAD/issues/366), [issue 367](https://github.com/yavolfoxxen/OccuCAD/issues/367)).

## Third list: for parts that come from a 3D printer

On 2027-01-01, we compared version 0.10.0 with more parts of FreeCAD (Assembly, TechDraw, Draft), with Shapelab, Adobe Medium, Gravity Sketch, the 3D Print Toolbox of Blender, and PrusaSlicer. We read pages about these programs, and we did not use them. The most useful function is first. Each issue has the steps of the user.

| # | Function | Why it helps | Source | State | Owner |
|---|---|---|---|---|---|
| 53 | Subtract with a gap, also for a mesh, a sculpture or a scan | Holders, cases, lids, drawers and inlays all need a gap. This is the most frequent step for printed parts that must fit together. With the surface of a scan, the user can make a holder for a real object. | GK | [Issue 297](https://github.com/yavolfoxxen/OccuCAD/issues/297) | Core, VR |
| 54 | Thread with a gap for a printer, and the bolt and the nut together | Printed bolts, jar lids, knobs and hose connectors need a gap. One number is easier than two changed diameters. | FreeCAD 26.3 | [Issue 298](https://github.com/yavolfoxxen/OccuCAD/issues/298) | Core, VR |
| 55 | Show walls that are too thin for a 3D printer | The user finds the error in the headset and corrects it immediately. This is also important after "Shell", "Pocket" and work on clay. | Blender 3D Print Toolbox | [Issue 299](https://github.com/yavolfoxxen/OccuCAD/issues/299) | Core, VR |
| 56 | Put all solids on the print plate, and see if they fit | A project usually has more than one part. With one plate, the user exports one file and can print it. True size in the real room also helps to see the plate. | GK: slicers | [Issue 300](https://github.com/yavolfoxxen/OccuCAD/issues/300) | VR |
| 57 | Split solid: add pins, so that the pieces fit together | A part that is larger than the printer must be divided. Pins keep the pieces in the correct position for the glue. | PrusaSlicer | [Issue 301](https://github.com/yavolfoxxen/OccuCAD/issues/301) | Core, VR |
| 58 | Insert a saved part with its own sizes | A user makes a handle, a hinge or a clip one time, and then uses it in many parts with other sizes. This becomes a personal library. | FreeCAD 26.3 | [Issue 302](https://github.com/yavolfoxxen/OccuCAD/issues/302) | Core, VR |
| 59 | Make a lid for a box | Cases for electronics and boxes are frequent printed parts. | GK: other CAD programs | [Issue 303](https://github.com/yavolfoxxen/OccuCAD/issues/303) | Core, VR |
| 60 | Fill a face with a pattern: honeycomb, holes, slots or a grip | Openings for air, light walls and a rough grip are frequent in printed parts. | GK | [Issue 304](https://github.com/yavolfoxxen/OccuCAD/issues/304) | Core, VR |
| 61 | Draw a pipe or a cable through points in space | The user can draw in space with the hand. This is a real advantage of VR. It is useful for handles, hooks, wire frames, channels for cables and cooling. | FreeCAD 26.3 (Draft), Gravity Sketch | [Issue 305](https://github.com/yavolfoxxen/OccuCAD/issues/305) | Core, VR |
| 62 | Move parts on a hinge or a slide | With a hand in VR, the user opens the lid as with a real object. An error in a mechanism comes out before the print. | FreeCAD 26.3 (Assembly) | [Issue 306](https://github.com/yavolfoxxen/OccuCAD/issues/306) | VR |
| 63 | Make a sculpture hollow, with holes for the resin | Resin printers need a hollow part with openings. For other printers, a hollow figure can contain a light or a weight. | GK: programs for resin printers | [Issue 307](https://github.com/yavolfoxxen/OccuCAD/issues/307) | Core, VR |
| 64 | Clay: protect an area with a mask, and use your own shape as a stamp | The mask keeps finished details and mechanical areas safe. Stamps make scales, screws, letters and logos quickly. Shapelab has the two functions, and Medium has stamps. | Shapelab, Adobe Medium | [Issue 308](https://github.com/yavolfoxxen/OccuCAD/issues/308) | Core, VR |

**Not in the list.**

- **Sheet metal:** it is for bent metal, and not for a 3D printer.
- **Drawings with views and dimensions (TechDraw):** a 3D printer needs no drawing. It also needs a large interface with small text. Make an issue if the project owner wants to order parts from a workshop.
- **Assemblies with closed chains:** the solver is OndselSolver (LGPL-2.1). Issue 306 comes first.
- **Paint and textures (Medium, Shapelab, Blender):** most 3D printers use one color for each part.
- **Files to a PC through the local network:** the app would need the permission for the network, which it does not have now. This is a decision for the project owner.

## Fourth list: sketch tools of CATIA, Pro/ENGINEER and Inventor

Date: 2027-01-02. We compared our sketch tools (`docs/TOOLS.md` after version 0.27.0) with the sketchers of CATIA V5, Pro/ENGINEER Wildfire ("Pro/E") and Inventor. We read their help pages and lessons. We did not use the programs. They are commercial, so we take ideas only. The links are in the issues.

| # | Function | Why it helps | Idea from | Code | State | Owner |
|---|---|---|---|---|---|---|
| 65 | Sketch: add the missing constraints and sizes automatically | A complete sketch does not change its shape when a size changes. In VR, each dimension needs a selection and a number. This function does most of this work in one step, also for SVG and DXF files and for shapes from a picture. | Inventor, CATIA, Pro/E | FreeCAD for constraints, our own for sizes | [Issue 596](https://github.com/yavolfoxxen/OccuCAD/issues/596) | Core, VR |
| 66 | Sketch: show all sizes in one table, and change many at the same time | The first sketch is usually drawn with approximate sizes. With one table, the user says all the correct sizes one after the other. The table also finds a dimension that is difficult to point at. | Pro/E, CATIA | Our own | [Issue 597](https://github.com/yavolfoxxen/OccuCAD/issues/597) | Core, VR |
| 67 | Dimension: edge of a circle to a line or a circle, arc length and arc angle | The wall between a hole and an edge is a usual size for printed parts. Now the user must add a point or calculate with the radius. The length of an arc is necessary for a strip or a belt. | Inventor, CATIA | planegcs (in the app), a part is our own | [Issue 598](https://github.com/yavolfoxxen/OccuCAD/issues/598) | Core, VR |
| 68 | Dimension: diameter to an axis, for a shape that turns | Shafts, knobs, wheels and bottles all need this. A diameter without the division by two prevents errors. | Pro/E, CATIA | Our own | [Issue 599](https://github.com/yavolfoxxen/OccuCAD/issues/599) | Core, VR |
| 69 | Draw a circle or an arc that touches two or three curves, and a line that touches two circles | This is the quickest way to draw a belt around two wheels, a round part in a corner, and a link between two circles. | CATIA, Pro/E | OpenCASCADE (in the app) | [Issue 600](https://github.com/yavolfoxxen/OccuCAD/issues/600) | Core, VR |
| 70 | Pull a sketch although its sizes hold it | In VR, the hand is quicker than numbers for a first shape. The user sees the change in the solid immediately. | Inventor | Our own | [Issue 601](https://github.com/yavolfoxxen/OccuCAD/issues/601) | Core, VR |
| 71 | Constraints for a full selection: same line, same centre, symmetric lines, equal distances | One step replaces many. The user does not have to know which smaller constraints to combine. | CATIA, Inventor | Our own | [Issue 602](https://github.com/yavolfoxxen/OccuCAD/issues/602) | Core, VR |
| 72 | Draw a middle line, a line across a curve, and points at equal distances | A middle line gives the axis of a part and the mirror line. Points at equal distances along a curve give the positions of screws and lamps. | CATIA | OpenCASCADE (in the app), our own constraints | [Issue 603](https://github.com/yavolfoxxen/OccuCAD/issues/603) | Core, VR |
| 73 | Connect two curve ends with a smooth curve | Handles, bottles and covers need smooth changes between lines and arcs. This is one step. | CATIA, Inventor | Our own | [Issue 604](https://github.com/yavolfoxxen/OccuCAD/issues/604) | Core, VR |
| 74 | Keep own sketch shapes, and put them in a different sketch | Standard holes, for example for a USB socket, a switch or a fan, are the same in many parts. With a library, one shape needs a few seconds. | Pro/E, CATIA, Inventor | Our own | [Issue 605](https://github.com/yavolfoxxen/OccuCAD/issues/605) | Core, VR |
| 75 | Examine the sketch: closed shapes in color, double lines, and very short lines | SVG and DXF files often contain double lines. The user cannot see them. A list with a correction removes the search. | Pro/E, CATIA | FreeCAD for short curves, our own for double curves | [Issue 606](https://github.com/yavolfoxxen/OccuCAD/issues/606) | Core, VR |
| 76 | Sketch: area, length around a shape, and a size for this length | The length is necessary for a band, a seal, a wire or a belt. The area helps for a duct or a hole for air. | Inventor, Pro/E | OpenCASCADE (in the app), our own search | [Issue 607](https://github.com/yavolfoxxen/OccuCAD/issues/607) | Core, VR |
| 77 | Trim many lines with one stroke | A stroke is easier than a point with a hand in the air, mainly while the user lies down. A grid of lines becomes clean in some seconds. | Pro/E | Our own | [Issue 608](https://github.com/yavolfoxxen/OccuCAD/issues/608) | Core, VR |
| 78 | Text along an arc, a circle or a curve | Dials, medals, lids and wheels usually have round text. | Inventor, Pro/E | Our own | [Issue 609](https://github.com/yavolfoxxen/OccuCAD/issues/609) | Core, VR |
| 79 | "Offset" for splines, ellipses and texts | A wall or a gap around a free shape, a logo or a text is usual for printed parts: covers, cookie cutters and letters with a border. | CATIA, Pro/E, Inventor | OpenCASCADE (in the app) | [Issue 610](https://github.com/yavolfoxxen/OccuCAD/issues/610) | Core, VR |
| 80 | Move a size between two values, to see what changes | The user sees how a lever or a slider moves, and finds a value at which the sketch has no solution. It is also a quick way to select a good size by eye. | CATIA | Our own | [Issue 611](https://github.com/yavolfoxxen/OccuCAD/issues/611) | Core, VR |

Not in the list:

- Datums, switches for each type of snap, and the selection of model geometry in a sketch. Other work has these.
- Parabola, hyperbola and a curve from a formula. A spline is sufficient for most printed parts.
- The outline of a round solid as seen from the sketch plane (CATIA "silhouette edges"). It needs `TKHLR` of OpenCASCADE, which the app does not contain.

## Fifth list: tools for solids, joints and measurement in six programs

Date: 2027-01-02. We compared `docs/TOOLS.md` after version 0.27.0 with CATIA V5, Pro/ENGINEER Wildfire ("Pro/E"), Inventor, SolidWorks, NX and Fusion. Each program has tools that a different one does not have, so we took the useful tools of all of them. We did not use the programs. The help pages of SolidWorks did not open, so its tools are mainly general knowledge. The links are in the issues. We take ideas only.

| # | Function | Why it helps | Idea from | Code | State | Owner |
|---|---|---|---|---|---|---|
| 81 | Line pattern in two directions, and leave out single copies | Grids of holes, feet and slots are in most printed parts. One step with one table is quicker to make and to change. | CATIA, Inventor, Pro/E | Our own | [Issue 614](https://github.com/yavolfoxxen/OccuCAD/issues/614) | Core, VR |
| 82 | Connect two solids with screws in one step | This is the most usual connection of printed parts. One step makes the holes, and they stay in line after a change. | CATIA, SolidWorks | Our own | [Issue 615](https://github.com/yavolfoxxen/OccuCAD/issues/615) | Core, VR |
| 83 | Pad and Pocket: up to a round face, up to the next face, and start at a distance | Handles, spokes and pipes usually end at a round face. Without this function, the user makes a longer shape and cuts it. | CATIA, Inventor, Fusion | FreeCAD, OpenCASCADE | [Issue 616](https://github.com/yavolfoxxen/OccuCAD/issues/616) | Core, VR |
| 84 | Fillet with a changing radius, with more than one radius, and a fully round end | Handles and covers need soft changes. Different radii in one step also prevent errors where three edges meet. | CATIA, Inventor, Fusion | OpenCASCADE, our own for the round end | [Issue 617](https://github.com/yavolfoxxen/OccuCAD/issues/617) | Core, VR |
| 85 | Keep more than one version of a part in a table | The table makes one family of parts from one model. The user can print all sizes with one export. | Inventor, Pro/E, CATIA, SolidWorks, Fusion | Our own | [Issue 618](https://github.com/yavolfoxxen/OccuCAD/issues/618) | Core, VR |
| 86 | Select all equal holes or faces, and change them together | A STEP or STL file of a different person often has 10 or more equal holes. This is one step instead of 10. | NX | Our own | [Issue 619](https://github.com/yavolfoxxen/OccuCAD/issues/619) | Core, VR |
| 87 | Turn a face, replace a face, and set the distance between two faces | The user corrects a downloaded part without its history. "This slot must be 8.2 mm" becomes one size. | NX, Fusion, Pro/E | Our own | [Issue 620](https://github.com/yavolfoxxen/OccuCAD/issues/620) | Core, VR |
| 88 | Shell: a different thickness for some walls, and walls to the outside | A box usually needs a thicker floor. A wall to the outside makes a case around a model of a real object, because the inner size stays exact. | CATIA, Inventor | OpenCASCADE | [Issue 621](https://github.com/yavolfoxxen/OccuCAD/issues/621) | Core, VR |
| 89 | Sweep through more than one shape, and Loft with guide lines | Handles, bottles, hooks and air ducts change their section along a path. This is the usual method in all other programs. | CATIA, Pro/E, Inventor, Fusion | OpenCASCADE, our own for two guide lines | [Issue 622](https://github.com/yavolfoxxen/OccuCAD/issues/622) | Core, VR |
| 90 | Snap hook and its opening on any wall | Parts that close without a screw are usual for a 3D printer. The bending of the hook must stay small, or the hook breaks. | Inventor, SolidWorks | Our own | [Issue 623](https://github.com/yavolfoxxen/OccuCAD/issues/623) | Core, VR |
| 91 | Spaces and solids for standard parts: bearing, magnet, washer, key and belt pulley | Printed machines and toys use these parts. The sizes are always the same, and a table prevents errors. | CATIA, SolidWorks, Inventor | Our own | [Issue 624](https://github.com/yavolfoxxen/OccuCAD/issues/624) | Core, VR |
| 92 | Make many ribs at the same time (web) | Ribs make a thin printed part stiff with little material. In other programs, one sketch gives all ribs. | CATIA, Inventor, Fusion | Our own | [Issue 625](https://github.com/yavolfoxxen/OccuCAD/issues/625) | Core, VR |
| 93 | Find the size that gives a volume, a weight or a distance | The app does the search. This is a large advantage for cups, bottles, boxes, weights and springs. | Pro/E, CATIA | Our own search, OpenCASCADE | [Issue 626](https://github.com/yavolfoxxen/OccuCAD/issues/626) | Core, VR |
| 94 | First tools for surfaces: fill an opening, give a surface a thickness, and cut with a surface | With four small tools, the user repairs imports and makes curved covers with exact faces. All other programs of this comparison have surfaces. | CATIA, Pro/E, Inventor | FreeCAD, OpenCASCADE | [Issue 627](https://github.com/yavolfoxxen/OccuCAD/issues/627) | Core, VR |
| 95 | Put a text or a sketch on any curved face | Names and signs on a helmet, a mouse or a bottle are usual for printed parts. | Inventor, SolidWorks, NX, Pro/E | FreeCAD, OpenCASCADE | [Issue 628](https://github.com/yavolfoxxen/OccuCAD/issues/628) | Core, VR |
| 96 | Divide a face with a sketch or a plane, and give a face its own color | With a divided face, one area can have a color, move, or tilt. It is also the start for a draft to two sides. | Fusion, Inventor, CATIA | OpenCASCADE, our own for the color | [Issue 629](https://github.com/yavolfoxxen/OccuCAD/issues/629) | Core, VR |
| 97 | Helix: cone shape, flat spiral, and a pitch that changes | A spring with closed ends, a screw for wood, a spring for a cone and a flat clock spring need more. | Inventor, CATIA, Pro/E | FreeCAD, our own for the changing pitch | [Issue 630](https://github.com/yavolfoxxen/OccuCAD/issues/630) | Core, VR |
| 98 | Bend, twist or make a finished solid narrower | The user makes a flat part with exact sizes, and then bends it to a bracelet, a curved sign or a handle. In VR, the user can do this with the hand. | SolidWorks, Pro/E | Our own | [Issue 631](https://github.com/yavolfoxxen/OccuCAD/issues/631) | Core, VR |
| 99 | Make a mold from a part | Printed molds for silicone, wax, chocolate, resin and concrete are usual. One tool puts the steps together. | CATIA, SolidWorks | Our own | [Issue 632](https://github.com/yavolfoxxen/OccuCAD/issues/632) | Core, VR |
| 100 | Measure between points, along X, Y and Z, and keep the measurements in view | The user compares the part with a real object and needs many sizes at the same time. This is the first step of each correction. | CATIA, Inventor, SolidWorks, Fusion | OpenCASCADE | [Issue 633](https://github.com/yavolfoxxen/OccuCAD/issues/633) | VR, Core |
| 101 | History: show what uses a feature, and put features in groups | The user changes the correct feature, and finds a hole in a long history quickly. | CATIA, SolidWorks, Pro/E | Our own | [Issue 634](https://github.com/yavolfoxxen/OccuCAD/issues/634) | VR, Core |
| 102 | Move all solids apart to see them, and keep views with a name | The user sees how the parts go together, and can show this to other persons. In VR, this is much better than on a screen. | CATIA, Inventor, SolidWorks | Our own | [Issue 635](https://github.com/yavolfoxxen/OccuCAD/issues/635) | VR, Core |
| 103 | Joints: ball, flat, screw and slot; play a movement, and stop at a contact | Ball joints and print-in-place figures are usual. A movement that stops at the contact shows how far a lid or an arm can go. | Fusion, CATIA | Our own | [Issue 636](https://github.com/yavolfoxxen/OccuCAD/issues/636) | VR, Core |
| 104 | Section view with two or three planes, or a box | A quarter cut shows a screw, its nut and the wall at the same time. A box shows one detail of a large part. | CATIA, Inventor, SolidWorks | Our own | [Issue 637](https://github.com/yavolfoxxen/OccuCAD/issues/637) | VR |
| 105 | Show the quality of a surface: stripes, curvature and angle | The eye sees small faults in stripes immediately. In VR, the user moves the head to examine the surface. | CATIA, SolidWorks, Inventor, Fusion | Our own, OpenCASCADE for curvature | [Issue 638](https://github.com/yavolfoxxen/OccuCAD/issues/638) | VR |
| 106 | Compare two states of a part | After many steps, the user finds an accidental change before the print. | CATIA, SolidWorks | Our own, OpenCASCADE | [Issue 639](https://github.com/yavolfoxxen/OccuCAD/issues/639) | VR, Core |
| 107 | Give a part its own rules, and show when a rule is broken | This is important for parts with variables, and for a part that a different person changes. | CATIA, SolidWorks, Inventor | Our own | [Issue 640](https://github.com/yavolfoxxen/OccuCAD/issues/640) | Core, VR |

**Large subjects.** The project owner selected mechanisms with closed chains, for example four bars, as the next one: [issue 644](https://github.com/yavolfoxxen/OccuCAD/issues/644), after issue 636. The others need a decision. The sequence is our recommendation.

- **More tools for surfaces** (trim, extend, blends): issue 627 has the first step. Continue after a test of it.
- **Sheet metal:** useful only for parts that a workshop cuts and bends, or for cardboard.
- **Drawings with sizes:** useful only for parts that a workshop makes. They need `TKHLR` of OpenCASCADE.
- **Calculation of the strength:** we do not recommend it. It is slow on the headset, and the strength of a printed part depends on its layers.
- **Tool paths for a mill or a printer:** we do not recommend them. A slicer on a PC does this.
- **Lattices and shapes from a calculation:** later. A slicer can fill a solid with a lattice.

## Rules for comfort

1. Trigger selects. Grip holds. A or X accepts. B or Y goes back. The thumbstick moves in menus. Source: [Meta controllers](https://developers.meta.com/horizon/design/controllers/).
2. Let the user change hands. Give a small vibration for each snap. Source: same page.
3. Prevent large movements that repeat, and long work on items that are far away. Source: [Meta comfort](https://developers.meta.com/horizon/design/comfort/).
4. Keep the main controls on one panel. Source: same page.
5. Tired arms were the most frequent complaint in the [TinkerXR test](https://arxiv.org/html/2410.06113v4) (10 persons). Let the user work with the elbows down. Use a ray or a small pointer offset.
6. Put the number pad near the wrist or the item, as TinkerXR does.

## What the research says

A [small comparison of VR modeling tools](https://www.cambridge.org/core/services/aop-cambridge-core/content/view/57C41E5365B6A7996F4BC72D5F1B38B4/S2732527X24000671a.pdf/a-comparative-study-of-vr-cad-modelling-tools-for-design.pdf) had only 3 persons. Primitive shapes with sliders gave the best accuracy and speed. Free sketching was the easiest. The authors recommend plane constraints and parametric features. Our app has these two items.
