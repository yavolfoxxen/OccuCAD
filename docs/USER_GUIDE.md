# User guide

This guide tells you how to make a part with OccuCAD 0.30.0 on the Quest 2. To install the app, read [BUILD.md](BUILD.md#install-on-the-quest-2).

No person has done a test of these steps in a headset. The text comes from the code and from the tests on a PC.

## The controllers

The first hand draws. The second hand holds the model. The first hand is the right hand. To change this, push the menu button and select "Draw with the left hand".

Buttons A and B are on the first hand. Buttons X and Y are on the second hand. If you draw with the left hand, A changes places with X, and B changes places with Y.

| Control of the first hand | Function |
|---|---|
| Trigger | Set a point, select, or push a key on a panel |
| B, hold | Open the tool wheel. Move the hand to a tool. Release B. |
| B, push | Go back one step. If there is nothing to stop, the wheel opens and stays. |
| A, short push | In a sketch: show or hide the geometry of the model |
| A, hold | In a sketch: snap. In a pad or a pocket: stop at a face |
| A, push | In the part: continue to the next step. If there is no tool, start the last tool again. |
| Grip, hold | Slow, accurate pointer |
| Thumbstick, push in | Type a size, or complete a spline. In a sketch without a tool, start the last tool again. |

| Control of the second hand | Function |
|---|---|
| Grip, hold | Move and turn the model |
| Grip of the two hands, hold | Change the size of the view |
| Thumbstick | Up or down: size of the view. Left or right, in a free view: turn by 15 degrees. Left or right, in a locked view: lock the direction of the next line. |
| Thumbstick, push in | Lock or unlock the view |
| X, Y | Undo, redo. Hold the button to do many steps. Put a finger on the button to see which step it changes. |
| Thumb on the flat pad beside the buttons | Hides the panel of this hand, for example while you sculpt. The panel comes back when the thumb goes away. |
| Trigger, hold | Speak |

The menu button opens the help. Hold it to put everything in front of you.

The panel above the second hand always shows the next step. When you select something, it also shows the commands that fit.

The app shows a model of each controller. Its buttons move with your fingers.

To see what a button does now, look at the controller and put a finger on the button. Do not push it. The button gets a different color, and the text shows for 4 seconds. The text changes with the mode and the tool.

The grip and the menu button cannot feel a finger. To see their texts, look directly at the controller for half a second. If no finger is on a button, you then see the texts of all buttons. The trigger shows through the controller, because it is behind it.

To hide the texts, push the menu button, then "Hide the button labels".

To see if the picture is smooth, push the menu button, then "Show the frame times". The text is below the panel of the second hand. The headset needs 72 frames per second. The text is red if a frame was late.

## Use the app in bed or in a small space

You can sit, stand or lie down. It is not necessary to walk or to turn your body, because the model moves, turns and changes its size with the grips. The space for your hands is sufficient.

1. Lie down and look at the place where you want to work, for example the ceiling.
2. Hold the menu button for one second. The model and the open panels go to this place.
3. Keep your elbows on the bed. The pointer reaches all panels. To bring the model nearer, hold the grip of the second hand and pull.

When you lie down or sit up, hold the menu button again. You can also say "in front of me", or select "Data", "View", "In front of me" on the wheel. If you lie down before you start the app, the model is immediately in the correct place.

The headset also has a setting for this: "Settings", "Accessibility", "Mobility", "Lying Down Mode". With it, a reset of the view (hold the Meta button) also turns the menus of the headset. OccuCAD operates with this setting on or off. For a small space, set a stationary boundary in the headset.

The part does not change. Its top in the files stays the same.

## Your first part

The app has five short lessons. To see them, push the menu button, then push "Lessons: 2 to 5 minutes each". The button "Lessons" is also on the panel of the second hand when the part is empty, and you can say "lessons".

| Lesson | What you make | Time |
|---|---|---|
| First part | A plate with a hole. This is the procedure below. | 4 minutes |
| Holes and fillets | A hole and a round edge on a plate. | 3 minutes |
| Scan | A solid cylinder from a small scan. | 4 minutes |
| Sculpture | A clay grip with the exact space for a rod. | 5 minutes |
| Print | A file for a 3D printer. | 2 minutes |

The times are estimates. The app makes the objects that a lesson needs. A panel shows one instruction for each step. The picture shows the correct button, and a frame shows the correct tool. The lesson continues when you complete a step.

If you cannot do a step, push "Skip". The app then does the step for you. To go back one step, push X.

To stop the lesson, push "Stop". The app keeps the part that was open before the lesson, and opens it again. At the end of a lesson, you can open your part, keep the part of the lesson, or select one more lesson. This includes a part that has only a scan. If that part has changes that are not saved, the app keeps it in the file `before_lesson_1` until it is open again.

This procedure makes a plate with a hole.

1. Hold B. Move the hand up to "New sketch". Release B.
2. Point to a plane. Pull the trigger. The view turns to you and locks.
3. Open the wheel. Select "Box", then "Corner box".
4. Pull the trigger to set the first corner.
5. Push the thumbstick in. Type the width and push OK. Type the height and push OK.
6. Push "Pad" on the hand panel. The app closes the sketch.
7. Move the hand to pull the plate to its length. Pull the trigger to accept. As an alternative, push the thumbstick in and type the length.
8. Push "Hole" on the hand panel, or select it on the wheel in "Cut".
9. Point to the top face and pull the trigger.
10. Type the diameter and push OK. Pull the trigger to accept the hole through the full part.

If a step is wrong, push X to undo it. The text tells what Undo or Redo changed.

## The tool wheel

[TOOLS.md](TOOLS.md) lists each tool, what it does, and the words that start it.

An item always has the same direction. After some practice, a fast flick is sufficient. To open a group, move the hand farther. Some tools have variants, for example "Pad", "Spline" and "Slot". A flick starts the tool. For the variants, move the hand farther.

**Hints:** point to a tool on the wheel. The text below the wheel tells what the tool does. For a group, it tells the names of the tools in the group. A dim tool cannot start now, and the text tells you what to do first. Tools with a green color fit your selection.

**My tools:** the hand panel has a row with 7 tools. One push starts a tool. At the start, the row has the usual tools. Each tool that you use goes into the row, to the place of the tool that you did not use for the longest time. The other tools keep their places. Sketches, parts and scans each have their own row.

**Favorites:** a favorite always stays in the row. Point to a tool on the wheel or in the row, and push the thumbstick in. Do the same again to remove it. A favorite has a yellow color.

**List of all tools:** push "Help" on the hand panel, then "Tools". Select a group. The list shows what each tool does and its way on the wheel. Push the name to start the tool, or push "Favorite".

### In a sketch

| Item | Tools |
|---|---|
| Line | Each line starts at the end of the last line. To stop, push B or close the shape. For a round part, move the thumbstick left or right in the chain. The next part is then an arc that is tangent to the last line or arc. After the arc, the next part is a line again. |
| Circle | Centre circle, Ellipse, Centre arc. In "More circles": 3-point circle, Tangent circle, Tangent arc, Tangent line |
| Box | Corner box, Centre box, Polygon, Slot. In "Centre box": Centre box, Box at an angle. In "Slot": Slot, Curved slot |
| Curve | 3-point arc, Extend, Spline, Picture, Centre arc, Fit to scan, Point, Text. In "Spline": Spline, Spline points. In "Picture": Picture, Picture edges, Measure picture |
| Dimension | Length, distance, diameter, radius or angle. Also from the edge of a circle, and along an arc |
| Constrain | Dimension, Horizontal, Vertical, Parallel, Perpendicular, Tangent, Equal. In "More": Same (Same point, Same line, Same centre, Equal distances), Point on line, Middle, Symmetric, Lock position, Horizontal distance, Vertical distance, Select all. |
| Change | Trim, Corner, Offset, Mirror, Copy, Model, Guides, Delete. In "Guides": Guide line, Middle line, Line across curve, Equal points. In "Trim": Trim, Split. In "Corner": Round corner, Cut corner. In "Model": Model edges, Cut lines, Cut at sketch. In "Copy": Line pattern, Copy, Round pattern, Turn. In "Turn": Turn, Scale. |
| Finish sketch | Closes the sketch. "Pad", "Pocket", "Revolve" and "Hole" also do this. |

Before the first point, move the thumbstick left or right to change between similar tools. For a polygon, move it up or down to change the number of sides. In "Trim", the thumbstick changes to "Extend" and "Split".

"Split" divides a line or a curve at a point, and the two parts stay connected. Pull the new point to make a corner. A horizontal or vertical side and its length do not change at the two outer points.

To use the edges of a solid, start "Model edges". Pull the trigger on an edge, a corner or a face. On a face, the app copies all its edges and selects them. To make a border or a lid, then push "Offset" on the hand panel. A negative distance goes in. The copied edges are guide lines, and the lines from "Offset" are a shape for "Pad" or "Pocket".

To make one corner round, start "Round corner", and select the corner point or its two lines. To make all corners round in one step, select the lines first, for example with "Select all". One radius then sets all of them. "Cut corner" operates in the same way.

To copy or turn elements, select them first. The hand panel then also shows "Copy", "Line pattern" and "Turn". The app shows the result before you pull the trigger. In a line pattern, all copies follow the first shape, and one dimension sets the distance. To make a sketch without this connection, use "Copy".

"Scale" gives a sketch its real size. Draw the shape without exact sizes, or import it. Start "Scale" and set two points of a size that you know. Then type the real distance. All elements and dimensions change by the same factor, and the first point stays. To change only some elements, select them first. For a factor, set the first point and push the thumbstick in.

### In the part

| Item | Tools |
|---|---|
| New sketch | Select a plane or a flat face |
| Add | Pad, Revolve, Sweep, Helix, Loft. In "Pad": Pad, Thin wall, Rib. In "Sweep": Sweep, Pipe, Wrap |
| Cut | Pocket, Hole, Revolve cut, Sweep cut. In "Pocket": Pocket, Fill with pattern. In "Hole": Hole, Same hole, Screw connection |
| Solid | Box, Cylinder, Sphere, Cone, More. In "More": Ring, Insert part, Mesh, Sculpture, Gear, Bolt and nut |
| Edges | Fillet, Thread, Chamfer, Faces, Draft. In "Faces": Shell, Lid, Move faces, Printed hinge, Remove faces, Screw post |
| Combine | Join, Split solid, Subtract, Hide solid, Move, Solids, Keep common, Print. In "Move": Move solid, Scale, Put on solid, Joint. In "Print": Print side, Final part, Weight, Print plate, Support faces, Pins, Examine fit, Find thin walls |
| Copy | Mirror, Round pattern, Path pattern, Point pattern, Line pattern, Copy solid |
| Data | Variables, History, Files, Edit sketch, Delete, Help. In "Planes": Sketch at distance, Change plane, Sketch at angle, Copy sketch, Sketch through points, Construction. In "Construction": Construction plane, Construction axis, Construction point, Sketch on shape, Construction solid, Show construction. In "View": Section view, Measure, Examine, Magnifier, Fit view, True size, Real room, In front of me. In "Examine": Apart, Examine surface, Strength. |

- **Pad, Pocket and Hole:** while you pull, move the thumbstick left or right to change between one side, two sides, two lengths and through all. A hole has only a depth and through all. Through all is not available for a pad.
- **Construction objects:** planes, axes, points and solids to build on. They are not part of the product, and no file for a printer has them. They follow the part when a size changes.
  - Start "Construction plane", "Construction axis" or "Construction point". Move the thumbstick up or down to change between the three.
  - Select the elements that give the object: points, lines, faces or planes. The app finds the type from your selection and shows the result. Push A to accept.
  - Move the thumbstick left or right if there is more than one result, for example two tangent planes.
  - Push the thumbstick in to type a value. The purple key selects distance, angle or position.
  - Plane at a distance: select one face, and type the distance or pull the arrow.
  - Plane at an angle: select a face and an edge, and type the angle.
  - Plane between two faces or two axes: select the two.
  - Tangent plane: select a round face, and a face, an edge, a point or a second round face.
  - Axis of a hole: select the round face. Axis where two faces meet: select the two faces.
  - Point: select a corner, the middle of an edge, a round edge for its centre, or a line and a face.
  - Then draw a sketch on a construction plane, or use it for "Mirror", "Split solid" or the end of a pad. Use a construction axis for a pattern or "Revolve". A pipe can go through construction points.
  - In a sketch, push A for a short time. Then select a construction object, or snap to it. The guide line follows the object.
  - The table of the object changes its values. "Change elements" selects new elements.
  - "Construction solid" makes the selected solid a frame: you can use its faces and edges, but it is not in the files.
- **Two lengths:** a pad or a pocket can go in the two directions of the sketch with different sizes. Move the thumbstick left or right until you see "Two lengths". Pull the first length and pull the trigger. Then pull the second length in the other direction. Each length can also stop at a face. A finished pad or pocket has a second arrow. If the arrow is weak, there is no second direction. Pull it to make one, and pull it back to 0 to remove it. The table of the feature has the row "Second length". A revolve has the row "Second angle".
- **Inclined sides:** while you pull a pad or a pocket, push "Inclined sides" on the hand panel and type an angle. With a positive angle, the shape becomes smaller away from the sketch, and its holes become larger. This is useful for a part that comes out of a mold, a funnel or a raised letter. The preview shows straight sides and the angle. The row "Angle of the sides" in the table of the feature changes it later. If the sides touch before the end, the error gives the largest possible length.
- **Thin wall:** draw one line, or some connected lines, and type a thickness. It is not necessary to draw the two sides of the wall. While you pull, move the thumbstick left or right: the thickness goes to the two sides of the line, to one side or to the other side. Walls that touch or cross become one shape. A closed shape becomes a tube. For a groove, start "Pocket" and then push "Thin wall" on the hand panel. The table of the feature can change the thickness and the side.
- **Rib:** make a sketch on a plane through the middle of the rib. Draw a line between the two faces, for example from a wall to the plate. Start "Rib" and type the thickness. The rib fills the space between the line and the solid. The ends of the line continue to the solid, so they do not need to touch it. If the rib goes to the incorrect side, change "Opposite direction" in its table.
- **Pad or Pocket up to a face:** while you pull, hold A and point to a face. Pull the trigger. The shape stops at the face, and follows it when the part changes. The face can be inclined or round. A flat face cannot be parallel to the pull direction. To use a length again, open the sizes of the feature in the history, and select "Up to a face". The row "Distance before the face" keeps a gap, for example 0.2 mm for a printed part.
- **Add, cut or new solid:** Pad, Revolve, Sweep, Loft and all solids have this selection when there is a solid. Move the thumbstick up or down before you accept the shape. Red shows a cut. If you put a box, a cylinder or a cone that cuts on a top face, it goes down into the solid. The row "Operation" in the table of the feature changes this later.
- **The solid that changes:** if a shape touches more than one solid, the feature shows an error. Open the table of the feature in the history. Push the button in the row "Solid that it changes", and select the solid.
- **Pad or Pocket up to the next face:** while you pull, push "Up to next face" on the hand panel, or say "up to next". A pad stops at the next solid. A pocket stops where the solid ends, for example at the inner side of a wall.
- **Start at a different place:** in the table of a pad or a pocket, "Start, from the sketch" is a distance. With "Start at a face", select a parallel face or a construction plane.
- **Hole:** point to a flat face and pull the trigger. A sketch is not necessary. The pointer finds the centre of the face and the centres of round edges, such as an existing hole. As an alternative, select a sketch with points or circles. Then move the thumbstick up or down for plain, counterbore or countersink. The app makes a sketch for the hole. Open it later to give exact distances.
- **Holes at each corner, or on a circle:** start "Hole" and point to a flat face. Move the thumbstick left or right until the text shows the type.
  - **A hole at each corner:** the pointer sets the distance from the edges, the same for all corners. The holes stay near the corners when the plate changes. A corner can have a fillet or a chamfer.
  - **Holes on a circle:** the pointer sets the radius and the position of the first hole. Move the thumbstick up or down for the number, 2 to 24. Point near the centre of a round edge to put the circle around it.
  - Pull the trigger. The next steps are the same as for one hole. The sketch has one dimension, and it moves all holes. For a different number on a circle, make the holes again.
- **Hole for a screw:** push "Screw size" on the number pad. "Screw" lets the screw through. "Thread" is for a screw that cuts its thread or for the tool "Thread". The app also sets the size of the head. The table of the hole in the history changes the screw, the clearance and the head.
- **Screw two solids together:** make the holes for the screw through the upper solid, with "Through all". Then open the table of this hole with "Edit sizes". If a solid is below the hole, push "Make the thread hole". The app makes the holes for the thread in that solid, at the same positions. The thread is three screw diameters long, or goes through a thin solid. Both holes use the same sketch, so they move together. For a heat-set insert, change the row "Hole" of the new hole.
- **More holes of the same type:** after a hole, push "Same hole" on the hand panel. Each pull of the trigger on a flat face then makes a hole with the same screw, head, nut and depth. Push B to stop. For the sizes of an earlier hole, select its face before you start the tool.
- **Hole for a nut:** select a screw size. Then move the thumbstick up or down until you see "Nut at the end". The hole gets a pocket with six sides for the nut. In the table of the hole, the row "Nut" moves it to the start of the hole. Other rows give the gap for the printer, the angle, and a slot to push the nut in from the side. "Distance of the nut" puts the pocket in the solid.
- **Hole for a heat-set insert:** in the table of the screw sizes, push "Insert". The app then sets the diameter and the depth, and the hole is complete. Manufacturers have different sizes, so compare the diameter with the data of your inserts. The table of the hole changes it, and selects a long or a short insert.
- **Sweep:** select the shape first. Then select the path: a second sketch, edges of a solid, or a pipe.
  - Pull the trigger on an edge. This also selects the edges that continue smoothly. Pull again to remove them. When all edges are selected, push A. The edges must make one line without branches.
  - You can also select the edges first, and then start the tool.
  - The path follows the solid when a size changes. "Change path" selects a different path later.
  - The table opens after the sweep. "Twist" turns the shape along the path. "Scale at the end" makes the end smaller or larger: 0.5 is half of the size. "The shape" sets if the shape turns with the path, keeps its direction, or stays upright. Only a shape that turns with the path can have a twist.
  - A path with a corner cannot have a twist. On a closed path, the twist must be a full turn, for example 360.
- **Wrap:** use it for a text or a mark on a knob, a cup or a ring.
  - Start "Sketch on shape" and point to the round face. Draw the text or the shape, and close the sketch.
  - Select the sketch and push "Wrap" on the hand panel. On the number pad, select "Raised" or "Cut", then type the height.
  - The lengths on the face are the same as in the sketch. The row "Operation" in the table changes between "Raised" and "Cut". "Change faces" puts the sketch on a different round face.
- **Fill with pattern:** use it for a grille, a light wall or a grip.
  - Point to a flat or round face and pull the trigger. On a full cylinder, the pattern has no visible start.
  - For a knob or a handle, select the type "Grip". On the number pad, select "Raised" and type a small height, for example 0.8.
  - The pattern does not go over the border and the holes of the face. As an alternative, select a closed sketch. "Select shapes" on the hand panel then uses only some of its shapes.
  - Type the size of one shape, the wall between the shapes, and the border. The face then shows the shapes and their number.
  - Move the thumbstick left or right to select honeycomb, round holes, slots or diamonds. Move it up or down to also use parts of shapes at the border.
  - The pattern goes through all. Push the thumbstick in to type a depth. On the number pad, select "Raised" or "Cut". "Wrap" has the same selection. Type a size more than zero, or 0 to go through all.
  - Pull the trigger to accept. With more than 300 shapes, the app first tells you their number, because the calculation can need more than one minute. Pull the trigger again to start it. The maximum is 3000 shapes.
  - The table changes all sizes later. Its row "Operation" changes between "Raised" and "Cut". It also has the length of a slot and the turn of the pattern. The pattern follows the face when its size changes. "Change faces" puts the pattern on a different face.
- **Pipe:** use it for a pipe, a cable, a bent wire or a bar. A sketch is not necessary.
  - Pull the trigger at each point. In free space, the point is before your hand. On a solid, it is on the surface. A point on a corner, or at the centre of a round edge, follows the solid when a size changes.
  - Keep the trigger pulled to move a point. B removes the last point.
  - Hold A for a part that is parallel to an axis, or perpendicular to the face where the pipe starts.
  - Move the thumbstick left or right to select straight parts with round corners, or a smooth curve.
  - Push the thumbstick in to complete the path. Then type the diameter, the radius of the corners and the wall. A wall of 0 makes a pipe without a hole.
  - If a radius is too large for a part of the pipe, the line becomes red, and the message gives the number of the point.
  - For a different section, draw a closed sketch first. Select it, and then start "Pipe". The origin of the sketch goes to the path. The Y direction of the sketch points up at the start.
  - Later, select a face of the pipe and push "Change points". Pull a point, or pull the trigger on the line for a new point. Push the thumbstick in on a point to remove it. The table of the pipe has the position of each point. You can type numbers and variables there.
  - "Sweep" and "Path pattern" can use a pipe as their path: point to the pipe.
- **Loft:** select two closed sketches or more, in sequence. A line shows the sequence. The first or the last sketch can have only one point, and the loft then ends in a tip. Move the thumbstick left or right to select straight or smooth sides, or a closed ring. Then push A. In the table of the loft, you can move or remove a section. Push "Change sections" to add one.
- **Fillet, Chamfer and Shell:** select all edges or faces. Then push A.
- **Some shapes of a sketch:** one sketch can make parts with different heights. Select the sketch and push "Select shapes" on the hand panel. Point to a shape and pull the trigger. Pull again to remove it. Then push "Pad" or "Pocket". The hand panel also has this button during the pull. If the sketch has open ends, the app asks for the shapes. To change the shapes later, select a face of the feature and push "Select shapes". You can also use the row "Shapes of the sketch" in the table of the feature.
- **Fillet with two radii:** push the purple key "Type" on the number pad before you type the radius. The pad then asks for the radius at the other end. Each end has its own arrow. In the table, "Change the two ends" exchanges the radii. A closed ring of edges has no ends, so it can have only one radius.
- **Chamfer with two sizes, or with a size and an angle:** push the purple key "Type" on the number pad before you type the size. The pad then asks for the second value. The arrows on the model show the size on each face. In the table, "Change the two faces" exchanges them.
- **Many edges:** in Fillet and Chamfer, pull the trigger on a face to add all its edges. Pull again to remove them. On the hand panel, "Smooth edges" adds the edges that continue from the selected edge, for example around round corners. "Same edges" adds the edges with the same length and direction, for example the four vertical edges of a box. "All edges" selects all edges of the solid.
- **Draft:** select the faces to tilt and push A. Then select the flat face that keeps its size, or push A to use the bottom of the solid. Type the angle.
- **Gear:** set the position. Then type the module, the number of teeth and the thickness. The module sets the size of the teeth. Two gears turn together only if they have the same module and the same pressure angle.
  - The table shows the pitch diameter. The distance between the centers of two gears is half of the sum of their pitch diameters.
  - "Gap between the teeth" starts with 0.1 mm for a 3D print. "Diameter of the middle hole" makes a hole for the shaft.
  - "Teeth on the inside" makes a ring with internal teeth.
  - For slanted teeth, type "Slant of the teeth" in the table. They make less noise, but they push the gear along its axis. "Herringbone teeth" removes this push. A second gear gets the correct slant automatically.
  - A worm is a screw that turns a gear slowly. Select "Add a worm" in the table of a gear. If the gear has straight teeth, the app gives them a slant of 5.7 degrees. A larger slant makes a thinner worm.
  - Bevel gears turn an axis to a different direction. Type "Bevel: teeth of the second gear" in the table. Then select "Add the second gear". "Angle between the axes" is 90 degrees if you do not change it.
  - A rack is a straight bar with teeth. Select "Add a rack" in the table of a gear, or "Straight bar (rack)" for one without a gear.
  - "Clone" in the table of a gear makes the same gear again. "Add a gear" asks for a different number of teeth. The new gear is on a circle around the first gear, and its teeth fit at each angle.
  - To move the new gear around the first one, select it in the history and pull its arrow. Hold the grip for small steps. As an alternative, type "Angle around the first gear" in the table.
  - The new gear follows each change of the first gear. You can also clone the clone, for a row of gears.
- **Thread:** the outer diameter of a bolt is the diameter of its cylinder. For M8, make a cylinder of 8 mm. The hole of its nut has 6.65 mm. For a printed part, type "Gap of this thread" in the table, for example 0.1 mm for the bolt and 0.1 mm for the nut. A long thread needs some seconds.
- **Bolt and nut:** set the position. Type the diameter, the length without the head, and the gap. 6 makes an M6 bolt with the usual pitch, head and nut. The app makes two solids. The gap is the distance between the two threads. Each thread gets half of it.
  - On the pad for the diameter, the purple key changes between six sides and a round head, for example for a knob.
  - The tables change the pitch, the head, the nut and the chamfer at the start. The gray sizes are the usual sizes. They change with the diameter until you type your own size.
  - "Add a nut that fits" makes one more nut from the values of the bolt. If you type a new number in the bolt, push "Change the nut" in its table. A variable changes the two together.
  - A very large gap removes the thread. For M3, use 0.2 mm or less.
- **Helix:** the sketch is the section of the wire. Put it at the side of the axis. The pitch must be larger than the wire, because the turns must not touch.
- **Combine selected solids:** select one face of each solid first. Then push "Join" or "Subtract" on the hand panel. "Join" can use more than two solids.
- **Subtract:** the first solid stays. The app removes the second solid from it. Then the app asks for the gap around the second solid.
  - For parts that go into each other, type the gap, for example 0.2 mm for a 3D print. The gap is the same on all sides. The app remembers it for the next time. Type 0 for no gap.
  - The purple key "Second solid" selects if the second solid stays in the part.
  - With a gap, the table of the feature opens. Push the button of "The space is" to open the space to one side, so that the second solid can go in. For example, "Open up" continues the space to the top.
  - A variable or a calculation is possible for the gap. To examine the result, use "Examine fit".
  - The second solid can also be a mesh. For clay, use "Make solid from clay" first. For a scan, make a surface and a mesh first. Then the gap has flat triangles.
- **Position of a solid:** the pointer finds corners, the middle of an edge, and the centre of a face or of a round edge. A text shows which one. At all other places, the solid goes to the grid. The table of the solid in the history has the position X, Y and Z. You can type variables there.
- **Move solid:** select a point of the solid, for example a corner. Then select the new position of this point. Orange lines show the solid at its new position. The table then opens. Type exact distances there, or angles to turn the solid about its centre. To use only the table, select a face of the solid before you start the tool, and push A. If the part has only one solid, you do not need to select it. "Turn by 90°" turns the solid about the X, Y or Z axis. If you move the same solid again immediately, the same row of the history changes. Holes and fillets that you add later stay on the solid.
- **Put on solid:** this tool turns and moves a solid until it sits on a different solid. Select a flat face of the solid that moves. Then select a flat face of the other solid. The solid moves immediately. For a bolt or a hole, select two round faces or round edges, and the two axes agree. Then:
  - Move the thumbstick up or down to turn the solid over. Move it left or right to turn it by 90 degrees.
  - Push the thumbstick in to type a distance between the faces.
  - Select a second pair, for example a second hole of each solid. This stops the free rotation. You can also select a third pair.
  - Push A to accept. Push B to put the solid back.
  - The table of the feature changes the distance, the angle and the position along the face. The solid follows when one of the two solids changes.
- **Scale:** this tool makes a solid larger or smaller. Use it, for example, for the shrinkage of a 3D print, or for an imported file with incorrect units. If there is more than one solid, select it first. Type the factor: 2 makes the solid two times larger. The table then opens:
  - "Size X, Y, Z" shows the size of the solid. Point to one of these sizes and type the real size. The app then calculates the factor.
  - "In percent" accepts a percentage, for example 101.5.
  - "Different for X, Y and Z" gives a factor for each direction. Round faces then become free curved faces. You cannot make a thread on them, and the arrows for the earlier sizes are not there.
  - "Point that does not move" is the centre of the solid, the origin or a corner. For a corner, the model shows the solid before the scale. Select the corner there.
  - Features that you add later keep their size and stay on their faces.
- **Split solid:** use this to print a large part in two pieces, or to make a box and its lid from one solid. If there is more than one solid, select it first. Then select what divides it: a base plane, a flat face, or a line of a sketch. A line of a sketch must go fully through the solid, and all its parts must connect. A closed shape divides the solid into its inner and outer part. With a plane or a face, pull the arrow to move the plane, or push the thumbstick in to type the distance. Before you select the plane, move the thumbstick up or down to keep only one side. The table of the feature changes this later.
- **Lid:** make a box with "Shell", and then push "Lid" on the hand panel. The app uses the flat face around the opening. If there are more solids or openings, select this face first. The lid is a new solid with the outline of the box. Its edge goes into the box, with a gap of 0.2 mm on each side. The table of the lid has all the sizes: thickness, height and width of the edge, and gap. If you change the box, the lid changes too.
  - **With a snap:** the edge has a small ridge, and the box gets a groove for it. Thus the lid stays closed. Select the type with the thumbstick before you select the face, or later in the table. The wall must be at least 1 mm thick.
  - **With screws:** the box gets a post with a hole in each corner, and the lid gets a hole for each screw. The table has the screw size (M2 to M10), and all other sizes change with it. The holes in the box are for a thread, for a heat-set insert or for a nut. A nut goes into its slot from the side, before you close the lid. The head of the screw can be on the lid, in a counterbore or in a countersink. For a head in the lid, a thicker lid is usually necessary.
  - **With clips:** the lid gets arms with hooks, and the box gets an opening for each hook. Push the lid down until the hooks go into the openings. Use this for a box with stiff walls.
    - The table has the width, length, thickness and hook of the clips. "Openings" puts them through the wall, so that a tool can push the hooks back, or hides them in the wall.
    - "Stretch of the arm" shows how much the plastic must stretch when the lid closes. A small value is better, because an arm can break. Use a longer or thinner arm, or a smaller hook.
    - Print one small box first as a test. If you print the lid flat, the layers go across the arms, and the arms break more easily.
    - The clips are in the middle of two opposite walls. A box with three or five walls gets one clip at each wall. If a hole is there, the clips move along the wall or become shorter. To change them, push "Set or remove clips" in the table, and point near a straight wall.
  - **Places of the screws:** the app puts them in the corners, and they follow the size of the box. To change them, push "Set or remove screws" in the table. Point into the opening and pull the trigger to set a screw, or to remove the screw at this place. Push A to complete. Set "Places" to "Automatic" to put them in the corners again.
  - **Closed solid:** select its top face. Then pull the arrow to the height of the cut. The app makes the two parts hollow with the thickness of the table. If the solid is hollow already, its walls stay.
  - For a print, move the lid away from the box first, or use "Print plate".
- **Copy solid:** it operates as "Move solid", but the first solid stays and the copy is a new solid. If you change the first solid, the copy also changes. Features that you add later to one of them do not change the other.
- **Axis of a pattern:** select the X, Y or Z axis, an edge, or a round face. For a circle of holes, select the round edge of the plate or of the hole in the middle. Mirror accepts a base plane or a flat face. The copies follow the edge or the face when a size changes. If the pointer finds a different item, move the thumbstick left or right.
- **New plane or axis:** open the table of the mirror, the pattern or the split solid. At "Plane", "Axis" or "Direction", push "Select" and select an item in the model. The model then shows the part before this feature. The left button gives the base planes or the base axes.
- **Mirror and patterns:** they copy the full last solid. To copy only one feature, for example a hole, select one of its faces first. Then start the tool and select "This feature" or "Full solid". The model shows the feature in pink. You can select faces of more than one feature, for example a boss and its hole. For rows and columns, select a face of a line pattern and say "rows and columns", or push "Second direction". To remove one copy, push "Leave out copies", point to the copy and pull the trigger. Do this again to bring it back. The button "Copy feature" on the hand panel does the same. The table of the feature in the [History](#history) also has buttons for it. The copies join the solid. To make a new solid from them, move the thumbstick up or down until you see "New solid". You can change this later in the row "Copies" of the table. The row "Direction", "Axis" or "Plane" gives a different direction with each push. The copies of one pattern are one solid, also if they do not touch.
- **Sketch at distance:** select a base plane. Then type the distance.
- **Sketch at angle:** select a base plane or a flat face. Select the line that the plane turns about. This is an axis or a straight edge. Then type the angle. You can change the angle in the history.
- **Sketch through points:** select three corners of a solid.
- **Change plane:** select a finished sketch. The model then shows the part before this sketch. Select a base plane or a flat face. The features that use the sketch follow it. A table opens. There you can type a distance and an angle, turn the sketch by 90 degrees, and turn it over. In the history, push "Plane" to open the same table.
- **A sketch that lost its face:** the hand panel shows "Change plane". Start the tool and select a new plane. It is not necessary to draw again.
- **Copy sketch:** select a sketch, and then a plane or a flat face. Move the thumbstick up or down to select the type of copy. An independent copy does not change with the first sketch. A copy that follows gets each change of the first sketch. "Edit sketch" on this copy opens the first sketch. To stop this, push "Make independent" in its table.

## Measure

To measure between points:

1. Open the wheel. Select "Data", then "View", then "Measure". You can also say "measure".
2. Point to a corner, the middle of an edge, a centre, an edge or a face, and pull the trigger. For a point of the surface, move the thumbstick up or down first.
3. Set the second end. The view shows the distance, and its parts along X (red), Y (green) and Z (blue).
4. For an angle, set a third point. The angle is at the second point.
5. Push A to start again, or B to stop.

To keep a measurement:

1. Set the two or three ends. Push "Keep" on the hand panel. You can also say "keep measurement".
2. The line and the value stay in the model. They change when the part changes.
3. Push "Measurements" on the hand panel for the table. Push a name to change it. Push the type to change the value, for example from the shortest to the longest distance.
4. To use the measurement in a size, type its name, or push it on the number pad. A variable cannot use it.

If a later feature changes a measurement that it also uses, this feature has no effect and shows an error. To see the model without the lines, push "Hide all" in the table.

To measure faces and edges without a tool:

1. Stop the tool with B.
2. Select a face or an edge. The hand panel shows its length or area, and its diameter if it is round. For a face, it also shows the size of the solid along X, Y and Z, and its volume. If the solid has a material, it shows the weight.
3. Select a second face or edge. The hand panel shows the shortest distance and the angle. A line in the view shows the distance. If one of them is round, for example a hole, the first size is from its centre. Between two holes, this is the distance between the centres. "Make variable" uses it.
4. To use the value again, push "Make variable". The app gives a name. Change it if necessary, and push OK. If the two elements touch, the variable contains the angle.

The variable is a number. It does not change when the part changes. The two elements can be on different solids. The tools on the hand panel use the last element.

## Weight and centre of gravity

1. Open the wheel. Select "Combine", then "Solids".
2. Push "Material" in the row of a solid. Select a material. The table shows a typical density for each one. If you know the exact density, push "Type the density".
3. The row now shows the weight of this solid. Below the rows, you see the weight of all visible solids.
4. Push "Centre of gravity". A yellow and black mark shows the common centre of gravity of the visible solids. The hand panel shows its position. Push the button again to hide it. You can also say "weight".

The weight is that of a full solid. A 3D print with an infill weighs less. The part file keeps the materials.

## Examine the fit of solids

Use this before you print parts that go together.

1. Select a face of each solid that you want to examine. To examine all visible solids, select nothing.
2. Open the wheel. Select "Combine", "Print", then "Examine fit". You can also say "examine fit".
3. A list shows the pairs of solids that overlap, with the volume of the overlap. The overlap is red, and you can see it through the solids. Solids that only touch are not in the list.
4. To find small gaps, push "Smallest gap" and type a distance, for example 0.2 mm. The places with a smaller gap are orange, and the list shows the smallest gap of each pair. Solids that touch are now also in the list.
5. Push a row to see only this pair. A mark shows the place. Push the row again to see all pairs.
6. To correct the pair, push the name of one solid next to "Make space". This solid then gets a space for the other solid, with the gap. The other solid does not change.
7. Push "Complete" to remove the colors.

For a part with many solids, this can take some time. You can continue to work, or push "Stop". If you change the part, the app examines it again. To open the list again, push "Examine fit" on the hand panel.

## Divide a part and add pins

Use this for a part that is larger than your printer. The pins keep the two pieces in the correct position for the glue.

1. Divide the solid with "Split solid". Use a plane or a flat face, and keep the two sides.
2. Push "Pins" on the hand panel. You can also say "add pins". The solids become transparent. The app sets two to four pins automatically.
3. To set a different pin, point to the cut face and pull the trigger. To remove a pin, point to it and pull the trigger.
4. Push A. The table shows the diameter, the depth and the gap. The start value of the gap is 0.1 mm on each side.
5. Push "Shape" for round pins, square pins or a dovetail. A dovetail goes through the full part. It holds without glue, and you slide the two pieces together.
6. Push "Pins" to select the side with the pins. "Loose" makes holes in the two pieces, and the pins are a separate solid.

If a pin comes out of the solid, the feature shows an error. Make the pin smaller, or move it. To change the pins later, open the history.

## Make a hinge in one print

"Printed hinge" joins two solids along an edge, for example a box and its lid. You do not need a screw or a pin, and you do not assemble the parts.

1. Make a lid, or divide a solid with "Split solid". The two solids must touch at a straight outer edge.
2. Open the wheel. Select "Edges", "Faces", then "Printed hinge". You can also say "printed hinge".
3. Point to the edge and pull the trigger. The table shows the sizes. The start values are a diameter of 6 mm and a gap of 0.3 mm.
4. If the round parts do not turn after the print, use a larger gap.

Each hinge turns to the outer side of the edge. The app removes a thin layer between the two solids, so that they do not join during the print. If you print them open, set "Space between the solids" to "No". To see the movement before the print, use "Joint" and select a round part as the axis.

Print the two solids together in one file, and do not move them apart.

## Make posts for a circuit board

"Screw post" makes posts with the correct holes, so you do not need to know the diameters.

1. Open the wheel. Select "Edges", "Faces", then "Screw post". You can also say "screw post".
2. Point to the floor of the box. Move the thumbstick right for a post at each corner. Pull the trigger at the correct distance from the edges.
3. Push the purple key until it shows your screw. Then type the height.
4. In the table, "Holes" changes from a thread to a heat-set insert or a nut. "Foot" makes the posts wider at the bottom, so that they are stronger.

One dimension in the sketch moves all posts.

## Screw solids together

"Screw connection" makes the holes in all solids in one step.

1. Put the solids together. Then open the wheel. Select "Cut", "Hole", then "Screw connection". You can also say "screw together".
2. Point to the face where the heads of the screws are. Move the thumbstick right for a screw at each corner. Pull the trigger.
3. The table shows the screw and its length. Push "Head" or "End" for the next type. The end can be a thread, a heat-set insert or a nut.
4. To see the screws, set "Show the screws" to "Yes". The files for the printer do not have them.

If a solid changes, the holes and the length of the screw change too. The app uses the two nearest solids. To use a different one, push "First solid" or "Last solid".

## Make storage boxes on a grid

"Grid box" makes boxes and plates of the Gridfinity system. One cell is 42 × 42 mm, and one unit of height is 7 mm.

1. Open the wheel. Select "Solid", "More", then "Grid box". You can also say "grid box".
2. Set the position. Type the number of cells in X and in Y, and the height in units.
3. For a plate, push the purple key at the first number. A plate has no height in units.
4. In the table, change the number of spaces, the walls, the floor and the magnets. All numbers can use variables.

With "No edge at the top", a box is lower, but no second box stands on it. To cut an opening or to add a text, use the usual tools after this step.

## Move parts on a hinge or a slide

Use this to see if a mechanism operates before you print it, for example a lid on a box.

1. Put the two solids together with "Put on solid".
2. Open the wheel. Select "Combine", "Move", then "Joint". You can also say "joint".
3. Open the wheel again and select "Hinge" or "Slide". "Hinge and slide" permits the two movements.
4. On the solid that moves, select the hole, the pin or the edge of the axis. Then select the solid that holds it. If the part has only two solids, the second selection is not necessary.
5. A table shows the joint. To set limits, push "From" and "To", for example 0 and 110 degrees. Push "Show the solids".
6. Point to the solid, hold the trigger and pull. It moves only on its joint. Red shows where it goes into a different solid.
7. To see how far the solid can go, push "Stop at contact" on the hand panel, and then "Play". The app moves the solid and tells the values of the two contacts. Push B to stop.
8. Push "Put back" to see the normal positions, or "Finish joints" to go back to the part.

You can also select the hole, the edge or the face before "Joint". A flat face makes a slide, and the others make a hinge. "Type" in the table changes this. To set a limit quickly, pull the solid to it before you push "From" or "To".

The movement is only for the view. The part, the exports and the measurements always use the normal positions. The part file keeps the joints. Each solid can have one joint. A solid on a moving solid goes with it, but a closed chain, for example four bars, is not possible.

For a second gear or a rack, select "Turn them" in its table. The app makes the joints, and you can pull the gear immediately. For other solids, make a joint for each one. Then select "Turn together", and select the two solids. A slide can also move with a hinge.

The red parts come from triangles, so they are not exact. For the exact overlap at the normal position, use "Examine fit".

## Print a part

1. Select the flat face that goes on the printer. If the part has more solids, select one face of each.
2. Say "print side". Or open the wheel, and select "Combine", "Print", then "Print side".
3. Say "find thin walls". The red areas are too thin. Push "Complete".
4. For more than one solid, say "print plate". Examine the places, then push "Export plate". For one solid, open the Files panel and push "Export".
5. Push "3MF". Then push "Copy to Download", and open the file with the program of your printer.

After you set the size of your printer, the table "Export" tells you if the solid is too large for it.

## Put the solids on the print plate

Use this to print more than one solid at the same time, or to see if a solid fits in your printer.

1. Select the flat bottom face of each solid, and push "Print side" on the hand panel. You can select the faces of all solids first and push it one time. Without this, a solid keeps the direction that it has in the model.
2. Open the wheel. Select "Combine", "Print", then "Print plate". You can also say "print plate".
3. The first time, a table asks for the size of your printer. Push a size, for example 220 x 220 x 250, or type the width, the depth and the height. Then push "Show the plate".
4. The app puts all visible solids and sculptures on the plate. To move a solid, point to it, hold the trigger and pull. To turn it, move the thumbstick left or right. "Arrange" puts all solids on the plate again.
5. To put a different side down, select the solid and push "Next side down". Push it again for the next flat side. Then push "Arrange" if the solid is red.
6. To print a solid more than one time, select it and push "Copies".
7. A red solid does not fit: it is too high, it is outside the plate, or it touches a different solid. Point to it to read the reason and its size.
8. Push "Export plate", then 3MF, STL or OBJ. The file has these places. Push "Finish plate" to go back to the part.

The model does not move. The part file keeps the places. In the table "Export", the first row lets you export without the print plate. A file with only one solid does not use the places.

If you hide a solid, it is not on the plate. A new solid gets a free place, and the others stay.
## Find walls that are too thin

Use this before you print. A 3D printer cannot make a wall that is thinner than the line of its nozzle.

1. To examine only some solids, select a face of each one. To examine all visible solids, meshes and sculptures, select nothing.
2. Open the wheel. Select "Combine", "Print", then "Find thin walls". You can also say "find thin walls".
3. The start value for the smallest wall is 0.8 mm. This is two lines of a nozzle with 0.4 mm. To change it, push "Smallest wall" and type a different value.
4. The areas that are too thin are red. The list shows the smallest wall of each object.
5. Push a row. The view moves to the thinnest place of this object, and a mark shows it.
6. Push "Complete" to remove the colors.

A sharp edge is not an error if the angle between its two faces is more than 30 degrees. Push "Stop" to stop a long calculation. If you change the part, the app examines it again. To open the list again, push "Find thin walls" on the hand panel.

## Calculate the strength

This tool shows if a part can hold a force, and how much it bends.

**The calculation can be slow.** It starts only when you push "Start". You can continue to work, and you can push "Stop". A large or thin part needs the most time.

1. Select a face of the solid. Open the wheel. Select "Data", "View", "Examine", then "Strength". You can also say "strength".
2. Select the faces that cannot move, for example the faces at the screws. Push "Hold". They become blue.
3. Select the faces where a force pushes or pulls. Push "Force" and type the size in newtons. 10 N is approximately the weight of 1 kg. An arrow shows the direction. Push the direction in the table to change it.
4. Push the name of the material to select a different one. If you have the data sheet of your material, type its strength and stiffness.
5. Push "Start". The first colors are not exact. Each subsequent step is more exact. Push "Quick" to change to "Fine". This gives a more exact result, but it needs much more time and memory.
6. Read the result. "The part can hold approximately 3 times this force" is good. Less than 2 times is not much.
7. Push "Largest stress" or "Largest movement" to see the place. Push "Show the movement larger" to see how the part bends.
8. Push "Complete" to remove the colors.

If you change the size of a force or the strength, the result changes immediately. For a different face or direction, push "Start" again. To open the table again, push "Strength" on the hand panel.

A printed part is weaker between its layers. Set the "Print side" of the solid first. Then the calculation also examines the pull between the layers.

**The result is an estimate. Do not use it as a proof that a part is safe.** The calculation uses a full solid, without the empty spaces of a print. It does not include impact, heat, or many repeated forces. A sharp inner corner always gives a high stress: add a fillet there.

## See the inside of a solid

1. Open the wheel. Select "Data", then "View", then "Section view". The app cuts the part through the middle and hides the near half.
2. Move and turn the second hand to move the plane. Near an axis of the model, the plane goes to the axis.
3. Move the thumbstick left or right to change the cut: one plane, a corner of two or three planes, or a box. For a box, move it up or down to change the size.
4. Pull the trigger of the first hand. The plane stops, and you can select the faces and edges that you see. Push B to remove the plane.
5. To cut through a hole, select its round face or edge before you start the tool. The plane then goes through its axis immediately. With two selected holes, it goes through the two axes.
6. To remove the plane later, push "Section view" on the hand panel, or start the tool again.

The hand panel then also has "Type of cut", "Move cut" and "Look at cut". To show a screw complete, select one of its faces and push "Do not cut".

In a sketch, a solid can hide the lines. Push "Cut at sketch" on the hand panel. The app hides the material between you and the sketch plane. Push the button again to see the full solid. The full solid also comes back when you complete the sketch.

To draw on the inner side of a solid, push "Cut lines". The app copies the lines where the sketch plane cuts the visible solids. The lines follow the solids, and "Undo" removes them in one step.

The section does not change the part. The cut surface is orange, and you cannot select it. A sketch always shows the full solid.

## Examine a surface

Use this before you print a visible part. Small faults are easy to see in stripes.

1. Open the wheel. Select "Data", "View", "Examine", then "Examine surface". You can also say "stripes".
2. Move your head or the part, and look at the stripes. They do not stop at the edge of two faces if the faces are smooth together.
3. Push "Type of colors" on the hand panel for the curvature. Point to a place to see its smallest radius.
4. Push it again for the angle. Green faces have more than the given angle to the direction, and red faces have less. Blue faces look to the opposite side. To set the direction, select a flat face and push "Set direction".
5. Start the tool again to see the normal colors.

The tools of the part continue to operate, so you can see the effect of a change immediately. A sculpture shows the colors also while you change it. The section view hides the colors.

## See how the solids go together

"Apart" moves all solids apart, for example a case, its lid and its screws. The part and the exports do not change.

1. Open the wheel. Select "Data", "View", "Examine", then "Apart". You can also say "explode".
2. Move the thumbstick left or right to change the distance.
3. To give a solid a different direction, point to it, hold the trigger and pull. Hold A to change only its distance.
4. Push "Put back" to see the normal positions, or "Finish" to go back to the part.

Only visible solids move. Hide the solids that you do not need first.

## Hide, name and color the solids

If the part has more than one solid, for example a housing and a lid, you can hide the lid to work on the inside.

1. Select a face of the solid. Open the wheel, and select "Combine", then "Hide solid". You can also say "hide solid".
2. To show all solids again, push "Show all solids" on the hand panel. You see this button when nothing is selected.

For more functions, open the wheel and select "Combine", then "Solids". Each row is one solid:

- Push the name to change it. Exported files and the other tables use this name.
- "Color" opens a group of nine colors.
- "Material" sets the material for the weight. See [Weight and centre of gravity](#weight-and-centre-of-gravity).
- "Hide" and "Show" change one solid. "Only" hides all other solids.
- "Delete" deletes the solid. The other solids do not change. Usually, its features also go away, but its first sketch stays. If a different solid needs these features, they stay, and the history gets the row "Delete solid". Delete this row to get the solid back.

A hidden solid does not stop the pointer. Its features continue to operate. Before an export, the app asks if the file must contain it. The part file keeps the name, the color, the material and the hidden solids. The files 3MF, GLB and STEP also contain the colors.

## Keep a view

1. Turn the model. Hide solids, or start "Section view" or "Apart", if necessary.
2. Open the wheel. Select "Data", "View", "Examine", then "Views". You can also say "views".
3. Push "Keep this view" and type a name.
4. To see the view again, open the table and push its name. The model turns in front of you, also if you lie down.

The part file contains the views. If a view hides or shows solids, X shows them as they were.

## Look from the front, the top or a corner

A small cube is above the hand panel. It turns with the model. Point to a side or a corner of the cube and pull the trigger. The model turns so that you see this side. You can also say "front view", "top view" or "corner view". The cube is not there while a sketch is open.

## See the part on a real table

1. Open the wheel. Select "Data", then "View", then "Real room". The room around you becomes visible.
2. In the same group, select "True size".
3. Hold the grip of the second hand and put the part on the table.

If you change the size of the view, the part does not have its true size. Select "True size" again. To hide the room, select "Real room" again. The app does not get the pictures of the cameras.

## See small items

Push "Magnifier" on the hand panel. A round field around the pointer shows the area three times larger. The rest of the view does not change. Dimension texts are not in the field. In a sketch, also hold the grip of the first hand to move the pointer slowly.

## Change a finished feature

1. Stop the tool with B.
2. Select a flat face, a round face, a fillet or a chamfer. An arrow shows the size that moves this face.
3. Point to the arrow. Hold the trigger and pull. The solid changes while you pull.
4. Release the trigger.

The arrow is red if the size is not possible, or if the feature is a pocket. If you release it with a size that is not possible, the last correct size stays. One undo puts back the size before the pull.

The arrow of a face can change a size of the feature, a dimension in its sketch, or a variable. The text at the arrow shows which one. If a variable controls the face, all sizes with this variable change. If no size controls the face, add a dimension to the sketch first. Then a face of a pad or a pocket shows the arrow of the length.

To type the size, push the thumbstick in. The table of a feature in the history also shows the arrow. A feature that stops at a face, or goes through all, has no arrow.

To say new sizes:

1. Select a face of the feature, or open the table of the feature. The hand panel tells which sizes you can say.
2. Hold the trigger of the second hand and say them in one phrase, for example "diameter six depth ten". The solid changes immediately, and one undo puts all sizes back.

If a number replaces a variable, the app tells you. A number without a name is for the arrow.

The table of a feature also shows the dimensions of its sketch. Point to a dimension: the model shows its line in white. Pull the trigger to change it. The sketch does not open.

You can also change all other features from the model:

1. Stop the tool with B.
2. Select a face or an edge. The hand panel shows the name of the feature that made it.
3. Push "Edit sizes", "Edit sketch", "Copy feature", "Hide feature" or "Delete" on the hand panel.

To add or remove an edge of a finished fillet or chamfer:

1. Select a face of the feature. Push "Change edges" on the hand panel. For a shell, a draft, a thread, "Move faces" or "Remove faces", push "Change faces". The table of the feature has the same button.
2. The model shows the solid before the feature. The elements in use have a color. Pull the trigger on an element to add or remove it.
3. Push A. To stop without a change, push B.

To select an item that is behind other items, point to it and move the thumbstick left or right. The text shows the position, for example "2 of 5". Pull the trigger to select the item. If you move the pointer away, the nearest item comes back. This also operates in tools that ask for faces, edges or solids.

When you type a new size or the value of a variable, the model shows the result before you push OK. Move the thumbstick up or down to change the value in steps. If you cancel, the old value comes back.

### Change an imported solid

An imported solid has no sizes. You can change its faces directly. The two tools also operate on all other solids.

1. Select a flat face. Push "Move faces" on the hand panel. An arrow shows on the face.
2. Pull the arrow, or push the thumbstick in to type the distance. The adjacent faces become longer or shorter. For a hole or a cylinder, the arrow changes the radius.
3. Push B to stop. If you did not move the face, the app removes the step.

To remove a hole, a pocket, a raised shape, a letter or a thread, select one of its faces and push "Remove faces". The app finds the other faces. You can also select one face of each of more shapes, for example of each letter. For a round edge, or a shape that crosses the border of a face, select all its faces. The app closes the solid. If this is not possible, the solid does not change, and the panel shows the reason.

## Size after a shape

After a line, a circle, an ellipse, an arc or a box, a number pad opens at the side. It shows the size of the shape.

- To set the size, type it and push OK. As an alternative, hold the trigger of the second hand and say "size twenty".
- To ignore the pad, continue to draw. The pad closes.

## Letters and engravings

1. In a sketch, hold B and select "Curve", then "Text".
2. Type the text. "ABC" gives capital letters, and "#&?" gives signs. As an alternative, hold the trigger of the second hand and say the words. Push OK.
3. Set the start of the text. Set the end. The app shows the letters while you move.
4. Type the height of the letters, and push OK. This is the height of a capital letter. To keep the present size, continue to work.
5. Complete the sketch. "Pad" makes solid letters. "Pocket" engraves the text in a solid. For an engraving, start the sketch on a face of the solid.

A text has a base line. You can move its ends, and use constraints on it as on a line. To change the words, select the text and push "Edit text" on the hand panel. "Dimension" changes the height. "Centre on face" puts the text in the middle of the face. If you change the words or the height later, push it again.

## Draw over a photo

You can put a photo or a plan on the plane of a sketch, and then draw on it. For a photo, hold the camera straight above the object. Put a ruler next to it, at the height of the edges that you want to measure.

1. Copy the picture to the headset. "Move files without a cable" tells you how.
2. In a sketch, hold B and select "Curve", then "Picture". Push "Select a file". Without an open sketch, "Import" in the Files panel makes a new sketch for the picture.
3. Push "Find a ruler". A green line shows the marks that the app found. Examine the unit, and push "Use 1 mm". If the unit is different, type the length of the green line. If the ruler has marks at its two sides, the app can also see that the camera was tilted. Then push "Use 1 mm, and correct the angle". The table opens again, and the usual next step is green.
4. If there is no ruler, push "Two points". Set two points with a known distance, type the distance, and push OK.
5. To put a point of the picture on the origin, push "Move a point". Set the point, and then the origin.
6. To turn the picture, push "Make straight". Set the two ends of an edge that must be horizontal or vertical.
7. Draw over the picture. "Strength" makes the picture less or more transparent.

To change or hide the picture later, select "Picture" again. Each sketch can have one picture. The picture is in the file of the part. It is not in an export.

### Measure in the photo, and correct a size

1. In the table of "Picture", push "Measure a size". You can also say "measure picture".
2. Point to an orange line or circle and pull the trigger. The app shows its length or its diameter. To measure a distance, set two points. They snap to the corners and the centres of the edges.
3. If you know the real size, for example from a caliper, point to the number and pull the trigger. Type the real size. As an alternative, hold the trigger of the second hand and say it, for example "thirteen point five millimetres". Examine the number, and push OK.
4. The app corrects the scale of the photo, so all other sizes change too. Undo brings the old scale back in one step.

You can give more than one real size. The app then uses the scale that agrees best with all of them, and shows the difference. If sizes in different directions do not agree, it offers one scale for the width and one for the height.

If a real size differs more than 3 % from the photo, the app asks if the surface has the same height. A higher surface looks larger in the photo. Select "Different height" to keep the scale.

Push "sizes" in the table of "Picture" to see the list. There you can change or remove each size. To remove a size on the number pad, push "Remove". The lines that are already in the sketch do not change. The sizes on a second plane also do not change.

### Use the edges of the photo

1. In the table of "Picture", push "Show" in the row "Edges". Orange lines show the edges that the app found. "Fewer" and "More" change their number.
2. Draw. The points snap to the corners, the centres and the lines of the orange edges.
3. To copy an edge, select "Picture edges" on the wheel. Point to an orange edge and pull the trigger. It becomes a line, an arc or a circle of the sketch.
4. To copy the full outline, push the thumbstick in. The app connects its ends.

Only your real sizes become dimensions. Add the other exact sizes, because a photo is never fully accurate. Shadows and reflections also give edges.

### Find the outline of a part

This tool finds the full outline and the round holes of one part in the photo.

1. Set the scale first, for example with "Find a ruler".
2. In the table of "Picture", push "Find the outline of a part". You can also select "Part in picture" on the wheel.
3. Point near the part and pull the trigger. Then set the opposite corner of the frame. The frame must contain the full part, but no other object, such as the ruler.
4. Examine the green outline. To move a corner, point to it and pull the trigger. Then point to the correct position and pull the trigger again. B brings the corner back.
5. To add a corner, point to a line and pull the trigger. To remove a corner, put it on the next corner.
6. To ignore a hole, point to it and pull the trigger. It becomes grey.
7. Push the thumbstick in. The app copies the outline and the holes into the sketch, in one undo step. Almost horizontal and vertical lines become exact. If the part is turned in the photo, its lines become parallel or perpendicular to the longest line. Holes of almost the same size become equal.

If the app does not find the part, it gives you the frame, and you can move its corners to the part. If the outline is not correct, set a new frame that is nearer to the part. If a line must not be straight, delete its constraint.

If you gave real sizes in the photo, they become dimensions of the copied lines and holes. Measure between corners or centres, or measure a full circle. Add the other exact sizes yourself. If nobody set the scale of the photo, the app asks before it makes the copy.

### Photo from an angle

One row of marks gives the scale in only one direction. If the photo shows the two sides of a ruler with marks, "Find a ruler" corrects the angle. Without them, the app needs a flat rectangle of a known size, such as a sheet of paper or a bank card. It must be on the same surface as the object.

1. In the table of "Picture", push "Photo from an angle". Select the type of the rectangle, or type its size.
2. A green frame shows the rectangle that the app found. Push "Yes", or push "Other frame".
3. If the frame is not correct, push "Set the corners", and set the four corners. The app then finds the exact position of each corner.

The photo then shows the surface from above, in the correct size. This also gives the distance of the camera.

### More planes for one photo

The size is correct only for one height. A surface nearer to the camera looks too large. With the camera at 300 mm, a surface 20 mm above the ruler looks 7 % too large.

1. In the table of "Picture", push "Add a second plane".
2. If the app asks for the distance of the camera, measure it or estimate it, and type it. Some photos contain the data of the lens. Then the app calculates the distance from the scale.
3. Type the distance of the new plane. A positive distance is in the direction to the camera.

The app makes a new sketch with the same photo. The size of the photo is correct for the height of this plane. You can make as many planes as you want. "Move this plane" changes the distance later, and the size follows. If the distance contains a variable, a change of this variable moves the plane, but the photo keeps its size.

## Straight lines and a level model

In a sketch, move the thumbstick of the second hand left or right. The direction changes between free, horizontal and vertical. The next line stays in this direction. A point that you pull also stays in this direction. Points at the side still give the length.

In a free view, the same thumbstick turns the model by 15 degrees. When you release the model and it is almost level, it becomes level and turns to the nearest step of 15 degrees.

## Snap and constraints

The pointer goes to near points automatically. To stop this, push "Auto snap" on the hand panel.

In a sketch on a solid, the pointer also goes to the edges, corners and hole centers of the solid. If you set a point there, the app copies the edge as a guide line and connects the point to it. The guide line follows the solid. The pointer finds the edges on the sketch plane. If the plane has no edges, it finds all edges of the solids before the sketch. To stop this, use the switch "Solid snap" in "Snap types".

To turn one type of snap on or off, push "Snap types" on the hand panel. The switches are for points, middles, centres, quarter points, intersections, tangents, right angles, parallels, lines, level lines, the grid, the scan and the picture. The switches stay set. You can also say "tangent snap".

To use all geometry of the model, push A for a short time. This shows the lines, corners, middles and centres of all visible solids before the sketch, in violet. The app shows them at a right angle to the sketch plane, also if they are above or below it. A line that is at a right angle to the plane is a point.

1. Point to a violet element. The app shows its length or its diameter.
2. Pull the trigger to select it. It becomes a guide line that follows the solid.
3. Select a tool, for example "Dimension", "Tangent" or "Mirror". You can also start the tool first.
4. Push A again to hide the geometry. The selected elements stay.

While the geometry shows, the drawing tools also snap to it.

1. Hold A to select a snap yourself. The app shows all the possible points.
2. Move the thumbstick left or right to go to the next point.
3. Move the thumbstick up or down to change the type: all, point, tangent, line, scan or grid. While you hold A, you can also use the thumbstick of the second hand for steps 2 and 3.
4. Pull the trigger to set the point.

A snap also makes the correct constraint. Thus the shape stays correct when a size changes.

| Color | Meaning |
|---|---|
| Blue line | The line can move. |
| Green line | The line cannot move. |
| Violet line | The line is from the model and follows it. |
| Red constraint | The constraint is in conflict, or it is not necessary. Select it and delete it. After an error, the red constraints are those that do not agree with the last change. They stay red until the sketch changes. |

- To move a point or a line, pull it with the trigger. To stop the pull and put it back, push B. To change the radius of a circle or an arc, pull its edge.
- To move many elements together, select them. Then pull one of them. The constraints stay correct, so other elements can move too.
- To connect a point, pull it to a different point or line and release the trigger at the snap mark. The app adds the constraint. One undo removes the movement and the constraint.
- To change a dimension, select it. Then select it again.
- A size in parentheses, for example "(12.5)", is a reference. It shows a result and does not control the sketch. If the sketch already sets a size, the app makes a reference when you add the dimension. To change a dimension to a reference, or back, select it and push "Reference" on the hand panel.
- A reference can also have a name. Select it and push "Make variable". Later sketches and features can then use this result, for example the length of an inclined line.
- To use a dimension in other sizes, give it a name. Select the dimension, push "Make variable" on the hand panel, and type the name. A new value for this dimension then changes all sizes that use the name. To remove the name, delete it in the table "Variables". The dimension then keeps its value.
- To add a dimension to one line or circle, select it. Then pull the trigger on an empty area.
- To add a dimension between two points, select them. Then move the pointer above or below them for the horizontal distance, or to the side for the vertical distance. All other positions give the direct distance. The thumbstick left or right also changes this.
- To add a dimension to a circle and a second element, select the two. The thumbstick left or right selects the nearest edge, the centre or the farthest edge. Then pull the trigger.
- An arc can have a radius, a diameter, an angle or a length. A point or a line can have a distance or a diameter to an axis or to a guide line. Use the thumbstick in the same way.
- To change the type later, select the dimension and push the thumbstick left or right. The shape does not change.
- "Complete sketch" on the hand panel adds the constraints and sizes that are missing, with the sizes of now. Pull the trigger to keep them, or push B. Then change the sizes that are not correct. If you add a different size, the app removes one of its own sizes.
- "All sizes" on the hand panel shows a table. Change as many sizes as you want, then push OK. Use "Keep proportions" for the first correct size of a rough sketch.
- "Free pull" on the hand panel lets you pull elements that have a size. At the end, the size has the new value, in steps of 1 mm or less. Hold the grip for steps of 0.1 mm.
- A constraint can use all selected elements, for example five parallel lines. The first one is the master. The hand panel marks a constraint that is already there. Push it again to remove it.
- To select many elements, stop the tool with B. Then pull the trigger on an empty area and move the hand to make a box.
- To select a full chain of lines, pull the trigger two times fast on one of them.

## Values and variables

Each size can be a number or an expression.

| Item | Examples |
|---|---|
| Units | `12`, `12 mm`, `1.2 cm`, `0.5 m`, `1 in`, `30 deg` |
| Calculation | `+`, `-`, `*`, `/`, `^` and `( )` |
| Functions | `sin(30)`, `cos(30)`, `tan(30)`, `sqrt(2)`, `abs(-5)`. Angles are in degrees. |
| Whole numbers | `floor(4.7)` is 4, `ceil(4.2)` is 5, `round(4.6)` is 5. For example, `floor(width / 20)` as the number of copies. |
| Limits | `max(width / 4, 5)` is never less than 5. `min(height, 30)` is never more than 30. |
| Constant | `pi` |
| Variables | `width / 2 + 3 mm` |

- A number without a unit is in millimetres, or in degrees for an angle.
- To work in inches, open the help panel and push "Show sizes in inches". Then a typed or spoken number without a unit is in inches. The grid uses parts of an inch, and the number pad has the keys "in" and "mm". The part file does not change.
- With inches, an expression with a variable stays in millimetres, for example `width + 3`. Write `width + 3 in` to add 3 inches. The pad shows the result in inches.
- A variable can also be an angle or a number of copies. Thus the app does not add a unit to its value. Push the key "in" for a length in inches.
- Put a unit only after a number. `(2 + 3) mm` is not correct.
- You can type a fraction before a unit: `3/8 in` or `1 1/2 in`.
- A name can contain letters, numbers and `_`. It cannot start with a number. `Width` and `width` are different names.

A number pad opens with the present size. The first key replaces it. To calculate with it, start with `+`, `*` or `/`: for 20, the keys `+5` give `20+5`.

To make a variable, push "Variables" on the hand panel, then "New variable". The number pad has buttons for the variables. If there are more than four, push "More" to see the next ones.

You can also make a variable while the number pad is open:

- Type a name that does not exist, for example `wall * 2`. Push "Make "wall"" and type its value. Then the first pad opens again.
- Type a number. Push "Name this value" and type a name. The size then uses the variable.

When you change a variable, all sizes that use it change. If you delete a variable that is in use, the app can put its value in these sizes. The part then does not change.

## Voice

1. Hold the trigger of the second hand.
2. Wait for the text "Speak now". Then speak. A green bar shows the volume.
3. Release the trigger.

The headset asks for permission to use the microphone the first time. If voice does not work, the app shows the reason. Short words can sound the same. Longer words are better, for example "sweep along path", "make a sphere" and "delete selection". The help panel shows more examples.

If the app does not know your words, it looks for the tools with the nearest meaning. The panel "Did you mean...?" shows three tools or less. For example, "round off the edge" gives "Fillet". You can use your own words for all tools.

- To accept, push the tool. You can also say "okay" for the first one.
- To try again, pull the voice trigger and speak. The guess goes away immediately.
- A guess never starts a tool without your answer. If you accept the same words two times, the app learns them.

If the app frequently does not understand you, use the voice training. It also shows you the tools and what they do.

1. Say "voice training", or push "Help", then "Voice", then "Voice training".
2. Select a group of words. "First words" has the usual tools. "Words with problems" has only the tools that the app did not understand. "Select one tool" shows all tools of the open mode.
3. Hold the trigger of the second hand and say the word on the panel.
4. If the app does not understand the word, say it again. When the app hears the same text two times, it learns that this is how you say the word.
5. To stop, push "Stop". You can continue later.

If the app refuses your words and you then start a tool in 15 seconds, for example with the wheel, this tool goes in "Words with problems". It goes away when the app understands or learns the word in the training.

"Learned words" shows what the app learned. Push a word to remove it. "Remove the training" removes all of them. The app keeps only words in the headset, and no sound. It cannot learn numbers, or a word that is almost the same as a different tool. For such a tool, say a longer text.

In a sculpture, a mesh, a scan, the joints or the print plate, you can say only the tools of this mode. If you say a different tool, the app tells you how to close the mode.

| When | Say |
|---|---|
| The number pad is open | A value: "twelve point five", "one and three eighths inches", "an inch and a half", "width divided by two". Then say "okay" or push OK. Say "cancel" to stop. |
| You point to a number in a table, to the arrow of a feature or to a dimension. Or you selected a line, a circle or two elements in a sketch | Only the number: "twenty". The number pad opens and shows it. Say "okay" or push OK. |
| You draw a shape in a sketch, after its first point | The sizes: "ten millimeters forty five degrees" for a line, "forty by twenty" for a box, "radius ten" for a circle. The app completes the shape. Undo removes it. The hand panel tells which sizes you can say. The table below this one has all shapes. This also operates while the number pad of the shape is open. |
| You pull a length | Only the number: "twenty". Then say "okay". The number of sides or copies operates in the same way. |
| The letter pad is open | A name: "wall thickness", or the words of a text |
| No pad is open | A tool from the wheel: "line", "revolve", "round pattern" |
| No pad is open | A tool with a size: "circle twenty", "extrude ten millimeters" |
| No pad is open | A tool with two sizes: "box forty by twenty", "slot thirty by eight", "cylinder radius ten height thirty". In a sketch, then set the first point. If you say the unit one time, as in "box two by three inches", it is for the two sizes. |
| No pad is open, and no sketch is open | The names of the sizes: "hole diameter five depth twelve", "shell thickness two", "fillet radius three", "gear module two teeth twenty height ten" |
| No pad is open, and no sketch is open | The three sizes of a solid box: "box sixty by forty by twenty", or "box width sixty depth forty height twenty". Then set the position. |
| No pad is open | A variable: "set wall thickness to two point four". For a new name, you can use all words: "set antenna to forty". The app shows the name and the value. Say "okay" or push OK to accept them. Say "cancel" to stop. |
| No pad is open | "again" to start the last tool again |
| The pad for the size of a new shape is open | Only the number: "twenty". The shape gets this size immediately. Also all commands. |
| No pad is open | "undo", "redo", "okay", "cancel", "lock view", "unlock view" |

If the app understood an incorrect size, say the correct one:

- After a shape in a sketch or a tool for solids, say the size again, for example "width fifty". The last shape or feature changes. The other sizes stay. This is possible until you make a different change.
- After a line, say "undo". The line goes away, and its first point comes back. Then say the sizes again. To remove this point, push B.

While a tool for solids is in progress, you can say its sizes in one phrase: "diameter five depth twelve" for a hole. Say them before you select the position, at the number pad or during the pull. The app then asks only for the sizes that you did not say.

| Tool | Sizes, in the usual sequence |
|---|---|
| Pad | Length. With its name: "angle five" for inclined sides |
| Pocket | Depth. With its name: the angle of the sides |
| Hole | Diameter or radius, depth |
| Screw post | Height |
| Fillet | Radius, radius at the other end |
| Chamfer | Size, second size. With its name: the angle |
| Shell, Rib | Thickness |
| Box | Width (X), depth (Y), height (Z) |
| Cylinder | Radius, height |
| Cone | Radius, radius at the top, height |
| Bolt | Diameter, length, gap |
| Pipe | Diameter, radius of the corners, thickness |
| Patterns | Count, then the distance or the angle |

Other tools operate in the same way. The hand panel tells the names of the sizes.

The sizes that you can say after the first point of a shape in a sketch:

| Shape | Sizes, in the usual sequence |
|---|---|
| Line | Length, angle |
| Tangent arc, Centre arc | Radius, angle |
| Corner box, Centre box | Width, height |
| Box at an angle, Slot | Length, width, angle |
| Centre circle | Diameter |
| Ellipse | First radius, second radius, angle |
| Curved slot | Radius, angle, width |
| Polygon | Radius with its unit. A number without a unit is the number of sides. |
| Text | Height, angle |
| Copy, Line pattern | Distance, angle |
| Turn | Angle |

- With a name, the sequence is free: "height twenty width forty". You can also say the radius of a circle.
- The angle of a line starts at the horizontal direction. A positive angle turns to the left. For an arc, it is the length of the arc in degrees.
- A size that you do not say comes from the pointer. If you say only the width of a box, the app asks for the height.

Look at each value before you accept it. [The voice document](../app/voice/README.md) has more examples and the test results.

## History

Push "History" on the hand panel. The list shows each feature of the part. It opens at the selected feature, or at the place for new features. Move the thumbstick up or down to move the list. Hold it to move quickly.

- Select the name to change it.
- Select the size to open the table of the feature. The table shows all sizes, and options such as "Through all" or "Two sides". Select a value to change it. The buttons below the table copy only this feature.
- For a sketch, select "Edit" to open it. A sketch at a distance also has a button with the distance. Select it to change the distance.
- "Up" and "Down" change the sequence.
- "Hide" stops the feature. "Show" starts it again.
- "Delete" removes the feature. If other features use it, push "Delete" two times to remove all of them.
- The row "New features go here" is the marker. Push "Up" or "Down" to move it. The model shows only the features above the marker, and a new feature goes there. Push "To the end" to show all features again. In the table of a feature, "Later features" moves the marker to that feature.
- When you point to a row, the model shows this feature in pink.
- If you selected a face or an edge in the model, the row of its feature is blue.
- A red name shows that the feature has an error. Point to the row to read the reason on the hand panel. The table of the feature also shows it.
- In a long list, push "Find" and type a word, for example "lid" or "fillet". The list shows only the features with this word in the name or the type. If features have an error, a red button shows only these. "Show all" shows all rows again.
- If a change causes an error, the app tells you the reason. While nothing is selected, the hand panel also shows it. Its red button opens the table of the first feature with an error. Change the size there, or push X to undo.

## Files

Open the wheel. Select "Data", then "Files".

The list shows a picture and the date of each part. The newest part is first. Select a name to open the part. The title tells you if the current part has changes that are not saved.

| Button | Function |
|---|---|
| More | Renames, copies or deletes the file. It also shows the variables of the part. A scan has no copy function. The app asks before it deletes a file. The older versions of the part are also here. |
| Save | Saves the part as a `.vrcad` file. If the part has a name, the app asks nothing. You can also say "save". |
| Save as | Saves the part with a new name. The pad starts with the next free name, for example "box_2" after "box". You can also say "save as". |
| Import | Shows the files of other programs. Select a file to add it to the part. |
| Export | Makes a file for a different program. You can export all solids, one solid, or one file for each solid. |
| New part | Removes the current part. Undo brings it back, with its name. |

If the part has changes and you open a different part or start a new one, the app asks: "Save", "Do not save" or "Cancel".

If the name is in use by a different part, the app asks before it replaces the file.

The app keeps older files: a part that you delete or replace, and the part from before the first save of each session. Push "Older and deleted files" at the end of the list. Then push "Get back". The app makes a new file and replaces nothing. It keeps the 3 newest versions of each part, and a maximum of 300 MB.

### Make a variant of a part

1. Open the part. Say "save as", and push OK. The variant is now open, and the first file stays the same.
2. Push "Variables" on the hand panel and change the values. Or say "set width to sixty" and "okay".
3. Say "save".

To compare the values, push "More" beside the first file. The table shows the variables of that file and of the open part. Different values have a different color.

To use two variants in one part, insert the saved part two times. See [Insert a saved part](#insert-a-saved-part).

### Export

| Type | Use |
|---|---|
| STEP | Exact solids, for other CAD programs |
| STL | Triangles, for a 3D printer |
| 3MF | Triangles with a unit, for a 3D printer |
| IGES | Exact solids, for old CAD programs |
| BREP | Exact solids, for FreeCAD |
| OBJ | Triangles, for 3D programs |
| PLY | Triangles, for scan programs |
| GLB | Triangles, for viewers and web pages |
| DXF | The lines of one sketch, or the outline and the holes of one flat face, for a laser cutter. Select the sketch or the face first. |

The list shows seven types. Move the thumbstick down to see the others. If a sketch is open, the list shows only DXF. If a flat face is selected, DXF is the first type.

If the part has more than one solid, the table has a button for the solids. Push it to change the type of export:

- "All solids" puts all solids in one file.
- "Selected solid" exports the solid of the selected face or edge. You see this only after you select a face or an edge.
- "One file for each" makes one file for each solid. The name of each file contains the name of the solid.

To export a part again after a change, open the table "Export" and push the first button, for example "3MF again". The app also copies the file to Download. You see this button after the first copy to Download.

At the bottom, the table shows the full size of the part and the number of separate solids. More than one solid is usually an error for a 3D print. The app tells you, and you can continue.

If some solids are hidden, the app asks if the file must contain only the visible solids or all solids.

If a feature has an error, the app names it before it makes the file. Select "Show the feature", "Export without it" or "Cancel".

**Print side:** a solid does not always have the best position for the 3D printer. Select the flat face that goes on the printer. Open the Files panel and push "Export". In the first row, "Selected face at the bottom", push "No" to change it to "Yes". The wheel also has "Combine", then "Print side". STL, 3MF and OBJ files then have this face at the bottom, at Z = 0. The model in the app does not move. If a file contains more than one solid, they are in a line. To remove the print side, open "Combine", then "Solids" on the wheel, and push "Side: off". If a later change removes the face, the button shows "Side lost". Push it, and select a new face.

**Support faces:** a printer cannot print a flat face in the air. Select the print side, then push "Support faces" on the hand panel. The faces that need support are orange. Look at the part from below. The panel shows their total area. To compare, select a different face and push "Print side". The usual limit is 45 degrees between the face and the printer. To change it, push "Support angle". Push "Support faces" again to remove the color.

### Import

The app can read `.step`, `.stp`, `.iges`, `.igs`, `.brep`, `.brp`, `.3mf`, `.stl`, `.obj`, `.ply`, `.dxf` and `.svg` files. It can also put a `.jpg`, `.png` or `.webp` picture on a sketch: see [Draw over a photo](#draw-over-a-photo).

1. Copy the file to the folder of the parts on the headset. The end of this section tells you how.
2. Open the Files panel. Select "Import". Then select the file.
3. Wait until the app tells you that the import is complete. A large file can take some time.
4. STL, OBJ and PLY files have no unit. The app shows the size and asks for the unit: millimetre, inch or metre.

The import is a row in the history. Select the row to change the scale, the direction, the position or the operation (new solid, add or cut). If you know a real size, type it in "Size X, Y, Z", and the app calculates the scale. You can also use the solid with other tools, for example Fillet or Subtract.

If the solid is far from the origin or has an incorrect direction, select the flat face that must be at the bottom. Push "Edit sizes", then "The selected face down". The middle of the solid is then on the Z axis, and this face is on the XY plane. Without a selected flat face, the button is "The lowest point down", and the solid does not turn. "Turn by 90°" turns the import about the X, Y or Z axis.

- A file with triangles must have a closed surface and a maximum of 20,000 triangles. If not, repair it in the app. See below.
- A DXF file adds its lines to the open sketch. If no sketch is open, it makes a new sketch. A message tells you if the app cannot read some curves.
- An SVG file is a logo or a drawing. It also goes into the open sketch or a new sketch, and the app asks how you want to use it. "One shape" is best for a logo: you can then type its width, and you move it as one object. "Separate lines" gives lines, arcs and splines that you can change, but a drawing can have 500 lines or less. The app does not read text and pictures in the file. In the program that made the file, change the text to paths first.
- A PLY file that has only points is a scan. Open it from the first list of the Files panel.
- If the file has an error, the app shows the reason. Select "Remove the import" to delete the row.
- The list also shows your saved parts with their pictures, but not the open part. A saved part comes in as one solid feature, and you can change its sizes. See [Insert a saved part](#insert-a-saved-part).
- If the file changed, select the import in the history and push "Read again". The later features stay. The file must be in the same folder.
- The app saves the part automatically before each import. If a damaged file stops the app, start the app again. Your part comes back without the import.

### Insert a saved part

You can use one saved part many times, for example a screw hole or a bracket, with different sizes each time.

1. To put the part on a solid, select a flat face of the solid first. Hold B and select Solid > More > Insert part. Or say "insert part".
2. Select the saved part in the list. The table of the new feature opens.
3. The table has one row for each variable of the saved part. Push the value and type a different one. You can also type an expression with your own variables, for example `2 * width`.
4. Type the position in the same table. With a selected face, the origin of the saved part is in the middle of the face.

- A changed value has the button "Back". It gives the value of the saved part again.
- The variables of the saved part stay in it. Your variables do not change, also if the names are equal.
- Each insert keeps its own values. The saved file is not necessary after that.
- "Read again" gets the newest version of the saved part. Your changed values stay if their names are still in the part.
- If a value is not possible, the table shows which feature of the saved part has the error.
- To find the sizes of a saved part that has no variables, open that part and give its sizes names first.

### Repair a file with triangles

To repair a file with triangles, for example an STL file with a hole:

1. Import the file. The message "The import did not work" tells you what is wrong.
2. Push "Repair the mesh". Select the unit of the file.
3. The mesh tools open. The open edges are red. Push "Close holes" on the hand panel. The text on the panel tells you if there is a different problem. [Meshes](#meshes) has the other tools.
4. Select "Finish mesh". The mesh is now a solid, and you can export it.

If you selected "Keep it" before, open the row of the import in the history. Its table has the same button. Undo brings the import back. If the file has many triangles, the app uses fewer, a maximum of 6000. Thus small details can be different. The app cannot repair a file with more than 100,000 triangles.

### Move files without a cable

The app keeps its files in its own folder. Other apps cannot see this folder. The folder Download is for all apps.

To send a file:

1. Export the part. Then push "Copy to Download". For a saved part, push "More" in the Files panel, then "Copy to Download".
2. Open the browser of the headset. Go to a page that accepts files, for example your mail or a cloud storage.
3. Select the function of that page to add a file. Then select the folder `Download/OccuCAD` and the file.

To get a file:

1. Download the file with the browser of the headset.
2. In the app, open the Files panel. Push "Import", then "From Download".
3. The headset opens its file selector. Select the file. The app copies it to its own folder. It imports a CAD file immediately. A part or a scan is then in the list of the Files panel.

If the app stays dark after you select the file, push the Meta button. On some headsets, the selector does not give the file to the app. The app then tells you, and you can use the USB cable. No person has tested this function in a headset.

### Get files from a PC or a phone

The headset can be a server for the other devices in your network. The switches are off each time the app starts.

1. In the app, open the Files panel. Push "Import", then "From network", then "This headset".
2. Set "Page for a browser" or "SFTP server" to "On". The first time, the app asks for a new user name and a password of 8 characters or more. There is no usual password.
3. For the page, type the address from the table in the browser of the PC or the phone. Type the user name and the password. Then select the files, or pull them to the page.
4. For SFTP, type the address, the port, the user name and the password in a program such as FileZilla or WinSCP. At the first connection, compare the fingerprint with the table. With SFTP, you can also copy your parts from the headset to the PC.
5. Push "Import" or "Open" beside the new file in the table. Do not take the headset off during a copy.

A new file does not replace a file of the app. It gets a number in its name. The other device cannot delete a file. A switch stays on until you set it to "Off" or close the app.

If you forget the password, push "Password" in the table and type a new one. The app cannot show the old one.

From a command line, you can also use `curl --digest -u <name> -T part.step http://<address>/`.

**CAUTION: The page has no encryption. A person in the same network can read the files during the copy, but not the password. In a network that other persons use, use only SFTP.**

No person has tested this function in a headset.

### Get files from a server

The app can read the folders of a PC, a NAS or a different server.

1. In the app, open the Files panel. Push "Import", then "From network", then "Add a server".
2. Type the address, for example `192.168.1.10`. You can also type a Windows address with a folder, for example `\\192.168.1.10\parts`.
3. Push "Type" until it shows the correct type: "Samba, Windows", "SFTP", "SSH shell", "FTP with TLS" or "FTP". Use "SSH shell" only if the server has no SFTP.
4. Type the user name and the password. Without a user name, the app is a guest. To keep the password for the next time, set "Save the password" to "On". The app encrypts it. If not, the app asks one time after each start.
5. Push "Connect". At the first connection to an SSH or FTPS server, the app shows its fingerprint. Push "Trust this server" if this is your server.
6. Push a folder to open it. Push a file to copy it to the headset. Then push "Import" or "Open" beside it.

The app remembers the address, the type, the user name and the last folder of each server. "Stop" stops the copies. The table shows only the files that the app can read.

**CAUTION: "FTP" has no encryption. A person in the same network can read your password.**

If the message "CAUTION: the server changed" shows, do not push "Trust it" until you know the reason. For example, a new installation of the server changes its fingerprint.

[NETWORK.md](NETWORK.md#limits) gives the limits. No person has tested this function in a headset.

### Automatic save and the USB cable

The app also saves the current part automatically and opens it at the next start. If the app cannot write the file, it shows a message and tries again, also when you do not change the part.

To copy the files to a PC, connect the USB cable. Open the folder `Android/data/io.github.occucad/files/parts` on the headset. You can also use `adb`:

`adb pull /sdcard/Android/data/io.github.occucad/files/parts`

**CAUTION: If you remove the app, the headset also removes your parts. Copy them to a PC first.** An update of the app keeps the parts.

### Get diagnostic data with a Linux PC

If the app is slow, shows an error or stops, get a report. Use the app "OccuCAD diagnostics" on a Linux PC.

1. Connect the headset with the USB cable. Accept the message in the headset.
2. Push "Get report". The app shows the problems that it found and writes a zip file to the folder `OccuCAD-reports`.

The app does not send the report. See the [instructions](../diagnostics/README.md).

## Scans

A scan is a point cloud from a 3D scanner, from photographs or from an aerial survey. The app can open `.ply`, `.pcd`, `.xyz`, `.pts`, `.las` and `.laz` files, and the files from COLMAP and Meshroom. See [Point clouds](POINT_CLOUDS.md) for the full list and the limits.

1. Copy the file to the folder of the parts on the headset. See [Files](#files).
2. Open the Files panel. Select the scan. The app hides the part while the scan is open.
3. Push "Clean" on the hand panel. The app selects bad points and shows them in red. Examine them. In an aerial survey, these points can be trees.
4. Push "Delete points". X brings them back.
5. To select points with your hand, hold the trigger and move the sphere. Move the thumbstick up or down to change its size. Push A to remove points from the selection.
6. To measure a hole or a pin, start "Fit cylinder", point to its surface, and pull the trigger. You can point to a different place immediately. If you select points first, the app uses only these points. "Make variable" gives the diameter to your part.
7. Push "Save scan". The app makes a new file and does not change the original.
8. Push "Close scan". The part comes back.

If you take the headset off before you save, the app writes your changes to a file with `_unsaved` in its name. The app removes this file when you save or close the scan. If the headset stopped the app, open this file from the Files panel.

A lidar file of a survey can have hundreds of millions of points. The app shows a maximum of 5 million points, so small details are not visible. To see all points of one area:

1. Open the file. The app shows a preview and tells you how many points it uses.
2. Push "Open area" on the hand panel.
3. Hold the trigger at one corner of the area. Move to the opposite corner. Release the trigger. In a `.las` or `.laz` file, the height of the box has no effect.
4. Wait until the area is visible. B stops the load, and the preview stays.
5. To use the area in a part, push "Save scan". To go back to the full file, push "Open area" again.

To align the scan with the main planes, do this before you draw:

1. Select points on the bottom surface, and select "Set as bottom" on the wheel in "Scan".
2. Select points on a vertical surface. Select "Set as front". The scan turns, and this surface points to the front.
3. Start "Fit cylinder" and point to a hole or a pin. Pull the trigger. Then push "Set as zero". The axis is now at X = 0 and Y = 0. You can also use the center of a selection.
4. Save the scan. Then the part file keeps the new position.

To draw on a scan:

1. Start "Fit plane", point to a flat area of the scan, and pull the trigger. As an alternative, set the cut plane. If it is almost parallel to a main plane, it becomes parallel.
2. Push "Sketch on plane". The app opens a sketch and shows only the points of the scan near the sketch.

   After "Fit cylinder", "Sketch on plane" makes a sketch at a right angle to the axis, with a circle. After "Fit sphere", it makes a horizontal sketch with a point at the center. "Make solid" makes a solid cylinder or a solid sphere. The app proposes the nearest usual size. You can type a different value or a variable.
3. Draw the lines. The pointer goes to the points of the scan. To snap only to them, hold A and move the thumbstick up or down until you see "Scan point".
4. To use many points together, push "Fit to scan" on the hand panel, and point to a side or a hole. The app shows the line that agrees best with the points. Move the thumbstick left or right for a circle or an arc. Pull the trigger to add the shape. The number pad proposes a round size. You can ignore it.
5. Complete the sketch. The full scan is visible together with the part.
6. To hide the scan, open the history and push "Hide" in the row of the scan. "Edit" opens the scan tools again.

The part file keeps the name of the scan, but not its points. Thus copy the two files together. When you open the part, the app also opens the scan. If you changed the scan, push "Save scan", so that the part uses the new file. "Remove" in the row of the scan removes the scan from the part, and does not delete its file. If you turn the scan or change its size, the sketches do not move with it.

To see where the part and the scan are different:

1. Make the part on the scan, as in the steps above. Then open the scan tools again.
2. Open the wheel. Select "Measure", then "Compare with part". Each point gets a color. Green points are on the part. Yellow and pink points are outside. Blue points are inside.
3. The display shows the usual difference and the largest difference. To see smaller differences, push "Color range" and type a smaller distance.
4. Two marks show the largest difference outside and inside. Push "Largest difference" to move the view to a mark. Push it again for the other mark.
5. To correct the part, push "Close scan". The colors stay, and the part is transparent. Change the part. The app calculates the colors again after each change. The marks come back when the calculation is complete.
6. To hide the scan, open the history and push "Hide" in the row of the scan. To see the normal colors again, push "Edit" in the same row, and select "Compare with part" again.
To make a shape that you can change or print from a scan:

1. Clean the scan. Delete the table and all points that are not part of the object.
2. Push "Make surface" on the hand panel. B stops the calculation.
3. Examine the surface. It is always closed. In the orange areas there were no points, so their shape is not from the scan. The hand panel tells you how large these areas are.
4. If the object stood on a table, push "Flat bottom". For small details, push "Surface detail".
5. Push "Sculpt surface" to change the shape with the clay tools, or "Edit as mesh" to move points, edges and faces. B goes back to the points.

The scan does not change. To use it again, push "Edit" in its row in the history.

If the size of the scan is wrong, use "Change unit". If the file has no true size, use "Set true size": select two points and type their distance.

While a scan is open, the wheel, the spoken words, X and Y are for the scan. [The list of tools](TOOLS.md#tools-for-a-scan) has all scan tools.

## Sculptures

A sculpture is a shape of digital clay. Use it for organic shapes, such as a handle or a figure. It is an object in the part, together with the solids. [The list of tools](TOOLS.md#tools-for-a-sculpture) has all clay tools.

To make a sculpture:

1. Push "Sculpture" on the hand panel, or select it on the wheel in "Solid", then "More".
2. If the part has a solid, select "Ball of clay" or "Copy of" the solid. The solid does not change. While the copy is visible, the solid is hidden.
3. Move the brush to the clay. It is the colored ball at the end of the pointer. Move the thumbstick left or right to change its distance.
4. Hold the trigger and move your hand. A strong pull gives more clay. Push A to remove clay.
5. Move the thumbstick up or down to change the size of the brush. Push it in to type the size. For exact movements, hold the grip.
6. Select a different brush on the hand panel or on the wheel. "Move clay" pulls the clay with your hand. "Mirror clay" makes the two sides equal.
7. Push X for undo and Y for redo. These steps are only for the clay.
8. Select "Finish sculpture". All changes together are one undo step of the part.

Start with large shapes and a large brush. When the shape is correct, select "Finer clay" and make the small details. Fine clay needs more time for each change.

A sculpture can become very large. The app then shows full detail only near you, and simpler shapes far away. The clay itself keeps its detail. If the memory for the clay is full, a message tells you that the smallest detail is now larger.

To make a figure quickly:

1. Make arms and legs with "Line of clay". Hold the trigger at the start, and release it at the end. Start near the end of a line to continue it.
2. Add form with "Build up". It makes layers that follow the surface. Push A to carve.
3. Make planes with "Scrape", and details with "Crease" and "Texture".
4. To change the pose, paint a mask on the part that must stay. Select "Softer mask" for a soft joint. Then select "Pose", hold the trigger and move the free part.

For a vase, a flower or a knob, select "Repeat around an axis" and type the number of places. To bend, twist, taper or stretch all of the clay, open "Sculpture", then "Deform" on the wheel. "Divide clay" makes two sculptures, for example for a print without supports.

To make armor or a cover, paint its area with "Mask" and select "Shell from the mask". The shell is a new sculpture.

To paint a sculpture:

1. Open "Brush", then "Paint" on the wheel, and select "Paint". Select a color.
2. Hold the trigger and move over the surface. Push A to remove paint.
3. To keep an area clean, paint a mask on it first. "Paint all" gives the color to all clay without the mask.
4. To use a color of the clay again, select "Pick a color" and point to it.

New clay also gets the selected color. To stop this, select "Select a color", then "Color of the clay". The colors are in the files 3MF, PLY, OBJ and GLB. An STL file cannot have colors. Possibly the program of your printer does not read the colors of a 3MF file.

To make the clay fit a solid, select "Cut solid from clay" and point to the solid. Type the space around it, for example 0.2 mm.

To protect a finished area:

1. Select "Mask" on the wheel in "Brush". Hold the trigger and paint on the clay. Protected clay is dark. Push A to remove the mask with the brush.
2. Use the other brushes. They do not change the protected area. "Invert mask", "Grow mask" and "Clear mask" change the full mask.

The mask has no effect on "Cut clay", "Add solid to clay" and "Cut solid from clay". The part file keeps the mask.

To use your own shape as a stamp, for example a letter, a screw head or a scale:

1. Make a solid of the shape in the part. For a text, use "Text" in a sketch and then "Pad". The Z axis of the solid becomes the direction out of the clay.
2. In the sculpture, select "Shape of the tip" and then "My shape". Point to the solid.
3. Point to the clay and pull the trigger one time for each stamp. Move the thumbstick up or down for the size. Turn your hand to turn the stamp. Push A to cut the stamp out of the clay.

The stamp follows the surface. To put it at the end of the pointer, in the direction of your hand, open "Shape of the tip" again and push the last row. The app keeps the last five stamps, also for other parts.

To print with less material, make the sculpture hollow:

1. Select "Hollow" on the wheel in "Solids". Type the thickness of the wall, for example 2 mm. The app shows a cut through the clay. Hold the trigger to move the cut.
2. For a resin printer, select "Hole for resin". Type the diameter. Point to the clay and pull the trigger for each opening. Two openings are better than one, because air must go in when the resin goes out.
3. Select "Show the wall" to examine the result. If an empty space has no opening, a text tells you that resin stays inside.

You can continue to shape the clay. The wall keeps its thickness, and the app calculates the empty space again when it is necessary. Select "Hollow" again to fill the clay. "Final part" and the exported files contain the empty space. "Make solid from clay" gives a full solid if the clay has more than 4000 triangles.

To combine sculptures and solids:

1. Open the history. Each sculpture has a row. Push the button after "Edit" to select its function: "Join", "Cut", "Intersect" or "Separate".
2. Push "Show the final part". The app shows the result. Pull the trigger to go back.
3. Export the part as STL, 3MF, OBJ, PLY or GLB. The file has the same result. The edges of the solids stay sharp and exact.

The solids and the sculptures stay separate in the part. Thus you can change a size or the clay at any time, and export again. A sculpture has an effect only on the objects that it touches.

STEP, IGES and BREP files cannot contain clay. If you need such a file, or if you want to use the tools of the part on the shape, select "Make solid from clay". The new solid has flat faces and fewer details.

## Meshes

A mesh is a shape from points, edges and flat faces. You can hold each of them and move it, add new ones and remove them. Use it for shapes that have no simple sizes, or to change an imported object. A mesh is in the history, together with the other features. [The list of tools](TOOLS.md#tools-for-a-mesh) has all mesh tools.

To start:

1. Select "Mesh" on the wheel in "Solid", then "More".
2. Select a simple shape, for example "Box", and type its size. To repair a file, see [Import](#import). To change a solid, select one of its faces first, and then select "Change" the solid "into a mesh". To edit a finished mesh, select "Edit" and its name.

To change the shape:

1. Move the thumbstick left or right to select points, edges or faces.
2. Point to an element and pull the trigger. It becomes orange. Pull the trigger on more elements to add them. Pull it two times quickly to select the full loop of points, edges or faces. Do this again to remove the loop. To select a group, start in an empty area, hold the trigger and move the pointer through the elements. Push B to select nothing.
3. Hold the trigger on an element and move your hand. The element follows. Hold the grip for slow, exact movements. Hold A for full steps.
4. While you hold the trigger, move the thumbstick left or right to permit only X, only Y, only Z, or straight out. Push the thumbstick in to type the distance.
5. For new geometry, select a tool on the wheel. "Extrude" pulls new sides out of a face. "Loop cut" adds an edge around the shape. Move your hand to change the result, and pull the trigger to accept it. "Knife" cuts a face from point to point. "Slide" moves edges or points along the surface.
6. Push X for undo and Y for redo.
7. Select "Finish mesh".

For a round shape, start with a box and select "Smooth surface". The app then calculates a round surface from the points. A small number of points is sufficient. "Sharp edge" keeps an edge sharp. "Soft movement" also moves the points near the selection.

If you know Blender:

| Blender | This app |
|---|---|
| Alt and click | Pull the trigger two times quickly |
| Ctrl and click | Select the two ends, then "Select path" |
| C | "Select with ball" |
| Ctrl R | "Loop cut" |
| K | "Knife" |
| G, two times | "Slide" |
| Alt S | Move the selection, and push the thumbstick until "straight out" shows |
| S, Z, 0 | "Scale elements" for only Z, with 0 % |
| To Circle | "Make circle" |
| Poke Faces | "Point in face" |
| H, Shift H, Alt H | "Hide elements", "Hide others", "Show hidden" |
| Spin, Screw | "Spin" |
| V | "Rip" |
| P | "Separate" |
| Solidify | "Thicken" |
| Shear, To Sphere | "Lean", "Make ball" |
| Checker Deselect | "Select every second" |

A mesh must be closed, or it is not a solid. Open edges are red. "Show open edges" selects them. "Close holes" closes all holes, and "Fill" closes one hole.

After "Finish mesh", all tools of the part operate on the mesh: "Subtract", "Hole", "Fillet" and the exports. If you changed a solid into a mesh, its first features stay in the history. Hide the mesh in the history, and the first solid comes back.

To edit clay as a mesh, select "Make solid from clay" first. Then change this solid into a mesh.

## If something is wrong

| Problem | What to do |
|---|---|
| "Pad" and "Pocket" are not on the hand panel after you select a sketch | The sketch has open ends, or lines cross. If it has a closed shape, push "Select shapes". If not, select "Edit sketch" and connect the ends. |
| A message tells that a sketch has open ends | Select "Edit sketch". A red ring shows each open end. If two ends are almost at the same position, select "Connect ends" on the hand panel. Only the path of a sweep can be open. |
| A tool shows "This sketch has no closed shape" | Lines cross, or the sketch has only points or guide lines. Remove the parts that cross with "Trim". |
| You cannot find the model, or the panels are behind you | Look where you want to work and hold the menu button. To see the full model, open the wheel. Select "Data", then "View", then "Fit view". |
| A tool is dim on the wheel | The tool needs something first. Point to it, and the text below the wheel tells you what. |
| You cannot find a tool | Push "Help", then "Tools". You can also say the name of the tool. |
| A fillet or a chamfer is too large | Open its table. The red text tells the largest size that works. Push "Use" below it. |
| The import of an STL file gives an error | Push "Repair the mesh". See [Import](#import). |
| A mesh has an error in the history | Edit the mesh. The hand panel shows the problem. Usually, "Close holes" or "Outside" corrects it. |
| "Smooth surface" gives a message about too many faces | The solid can have 20 000 triangles. Select a lower level, or use "Fewer faces". |
| The clay is slow | Use a smaller brush, or select "Less fine clay" on the wheel in "Sculpture". |
| A sculpture is not in the file | STEP, IGES and BREP files cannot contain it. For other files, look at its function in the history. A sculpture with "Cut" or "Intersect" must touch a solid. |
| A text tells that resin stays inside | The sculpture is hollow and has no opening. Edit the sculpture and select "Hole for resin". For a printer without resin, an opening is not necessary. |
| The app does not hear you | Give the microphone permission in the headset settings. |
| The picture is not smooth, or the app stops | Push the menu button, then "Show the frame times", and work for one minute. The numbers then go into the log also. Copy `log.txt` from the folder above `parts` and send it to the developer. It contains frame times, calculation times, the names of the commands and errors. It does not contain part names, files or spoken words. The app does not send it. |
| The hand panel shows "The app calculates the solid" | The last feature is slow. Wait, or push "Undo" to stop it. After 2 minutes, the app stops it and shows an error. Use a simpler shape. |
| The headset refuses an update | The new APK has a different key. Copy your parts to a PC. Then remove the app and install it again. |
| The last part does not open at the start | The part stopped the app before, or the file is damaged. A panel tells you the reason. The file is in the Files panel with a name such as `recovered_1`. Try to open it there, or open the last file that you saved. |
