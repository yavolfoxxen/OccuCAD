# Changes

The newest version is first. No version has had a test in a headset.

## Not released

- "Remove faces" on a face of a thread now gives a clear error ("Delete the thread in the history") instead of calculating for more than 90 seconds (#332).
- "Lid" has a third type: "With screws". The box gets posts with holes, and the lid gets the holes for the screws. Select the screw size, and a thread, a heat-set insert or a nut. The head of the screw can go into the lid. The app puts the screws in the corners, and you can set or remove them (#321). An older app cannot open a part with such a lid.
- "Find a ruler" in the table of "Picture" finds the marks of a ruler in a photo, and proposes the scale. You confirm the unit or type a different length (#323).
- "Photo from an angle" corrects the perspective of a photo with a sheet of paper, a bank card or a different rectangle of a known size (#323).
- The app can show the edges in a photo. The lines that you draw snap to them, and "Picture edges" copies them into the sketch as lines, arcs and circles (#323).
- "Add a second plane" puts the same photo on a parallel plane. If the app knows the distance of the camera, the size is correct for the height of this plane (#323).
- "Correct the angle" after "Find a ruler" uses the two rows of marks of a ruler to correct a photo that is not from straight above (#323).
- "Measure a size" shows sizes in a photo. Type or say the real value of a size, and the app corrects the scale and all other sizes (#323).
- "Part in picture" finds the full outline and the round holes of one part in a photo. Set a rough frame around the part, correct the corners, and copy the part into the sketch (#323).
- The app reads the rotation mark in a JPG file, so a photo from a telephone does not lie on its side (#323).
- "Offset", "Mirror" and the patterns of a sketch are quicker for many connected curves. One example needed 56 seconds on a PC, and now it needs one second (#313).
- Voice: you can say only a number. Point to a number in a table, to the arrow of a feature or to a dimension, and say "twenty". For a selected line or circle, the number makes its dimension. It also operates during a pull, and after the first point of a shape. The number pad shows the number. Then say "okay" or "cancel" (#334).
- Voice: for the size of a new shape, "twenty" is sufficient. "Size twenty" also operates.

## 0.11.0 (2027-01-01)

- You can use the app while you lie down, and in a small space. Look where you want to work, for example at the ceiling, and hold the menu button. The model and the panels go there, and this direction is then the front. You can also say "in front of me". The app does the same at the start, and after a reset of the view with the Meta button (#326).
- "Mask" protects an area of a sculpture, and the brushes do not change it. Protected clay is dark. "Invert mask", "Grow mask" and "Clear mask" change the full mask. "Add solid to clay" can protect the area of the solid (#308).
- "Shape of the tip" shows a list and has your own stamps: a letter, a screw head or a different solid of the part. A stamp adds or removes clay, and the app keeps the last five (#308).
- "Pins" adds pins and holes to a divided solid, so that the two pieces fit together: round, square or a dovetail, with a gap (#301). An older app cannot open a part with pins.
- "Insert part" adds a saved part with its own sizes. The table shows each variable of that part, and you can type a value or an expression with your own variables. You can insert the same part many times with different sizes. An older app cannot open a part that contains an inserted part (#302).
- Correction: after quick changes of a size, a solid could show small gaps at an edge.
- "Print plate" shows all visible solids and sculptures on the plate of your 3D printer. Select the size of the printer one time. "Arrange" puts the solids on the plate without overlaps, and you can also pull and turn them, or print more copies of one. A solid that does not fit is red, and a text tells the size. STL, 3MF and OBJ files use these places. The model does not move (#300).
- "Joint" lets you move the solids of a mechanism. Make a hinge, a slide, or the two together, and pull the solid. Red shows where it goes into a different solid. You can set limits, type an exact angle or distance, and connect two gears so that they turn together. The part and the exports keep the normal positions (#306).
- "Lid" makes a lid that fits on a box, with an edge that goes into the opening, and optionally with a snap. On a closed solid, it cuts the lid from the solid and makes the two parts hollow. The lid changes with the box (#303). An older app cannot open a part with a lid.
- "Find thin walls" shows the walls of solids, meshes and sculptures that are too thin for a 3D printer (#299). The start value is 0.8 mm. Push a row of the list to go to the thinnest place.
- "Hollow" makes an empty space in a sculpture, with the wall that you type. "Hole for resin" makes openings, and "Show the wall" shows a cut through the clay. You can continue to shape the clay, and the wall keeps its thickness. Exported files contain the empty space. An older app cannot open such a part (#307).
- "Shell" on a solid with a cone could calculate for some minutes. Now it needs less than one second on a PC, and "Undo" stops it (#294).
- New tool: "Pipe" makes a pipe, a cable or a bent wire through points in space. A sketch is not necessary. The corners are round or sharp, or the pipe is one smooth curve. A point on a corner or at the centre of a round edge follows the solid. "Change points" moves, adds and removes points later (#305). An older app cannot open a part with a pipe.
- New tool: "Fill with pattern" fills a flat face with a honeycomb, round holes, slots or diamonds. It keeps the border and the holes of the face free. You see the shapes and their number before the calculation. A negative depth makes raised shapes, for example for a grip (#304). An older app cannot open a part with this pattern.
- Cuts with flat faces are quicker, for example "Pocket". The app calculated each of them two times (#304).
- "Sweep" and "Path pattern" can use a pipe as their path (#305).
- Correction: a path pattern on a closed path could move its copies a little after you opened the part again (#314).
- "Subtract" can leave a gap around the second solid, for parts that go into each other. The space can be open to one side, and the second solid can stay. An older app cannot open a part that uses a gap (#297).
- New tool: "Bolt and nut" makes a bolt and the nut that fits, with the usual sizes and a gap for a 3D print. The head has six sides or is round. "Thread" can also have a gap (#298).
- Correction: rarely, "Thread" did nothing and gave no error.
- Correction: after a cut through all of the clay, the app did not know that the sculpture was empty. A mask without clay also goes now.
- Correction: a new joint removed the joints of solids that were hidden in the history or after the marker.
- Correction: if you opened a sculpture that the app cannot read, before the app knew this, "Finish sculpture" deleted it. The sculpture now stays in the part.
- Correction: for users who draw with the left hand, the app lost the other settings at the second start, for example the size of the print plate and the completed lessons.
