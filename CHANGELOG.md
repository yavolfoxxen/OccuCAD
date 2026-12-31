# Changes

The newest version is first. No version has had a test in a headset.

## 0.4.0 (2026-12-31)

- Correction: a variable cannot have the name of a function (`sin`, `cos`, `tan`, `sqrt`, `abs`) or `pi`. This prevents a rename from breaking expressions that use those functions.
- "Real room" shows the room around you behind the part. "True size" shows the part in its real size. The two tools are in the group "Data > View".
- Lesson: the help panel can guide you through your first part, a plate with a hole. The app keeps your current part safe.
- Correction: after Undo or Redo of "Open" or "New part", the Files panel shows the name of the part that came back.
- Select a face or an edge, and the hand panel shows the feature that made it. The panel can change its sizes, open its sketch, hide it or delete it.
- The model shows a size or a variable while you type it. The thumbstick changes the value in steps. Cancel brings the old value back.
- Look at a controller to see the function of each button. The help panel can hide these texts.
- Correction: Pad, Pocket, Revolve, Sweep and Loft accept only a closed sketch for the shape. A message tells the reason. The path of a sweep can be open.
- Sketch: a red ring shows each open end. "Connect ends" on the hand panel connects the ends that are almost at the same position. A message gives the number of open ends when you complete the sketch.
- Sketch: Ellipse. It is on the wheel in "Circle", and you can say "ellipse" or "oval". You can type its two radii. The 3-point circle keeps its direction on the wheel.
- Sketch: give a name to a dimension, and use the name in other sizes. Select the dimension and push "Make variable".
- Correction: Trim does not give a script error when it removes a full line.
- Select an item that is behind other items: move the thumbstick left or right in the part.
- "Real room" shows the room around you behind the part. "True size" shows the part in its real size. The two tools are in the group "Data > View".
- Lesson: the help panel can guide you through your first part, a plate with a hole. The app keeps your current part safe.
- Correction: two fast changes could give a solid with an old size, also in the exported files.
- Sketch: pull a box to select many elements. Pull the trigger two times fast on a line to select the full chain. "Select all" is on the wheel.
- Dimension: two points can have a direct, a horizontal or a vertical distance. The position of the pointer selects it.
- Pad, Revolve, Sweep, Loft and all solids can add, cut or make a new solid. Move the thumbstick up or down. The table of the feature can change this later.
- Voice: a box, a slot and a polygon. You can say the sizes, for example "box 20 by 10".
- Correction: the last pull in a sketch and the last new name are saved when the app pauses.
- The app shows when the microphone is ready, and shows the volume. A pause does not stop the microphone while you hold the trigger. If voice does not work, the app shows the reason.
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
