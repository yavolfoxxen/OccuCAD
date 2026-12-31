# Changes

The newest version is first. No version has had a test in a headset.

## Not released

- Tangent: the end of a spline can continue smoothly from a line, an arc or a different spline.
- Trim can cut a spline. The part that stays keeps its shape. A spline can also cut other curves.
- Core: ellipse in a sketch. The interface does not have it yet.
- Snap finds points on a spline, and its intersections with other curves.
- Measure: select two faces or edges to see the distance and the angle. One element shows its length, area or diameter, and the volume of the solid.
- The Files panel can make a 3MF file. This file contains the unit.
- A pad or a pocket can stop at a flat face. Hold A while you pull, and point to the face.
- Documents: a list of all tools and features, `docs/TOOLS.md`.
- The history can change the distance of a sketch from its plane.
- A solid does not prevent the selection of a base plane for a mirror or for a sketch at a distance.

## 0.2.1 (2026-12-31)

- Documents: a user guide, the file format, this list, and a script that finds old documentation.
- Voice: better recognition of tool names. The microphone stops later, so that the last word is not lost.
- Voice: the app shows when the microphone is ready, and shows the volume. A pause does not stop the microphone while you hold the trigger. If voice does not work, the app shows the reason.
- History: a table shows all sizes and options of a feature. It can copy one feature with a mirror or a pattern.
- New tools: Cone, Ring and Sketch at distance.
- The number pad has buttons for all variables.
- The help panel has a page for voice.

## 0.2.0 (2026-12-31)

- Voice entry for values, names, tools and variables. It does not use the internet.
- Holes: plain, counterbore and countersink.
- Model edges in a sketch. They follow changes of the model.
- Offset of sketch curves.
- Guides for parallel and perpendicular lines.
- Different colors for sketch lines that can move and lines that cannot move.
- "Up" and "Down" in the history.
- STEP export.
- The hand panel shows the length of an edge and the area of a face.
- The help panel shows all license texts.

## 0.1.0 (2026-12-31)

- First version for the Quest 2.
- Sketches with constraints, dimensions, snap and named variables.
- Pad, pocket, revolve, sweep, loft, fillet, chamfer, shell, booleans, mirror and patterns.
- Tool wheels, hand panel, number pad, history, undo and redo.
- Save, automatic save and STL export.
