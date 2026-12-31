# Feature ideas, in order of value

Date: 2026-12-31. We compared each idea with interface version 1 (`docs/INTERFACE.md`).

- We compared the state of all ideas with the source of version 0.2.1 on 2026-12-31. We did no test of the app.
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
<<<<<<< Updated upstream
| 4 | **Ask for the size immediately after a shape.** Open the number pad and voice entry. The user can also ignore them. | Fewer steps for exact parts | [SolveSpace](https://solvespace.com/ref.pl) | Issue [#8](https://github.com/yavolfoxxen/OccuCAD/issues/8) | S | VR, Voice |
| 5 | **Use model edges in a sketch.** Project an edge, a corner or a hole center from the solid. | You can put a hole relative to an existing edge. | [FreeCAD 1.1](https://reqrefusion.github.io/FreeCAD-Documentation-html/wiki/Release_notes_1.1.html) | Issue [#11](https://github.com/yavolfoxxen/OccuCAD/issues/11) | L | Core, VR |
| 6 | **Pull handles with a transparent preview.** Pull an arrow on a pad or a fillet. Show red for a cut. Touch the number to type a value. | You see the result before you accept it. | [FreeCAD 1.1](https://reqrefusion.github.io/FreeCAD-Documentation-html/wiki/Release_notes_1.1.html), [Rhino](https://www.rhino3d.com/features/gumball/) | Issue [#9](https://github.com/yavolfoxxen/OccuCAD/issues/9) | M | VR |
| 7 | **Help with bad constraints.** Name the constraints that conflict. Highlight each one. Let the user remove it with one press. | This is a difficult problem for new users. | [SolveSpace](https://solvespace.com/ref.pl) | **In the app**: red constraints and a text on the hand panel | S | VR |
| 8 | **Steady hand.** Lock an axis or a plane with the second hand. Snap rotation to 15°. Add a smoothing filter near a target. | Hands move in the air. A test user said that snap helped with this. | [TinkerXR](https://arxiv.org/html/2410.06113v4) | Issue [#10](https://github.com/yavolfoxxen/OccuCAD/issues/10) | M | VR |
=======
| 4 | **Ask for the size immediately after a shape.** Open the number pad and voice entry. The user can also ignore them. | Fewer steps for exact parts | [SolveSpace](https://solvespace.com/ref.pl) | **In the app** | S | VR, Voice |
| 5 | **Use model edges in a sketch.** Project an edge, a corner or a hole center from the solid. | You can put a hole relative to an existing edge. | [FreeCAD 1.1](https://reqrefusion.github.io/FreeCAD-Documentation-html/wiki/Release_notes_1.1.html) | Part: `sketch.project` copies edges, and the copies follow the model. It cannot copy a single corner. | L | Core, VR |
| 6 | **Pull handles with a transparent preview.** Pull an arrow on a pad or a fillet. Show red for a cut. Touch the number to type a value. | You see the result before you accept it. | [FreeCAD 1.1](https://reqrefusion.github.io/FreeCAD-Documentation-html/wiki/Release_notes_1.1.html), [Rhino](https://www.rhino3d.com/features/gumball/) | Part: a new pad, pocket or hole has a preview. A finished feature has no handles. | M | VR |
| 7 | **Help with bad constraints.** Name the constraints that conflict. Highlight each one. Let the user remove it with one press. | This is a difficult problem for new users. | [SolveSpace](https://solvespace.com/ref.pl) | **In the app**: red constraints and a text on the hand panel | S | VR |
| 8 | **Steady hand.** Lock an axis or a plane with the second hand. Snap rotation to 15°. Add a smoothing filter near a target. | Hands move in the air. A test user said that snap helped with this. | [TinkerXR](https://arxiv.org/html/2410.06113v4) | **In the app** | M | VR |
>>>>>>> Stashed changes
| 9 | **Color for free and fixed geometry.** Show the number of free movements. Let the user pull free points to see what moves. | The user knows when the sketch is complete. | GK: most sketchers | **In the app** | S | VR |
| 10 | **Autosave and restore.** Save after each command. Offer the last model at the start. | The headset can go to sleep or lose power. | GK | **In the app**: `app/main.gd` | S | Core |

## Level 2: do these next

| # | Idea | Why it helps | Source | State | Work | Owner |
|---|---|---|---|---|---|---|
| 11 | **Pad or pocket up to a face.** | The part stays correct when a size changes. | GK: FreeCAD | **In the app** | M | Core |
| 12 | **History strip.** Show the features in a row. Select one to edit it. Move a marker to see an earlier state. Change the order. | This is the center of parametric work. | [Shapr3D](https://www.shapr3d.com/content-library/shapr3d-history-based-parametric-modeling) | Issue [#12](https://github.com/yavolfoxxen/OccuCAD/issues/12) | M | Core, VR |
| 13 | **Offset a sketch curve.** | Walls and clearances | GK | **In the app** | S | VR |
<<<<<<< Updated upstream
| 14 | **Hole feature.** Clearance, thread, counterbore and countersink from a table of screw sizes. | Most printed parts have screw holes. | [FreeCAD 1.1](https://reqrefusion.github.io/FreeCAD-Documentation-html/wiki/Release_notes_1.1.html) | Issue [#13](https://github.com/yavolfoxxen/OccuCAD/issues/13) | M | Core |
| 15 | **Measure.** Distance, angle, diameter, volume. Make a variable from a result. | The user can examine the part in the headset. | FreeCAD 1.1 "Quick Measure" (same page as #5), [Onshape](https://cad.onshape.com/help/Content/Primer/mass_properties_measure.htm) (page not read) | Issue [#14](https://github.com/yavolfoxxen/OccuCAD/issues/14) | M | Core, VR |
| 16 | **List of near items.** When items overlap, use the thumbstick to go through them. | You can select small or hidden edges. | FreeCAD 1.1 "Clarify Selection" (same page as #5) | Issue [#15](https://github.com/yavolfoxxen/OccuCAD/issues/15) | S | Core, VR |
| 17 | **Section view with a hand-held plane.** | You can see internal shapes. | GK | Issue [#16](https://github.com/yavolfoxxen/OccuCAD/issues/16) | S | VR |
| 18 | **Magnifier.** Make the area near the hand larger, or change the scale with two hands. | Users in a test had problems with small objects. | [TinkerXR](https://arxiv.org/html/2410.06113v4) | Issue [#17](https://github.com/yavolfoxxen/OccuCAD/issues/17) | M | VR |
| 19 | **Repeat the last command** with one button. | Fast work with many equal steps | GK: Fusion | Issue [#18](https://github.com/yavolfoxxen/OccuCAD/issues/18) | S | VR |
| 20 | **Name a dimension and use it as a variable.** Example: `sketch1.width`. | You do not make each variable first. | GK: FreeCAD | Issue [#19](https://github.com/yavolfoxxen/OccuCAD/issues/19) | M | Core |
| 21 | **Voice for the unit and the variable.** Example: "width equals forty". Always show the text before you accept it. | One step sets the name and the value. | Our idea | Issue [#20](https://github.com/yavolfoxxen/OccuCAD/issues/20) | M | Voice |
=======
| 14 | **Hole feature.** Clearance, thread, counterbore and countersink from a table of screw sizes. | Most printed parts have screw holes. | [FreeCAD 1.1](https://reqrefusion.github.io/FreeCAD-Documentation-html/wiki/Release_notes_1.1.html) | Part: plain, counterbore and countersink. There is no table of screw sizes and no thread. | M | Core |
| 15 | **Measure.** Distance, angle, diameter, volume. Make a variable from a result. | The user can examine the part in the headset. | FreeCAD 1.1 "Quick Measure" (same page as #5), [Onshape](https://cad.onshape.com/help/Content/Primer/mass_properties_measure.htm) (page not read) | **In the app**. Not complete: it cannot make a variable from a result. | M | Core, VR |
| 16 | **List of near items.** When items overlap, use the thumbstick to go through them. | You can select small or hidden edges. | FreeCAD 1.1 "Clarify Selection" (same page as #5) | Part: `sketch.snap` gives a list, `pick_edge` gives one item | S | Core, VR |
| 17 | **Section view with a hand-held plane.** | You can see internal shapes. | GK | UI | S | VR |
| 18 | **Magnifier.** Make the area near the hand larger, or change the scale with two hands. | Users in a test had problems with small objects. | [TinkerXR](https://arxiv.org/html/2410.06113v4) | UI | M | VR |
| 19 | **Repeat the last command** with one button. | Fast work with many equal steps | GK: Fusion | UI | S | VR |
| 20 | **Name a dimension and use it as a variable.** Example: `sketch1.width`. | You do not make each variable first. | GK: FreeCAD | New | M | Core |
| 21 | **Voice for the unit and the variable.** Example: "width equals forty". Always show the text before you accept it. | One step sets the name and the value. | Our idea | **In the app** | M | Voice |
>>>>>>> Stashed changes
| 22 | **3MF export** with the unit | STL files have no unit. | GK | **In the app** | S | Core |

## Level 3: later

| # | Idea | Source | State | Work |
|---|---|---|---|---|
| 23 | Pattern along a path | GK | Issue [#24](https://github.com/yavolfoxxen/OccuCAD/issues/24) | M |
| 24 | Draft angle for faces | GK: FreeCAD | Issue [#25](https://github.com/yavolfoxxen/OccuCAD/issues/25) | S |
| 25 | Helix and thread | [SolveSpace](https://solvespace.com/ref.pl) | Issue [#26](https://github.com/yavolfoxxen/OccuCAD/issues/26) | M |
| 26 | STEP import | GK | Issue [#27](https://github.com/yavolfoxxen/OccuCAD/issues/27) | M |
| 27 | Text and engraving | GK | Issue [#28](https://github.com/yavolfoxxen/OccuCAD/issues/28) | M |
| 28 | Datum plane at an angle, or through three points | GK: FreeCAD | Issue [#23](https://github.com/yavolfoxxen/OccuCAD/issues/23) | M |
| 29 | Pull a face by hand, and see sizes nearest to the hand position | [VR-CAD paper](https://arxiv.org/pdf/2402.09406) (no test results) | Issue [#29](https://github.com/yavolfoxxen/OccuCAD/issues/29) | L |
| 30 | Ellipse, and constraints on splines | GK: FreeCAD | Issue [#21](https://github.com/yavolfoxxen/OccuCAD/issues/21), [#22](https://github.com/yavolfoxxen/OccuCAD/issues/22) | M |
| 31 | Passthrough: see the part on the real table at full size | GK | Issue [#30](https://github.com/yavolfoxxen/OccuCAD/issues/30) | M |

## Rules for comfort

1. Trigger selects. Grip holds. A or X accepts. B or Y goes back. The thumbstick moves in menus. Source: [Meta controllers](https://developers.meta.com/horizon/design/controllers/).
2. Let the user change hands. Give a small vibration for each snap. Source: same page.
3. Prevent large movements that repeat, and long work on items that are far away. Source: [Meta comfort](https://developers.meta.com/horizon/design/comfort/).
4. Keep the main controls on one panel. Source: same page.
5. Tired arms were the most frequent complaint in the [TinkerXR test](https://arxiv.org/html/2410.06113v4) (10 persons). Let the user work with the elbows down. Use a ray or a small pointer offset.
6. Put the number pad near the wrist or the item, as TinkerXR does.

## What the research says

A [small comparison of VR modeling tools](https://www.cambridge.org/core/services/aop-cambridge-core/content/view/57C41E5365B6A7996F4BC72D5F1B38B4/S2732527X24000671a.pdf/a-comparative-study-of-vr-cad-modelling-tools-for-design.pdf) had only 3 persons. Primitive shapes with sliders gave the best accuracy and speed. Free sketching was the easiest. The authors recommend plane constraints and parametric features. Our app has these two items.
