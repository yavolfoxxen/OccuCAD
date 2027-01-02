# Changes

The newest version is first. Yavi tests the versions from 0.13.0 in a headset. Versions to 0.12.0 showed no controllers.

## 0.31.0 (2027-01-02)

- "Pad" and "Pocket" can stop at a round face, or at the next face (#616). Hold A and point to the face, or say "up to next". No person tested this in a headset.
- "Pad" and "Pocket" can start at a distance from the sketch, or at a face. Use the rows "Start, from the sketch" and "Start at a face" in the table (#616).
- New in "Change" > "Guides": "Middle line", "Line across curve" and "Equal points", which puts points at equal distances along a curve. "Guide line" is now also in this group. A long pull of a point can succeed in small steps if one step has no solution (#603). No person tested this in a headset.
- "Parallel", "Equal", "Horizontal" and "Vertical" accept many elements, and "Symmetric" accepts lines, circles and arcs. New: "Same line", "Same centre" and "Equal distances". The hand panel marks a constraint that is already there, and a push removes it (#602). No person tested this in a headset.
- "Tangent circle", "Tangent arc" and "Tangent line" draw a curve that touches two or three curves (#600). They are in "Circle", "More circles", together with the circle through three points. No person tested this in a headset.
- "Free pull" moves elements that have a size, and the size gets the new value (#601). The automatic sizes of "Complete sketch" always do this. No person tested this in a headset.
- "All sizes" shows the sizes of a sketch in one table, and changes many of them in one step (#597). No person tested this in a headset.
- New tool "Screw connection" (#615): screws two or more solids together. One step makes the holes in all solids and finds the length of the screw. The end is a thread, a heat-set insert or a nut. The table can show the screws. Say "screw together". No person tested this in a headset.
- "Keep" in "Measure" keeps a measurement in the part. Its line and value change with the part. The table "Measurements" has the names, the types of value, "Hide" and "Delete". A size can use the name (#633). No person tested this in a headset.
- "Measure" also shows the longest distance, measures to round faces, and sets points on sculptures (#633). No person tested this in a headset.
- "Views" in "View", "Examine" keeps views with a name: the direction, the hidden solids, the cut and the solids of "Apart" (#635). No person tested this in a headset.

## 0.30.0 (2027-01-02)

- "Model geometry" in a sketch also shows construction planes, axes and points. Select them, or snap to them. The guide line follows the object. No person tested this in a headset.
- "Complete sketch" adds the constraints and sizes that are missing (#596). No person tested this in a headset.
- "Dimension" accepts a circle with a line, a point or a second circle. Thumbstick left or right: nearest edge, centre or farthest edge (#598). No person tested this in a headset.
- "Dimension" of an arc: radius, diameter, angle or length (#598).
- "Dimension" from a guide line or an axis: distance or diameter, for shapes that turn (#599).
- Select a dimension and push the thumbstick left or right to change its type.
- Sculptures have many new tools. No person tested them in a headset:
  - Brushes: "Build up", "Scrape", "Nudge" and "Texture" with five patterns. Push A with "Smooth clay" to sharpen details (#647 to #650).
  - "Line of clay", "Steady stroke", and "Repeat around an axis" with 2 to 16 places (#651, #652).
  - "Pose" moves all clay without the mask. "Bend clay", "Twist all", "Taper clay" and "Stretch clay" change all of the clay (#653, #654).
  - "Divide clay" and "Shell from the mask" make a new sculpture (#655, #656).
  - More shapes for the tip, and a smaller or softer mask (#657, #658).
- You can paint sculptures (#663). No person tested this in a headset:
  - The tools are "Paint", "Select a color", "Pick a color", "Soften colors" and "Paint all". New clay gets the selected color.
  - The colors stay on the surface when you change the clay, and Undo includes them.
  - 3MF, PLY, OBJ and GLB files have the colors. Older versions cannot open a part with paint (file version 19).
- "Fillet" with two radii: the radius changes smoothly from one end of the edge to the other end (#617). Push the purple key "Type", or say "fillet two by five". No person tested this in a headset.
- "Line pattern" with a second direction for rows and columns (#614). Say "rows and columns", or use the table of the pattern. The table also has copies on two sides, and the full length as the size.
- "Leave out copies" removes single copies of a line, round or path pattern, or brings them back. Point to a copy and pull the trigger. No person tested this in a headset.
- "Did you mean...?" knows the tools of the mode "Apart" (#580). You can use more words of your own for the snap types, the section view and the surface check. No person tested this in a headset.

## 0.29.0 (2027-01-02)

- "Model geometry" shows the lines, corners, middles and centres of the model in a sketch, in violet. Push A for a short time to show or hide them. Select them for a constraint, a size or a mirror. They follow the solid. No person tested this in a headset (#641).
- "Snap types" on the hand panel has a switch for each type of snap, for example tangent, middle or grid. The switches stay set. "Solid snap" is now in this table (#641).
- Correction: the spoken words "snap" and "solid snap" did nothing (#641).
- Correction: a draft beside the tip of a cone, and a fillet at a corner without a common edge, do not stop the app (#595).
- "Measure" in "View": set two ends to see the distance, also along X, Y and Z. An end can be a corner, the middle of an edge, a centre, a point of a surface, an edge or a face. Three points give an angle (#633). No person tested this in a headset.
- If you select three or more edges or faces, the hand panel shows their full length or area (#633). No person tested this in a headset.
- "Construction plane", "Construction axis" and "Construction point" make objects to build on. Select elements, and the app finds the type: at a distance, at an angle, between two faces or axes, tangent, through points, and more. Use them for sketches, mirrors, patterns, turned shapes, pipes and the end of a pad. "Construction solid" makes a solid only a help. The files for a printer do not have these objects. No person tested this in a headset.
- "Sketch on shape" is now in the group "Construction" of "Planes".
- More mesh tools: a round "Bevel" (thumbstick up), "Spin", "Thicken", "Wire frame", "Fill with grid", "Rip", "Separate", "Bend", "Twist", "Taper", "Lean", "Make ball", "Select similar", "Select every second", "Hide elements", "Hide others" and "Show hidden". No person tested this in a headset.
- "Find" in the history shows only the features with a word in the name or the type, or only those with an error (#634). No person tested this in a headset.
- Joints: "Play" moves a joint between its limits. "Stop at contact" stops a solid where it touches a different one, and tells the values of the contacts (#636). No person tested this in a headset.
- "Examine surface" in "View", "Examine" shows stripes, the curvature or the angle to a direction on solids, meshes and sculptures (#638). No person tested this in a headset.
- "Section view" can also cut a corner with two or three planes, or show only the inside of a box. Move the thumbstick left or right while you move the cut. "Do not cut" shows selected solids complete, for example screws. "Look at cut" turns the model to you (#637). No person tested this in a headset.
- "Apart" in "View", "Examine" moves all solids apart, so that you see how they go together. The app finds the directions from the joints, the pins and the contacts. You can pull a solid to change its direction. The part does not change (#635). No person tested this in a headset.
- "Strength" (Data > View > Examine): calculates the stress and the movement of a solid. Select the faces that cannot move and the faces with a force, then push "Start". Colors show the stress, and the table tells how many times this force the part can hold. The calculation can be slow, so it starts only with the button, and you can stop it. The result is an estimate. No person tested this in a headset.

## 0.28.0 (2027-01-02)

- "This headset" in the table "From network": the headset can be a server with a page for a browser and with SFTP. The switches are off until you set your own user name and password, which replace the code of 6 digits. With SFTP, you can also copy parts to the PC. No person tested this in a headset.
- Saved servers: the switch "Save the password" keeps the password with encryption. If not, the app asks one time after each start.
- Mesh tools, similar to Blender: "Slide" (points and edges), "Knife", "Make circle", "Point in face", "Make triangles", "Select path", "Select flat area", "Select border", "Select corner edges" and "Select with ball". No person tested this in a headset.
- In a mesh, pull the trigger two times quickly to select a loop of points, edges or faces. No person tested this in a headset.
- The spoken word "knife" in a mesh now starts "Knife". Say "slice" or "cut with plane" for the plane.
- "Add a server" in the table "From network" gets files from a server with SFTP, an SSH shell, FTP, FTP with TLS, Samba or Windows (#188). No person tested this in a headset.
- Correction: after a change of a size, a hole on the top could move to a lower step without an error. This occurred if the step got the old height of the top.
- Correction: after a change of a size, a fillet could move to the other end of a round pad without an error.
- Correction: after you hid and showed a groove before "Shell", a pattern could move to the other half of a round face.
- Correction: a pattern of rings that overlap in one plane gives the correct solid. If a join or a cut gives an impossible volume, the app shows an error and keeps the solid (#592).

## 0.27.0 (2027-01-02)

- "Did you mean...?" understands many more words of your own, for example "something to cover the box" for "Lid". A small word model (3 MB) compares the meaning in the headset, without internet. This also operates for the clay, meshes, scans, joints and the print plate. No person tested this in a headset (#580).
- Correction: "Shell" operates on a ball with flat sides, also if the sides are not horizontal (#575).
- Correction: a feature, also one that does not work, cannot damage the solids of the earlier steps. Before, a later change could then give an incorrect solid, and Undo did not correct it (#582).
- Correction: if all sizes changed together, a fillet or a sketch could move to a different flat face with the old height.
- Correction: after you hid and showed a groove, "Fill with pattern" could move to the other half of the round face.
- "From network" in the table "Import" gets files from the browser of a PC or a phone in the same network (#188). The app now has the Android permission for network connections. It opens a connection only after your command. No person tested this in a headset.
- "OccuCAD diagnostics" 1.16.0: the report shows the time of slow clay commands (#510).

## 0.26.0 (2027-01-02)

This version also has the changes of 0.25.0, which was not given to a user.

- "Save" of a part with a sculpture or a picture does not stop the picture of the headset (#571). No person tested this in a headset.
- The first solid and the first save do not stop the picture, because the app prepares them at the start (#571). No person tested this in a headset.
- The texts at X and Y tell which step Undo or Redo changes. If there is no step for Y, the app tells that X is Undo (#571). No person tested this in a headset.
- "Did you mean...?": if the app does not know your words, it shows the tools with the nearest meaning. Push a tool, or say "okay". Pull the voice trigger to try again. No person tested this in a headset.
- Voice training: say the words that the app shows, and the app learns how it hears your voice. The panel also tells what each tool does. You can train again only the words with problems, or one tool. Say "voice training", or push "Help", then "Voice". The app keeps only words, and no sound. No person tested this in a headset.
- Voice in a sculpture: "delete sculpture", "new sculpture", "remove clay", "larger brush" and other new words. If you say a tool of the part, the app tells you to close the sculpture first. Before, it told only that the words are not clear. No person tested this in a headset.
- Very large sculptures: if a stroke fills the memory for the clay, the app makes the clay less fine immediately, and not after the stroke. The stroke then continues, and a text shows the progress. This is also two times faster (#510). No person tested this in a headset.
- A long stroke needs less memory.
- A new sculpture starts above the other visible sculptures, and not inside them.
- "OccuCAD diagnostics" 1.15.0: the report shows how often the user wanted to undo or redo without a step (#571).
- Correction: a ball with its centre on the side of a cylinder cuts and joins correctly, for example for a finger grip in a knob. Two balls with a small intersection also join correctly (#568).
- Correction: if a thread divided a round face, a sketch or a "Wrap" on it was lost after a change of all sizes.

## 0.25.0 (2027-01-02)

- Correction: if a hole only touched the bottom of a groove or a pocket, its surface was not visible. An STL or 3MF file could then have an opening. The next step could need 45 s on a PC.
- Correction: a fillet does not stop the app when its edges do not make a closed border (#563).
- Correction: a ring that is mirrored or patterned on itself stays visible (#564).
- Correction: a scale with a different factor for each axis gives a correct solid (#565).

## 0.24.0 (2027-01-02)

- Correction: in a sketch, "Same point" on the ends of the two axes of an ellipse made the ellipse almost zero. Now the app refuses it.
- Correction: a chamfer or a fillet at the end of a screw thread does not stop the app (#560).
- Correction: "Delete" for loose pins does not remove their holes from the other solids (#557).
- Correction: a chamfer did not work at the edges of a round pad that becomes wider. The app showed "Chamfer did not work".
- Correction: the selected top edge of a round pad was sometimes lost when many heights changed together. The app showed "An edge was not found".
- Print plate: "Next side down" puts a different flat side of the selected solid on the plate (#555). No person tested this in a headset.
- "Bolt and nut": if you change the thread of the bolt, one button in its table changes the nut (#554). No person tested this in a headset.
- "Examine fit": buttons below the selected pair make space in one of the two solids (#552). No person tested this in a headset.
- A screw thread on a cylinder with a texture or with large cuts is quicker: 2 s, before 18 s for one test part (#551).
- "Insert part" puts the saved part on the selected flat face (#550). No person tested this in a headset.

## 0.23.0 (2027-01-02)

- "Joint" uses the selected hole, edge or face. With two solids, it does not ask for the second one. A new limit starts at the position of the solid (#548). No person tested this in a headset.
- "Scale" with a different factor for each axis gives a correct solid for a part with screw posts (#543). Before, the solid often had an edge with an incorrect tolerance.
- "Measure" is quick for a solid with a screw thread. Before, it could need more than a minute (#546).
- "Section view" puts the plane through the axis of a selected hole, or of two holes (#541). No person tested this in a headset.
- "Move solid" and "Copy solid": with a selected solid, push A to open the table. A second movement of the same solid changes the same feature (#539). No person tested this in a headset.
- Buttons for a turn of 90 degrees in the table of a moved solid, a copy or an import (#540). No person tested this in a headset.
- A size change of a part with many curved faces is quicker. For a gear with slanted teeth and a hole, it needs about a third of the time.
- Lid with clips: if a hole or a rib is at the usual place of a clip, the clips move along the wall or become shorter. Before, this gave an error. Nobody printed it.
- Correction: if you hid a feature that divides a face, and then showed it, a thread could move to a different part of the face. The app showed no error.
- Correction: a round pattern could lose its axis ("The face of the axis is lost") after other features divided the round face.
- "3MF again" in the table "Export" makes the last export again and copies it to Download (#536). No person tested this in a headset.
- The table "Solids" can delete a solid. The other solids do not change (#534). A part with the row "Delete solid" in its history needs this version or a newer one. No person tested this in a headset.
- "Join", "Subtract" and "Keep common" use the selected solids, and the hand panel offers them (#532). No person tested this in a headset.
- The table of a mirror, a split or a pattern can select a new plane or axis in the model (#533). No person tested this in a headset.

## 0.22.0 (2027-01-02)

- Files panel: you can get an older version of a part back, and also a part that you deleted or replaced (#530).
- "Add a worm" in the table of a gear makes a screw that turns the gear. "Turn together" also operates for bevel gears, worms and racks. "Turn them" in the table of a second gear makes the joints for you. No person tested this in a headset or printed it.
- Hold X or Y to do many Undo or Redo steps (#527). No person tested this in a headset.
- Number pad: if the first key is `+`, `*` or `/`, the calculation starts with the present size (#526). No person tested this in a headset.
- Bevel gears: type the teeth of the second gear in the table, and then select "Add the second gear". No person tested this in a headset or printed it.
- "Add a rack" in the table of a gear makes a straight bar with teeth that fit the gear. No person tested this in a headset or printed it.
- A gear can have slanted teeth or herringbone teeth ("Slant of the teeth" in its table). A second gear gets the correct slant. No person tested this in a headset or printed it.
- If a solid is hidden, an export asks if the file must contain only the visible solids or all solids (#523).
- New functions for sizes and variables: `floor`, `ceil`, `round`, `min` and `max`. For example, `floor(width / 20)` as the number of copies (#522). Such a part needs this version or a newer one.
- Correction: "Delete" on a selected sketch that a feature uses. A second push now deletes the two, the same as in the history (#519).
- "Centre on face" on the hand panel, for a text or a drawing in a sketch: it moves to the middle of the face in one step (#518). No person tested this in a headset.
- "Clone" in the table of a gear makes a second gear that turns with it. The gear is on a circle around the first gear. Pull its arrow or type the angle: the teeth fit at each angle. "Add a gear" operates in the same way, for a different number of teeth. No person tested this in a headset.
- After a change of an early size, a joint could turn around an incorrect edge, and the print side could be an incorrect face. The app showed no error.
- If an earlier cut removes an edge that a fillet uses, the fillet shows an error. Before, it could use a different edge.
- "OccuCAD diagnostics" 1.14.0: for a refused spoken command, the report shows the difference to the nearest phrase. For a stop of the picture, it shows what was open (#511).

## 0.21.0 (2027-01-02)

- The table of a scale or an import shows the size of the solid. Type one real size, and the app calculates the factor (#516). No person tested this in a headset.
- One selected face also shows the full size of its solid along X, Y and Z (#514). No person tested this in a headset.
- Very large sculptures: the app shows full detail only for the areas near you, and needs much less memory. Clay with 25 million triangles now uses 0.8 GB on a PC (#454). No person tested this in a headset.
- Correction: the app can save a sculpture of each size that you can make (#510). A part with a very large sculpture needs this version or a newer one. If the memory for the clay is full (approximately 40 million triangles), its smallest detail becomes two times larger.
- Correction: "Less fine clay" gave an error if the sculpture was very large. It is now also faster.
- Correction: when the picture was slow, for example with a large sculpture, the app lost parts of the spoken words and refused the command. No person tested this in a headset.
- Voice: the app understands "delete" better. It also accepts words that sound almost the same, such as "delight", for this and the other one-word commands. You can also say "erase", "delete this", or "remove" in a sketch (#388). No person tested this in a headset.
- "Same edges" on the hand panel, for "Fillet" and "Chamfer": one edge selects all edges with the same length and direction, for example the four vertical edges of a box (#506). No person tested this in a headset.
- A measurement between two holes, or between a hole and an edge or a face, gives the distance from the centre (#504). No person tested this in a headset.
- "OccuCAD diagnostics" 1.12.0: the list of problems is only for the newest version in the log. The movement of the pointer has one table row for each version.
- The app prepares the controller materials, the button texts and the panels at the start. Thus the picture does not stop at their first use (#511). No person tested this in a headset.
- The log tells when the picture stopped for more than 0.25 s, and what was open (#511).
- If a new constraint does not agree with the sketch, the constraints that are the cause become red (#502). No person tested this in a headset.
- "Delete" of a variable that is in use can put its value in all sizes that use it (#500). No person tested this in a headset.
- A sketch that copies all edges of a face follows the face. If an earlier corner gets a fillet or loses it, the sketch gets the new lines. Before, the sketch had an error. Such a part needs this version or a newer one.
- "Fill with pattern" through a thread can give a solid without a volume. The app now shows an error.

## 0.20.0 (2027-01-01)

- The table of a mirror, a round pattern or a line pattern changes its plane, axis or direction (#498). No person tested this in a headset.
- A mirror or a pattern can copy a different pattern. Two line patterns make rows and columns (#497). No person tested this in a headset.
- "Model edges": pull the trigger on a face to copy all its edges. The lines are then selected for "Offset" (#495). No person tested this in a headset.
- The history opens at the last feature, or at the selected one. Hold the thumbstick to move quickly in a long list (#493). No person tested this in a headset.
- A plate with many holes calculates quicker. With 400 holes and three chamfers, it needs 2.6 seconds on a PC. Before, it needed 4.7 seconds.
- After a change of an early size or feature, the later features find their faces and edges much more reliably. In a test with random parts, approximately 1 of 20 changes had a fault. Now 2,000 changes had no fault.
- If a fillet or a chamfer is too large, the error tells the largest size that works. One push in the table of the feature uses it (#491). No person tested this in a headset.
- The automatic save comes after 30 seconds at the latest, also if the part changes without a pause (#490).
- Sculptures: the app also saves the clay each 2 minutes if you work without a pause (#488). No person tested this in a headset.

## 0.19.0 (2027-01-01)

- After a stop of the app, the restored part cannot have the name of a different part. Before, "Save" could then replace that part (#486).
- The table of an import puts the solid on the origin, with the selected flat face at the bottom (#485). No person tested this in a headset.
- The text of "Remove faces" tells that one face of a hole or a letter is sufficient (#484).
- "Pins" is much quicker on a solid with a thread. One example needed 28 seconds on a PC, and now it needs one second.
- "Shell" and "Lid" on a closed solid give their error immediately for a solid with more than 1,500 round faces. Before, they calculated for two minutes first (#405).
- Voice: while a tool for solids is in progress, you can say its sizes in one phrase, for example "diameter five depth twelve" for a hole. Say them before you select the position, at the number pad or during the pull. The app asks only for the sizes that you did not say (#461). No person tested this in a headset.
- Voice: more tools accept the names of their sizes, for example "hole diameter five depth twelve" or "shell thickness two" (#461). No person tested this in a headset.
- Voice: the app needs less time for the first answer after you open a sketch or change a variable.
- Corrections for spoken sizes: the number pad of a shape accepts all sizes of the shape (#464). A spoken depth does not open a pad behind the table of the screws (#465). A sketch with open ends keeps the spoken sizes (#466).
- The help and the first two lessons tell that you can say the sizes. The app shows these texts only if voice operates (#467).
- Voice: change a finished feature with one phrase. Select its face, or open its table, and say for example "diameter six depth ten" (#468). No person tested this in a headset.
- The table of a feature shows the dimensions of its sketch. You can change them there, and the sketch does not open. The model shows the line of the dimension that you point to (#469). No person tested this in a headset.
- Voice: if the app understood an incorrect size, say the size again. It changes the last shape or the last feature. After a line, say "undo" first: the first point then comes back (#471). No person tested this in a headset.
- If a change causes an error in a feature, the app shows the name, the reason and the advice. The red button on the hand panel opens the table of this feature (#472). No person tested this in a headset.
- Correction: the hand panel now shows which sizes you can say for a selected feature.
- A message stays longer if its text is long.
- "Save as" starts with the next free name, for example "box_2". Before, it started with the name of the open part, and OK replaced this file (#475). No person tested this in a headset.
- "More" in the Files panel shows the variables of the saved part beside those of the open part (#476). No person tested this in a headset.
- "Print side" accepts one flat face of each solid, in one step. The hand panel shows it first when you select the faces for the printer (#478). No person tested this in a headset.
- The table "Export" tells you if the solid is larger than your printer (#479). No person tested this in a headset.
- The user guide has the steps to print a part.
- The table of a screw hole makes the hole for the thread in the solid below, at the same positions (#482). No person tested this in a headset.
- The real sizes that you give in a photo become dimensions when you copy the outline or an edge (#480). No person tested this in a headset.
- "Part in picture" asks before it makes a copy from a photo without a scale (#481). No person tested this in a headset.

## 0.18.0 (2027-01-01)

- Voice: while you draw a shape, hold the trigger of the second hand and say its sizes. Say "ten millimeters forty five degrees" after the first point of a line, or "forty by twenty" for a box. You can also say "line ten millimeters forty five degrees" before the first point (#457). No person tested this in a headset. The app completes the shape and adds the dimensions. This operates for 14 tools, and the hand panel tells which sizes you can say.
- The arc of an angle dimension with the X or Y axis shows the same angle as its text. Before, it showed the other side for some lines.
- Voice: you can say the three sizes of a solid box, for example "box sixty by forty by twenty". The app then asks only for the position. "Box width sixty height twenty" now uses the height for Z, and the app asks for the depth (#446). No person tested this in a headset.
- New tool "Screw post": posts for a circuit board or a cover, with the correct hole for a screw, a heat-set insert or a nut. Make one post, a post at each corner of a face, or posts on a circle. One dimension moves all of them (#440). An older app cannot open a part with this tool.
- The trigger uses the position of the pointer from the start of the pull, in all modes. Before, the movement of your finger could move a point by some millimetres (#398).
- Correction: with large clay, the picture had only 4 to 11 frames per second. The headset now gets fewer triangles for areas that are small or far away. If the picture is still slow, the app decreases this number and tells you. The clay and the files keep all details (#454).
- The log has the number of triangles of the clay.
- "OccuCAD diagnostics" 1.11.0: the report shows the number of triangles of the clay (#454) and the periods with a slow picture. It does not show them as one long stop, and it gives no problem if Android removes the app in the background.

## 0.17.0 (2027-01-01)

- The app shows models of the Quest 2 controllers, and their buttons move. Put a finger on a button, but do not push it: the button gets a different color, and a text tells what it does now (#449).
- New tool "Same hole": each pull of the trigger on a flat face makes a hole with the sizes of the last hole, until you push B. Four holes for the same screw needed 20 steps, and now they need 9 (#442).
- After you set the scale of a photo, the table "Picture" opens again, and the next step is green (#443).
- The outline of a part from a photo gets constraints: straight lines and equal holes. One dimension then sets a size, and the shape stays straight (#444).
- After "Shell", the hand panel shows "Lid", and the tool finds the face around the opening. Before, it did not show "Lid" for this face (#445).
- Correction: a part that did not open at the start could delete an earlier part that the app kept for the same reason. Now the app keeps each file and copies earlier files to the Files panel at the next start.
- Correction: while you pulled a size, the texts at the controller did not change. The log got an error in each frame.
- The modes "Joint" and "Print plate" have their own texts at the controller. Before, they showed the texts of the part.
- "OccuCAD diagnostics" 1.9.0: the report shows which buttons the headset sees, and how far the pointer moves during a pull of the trigger (#398).

## 0.16.0 (2027-01-01)

- Correction: if the automatic save could not write the file, the app did not try again until the part changed. Now the app tries again automatically.
- Correction: when a variable got a new name, the app changed numeric values of features into text and rounded them. Now the numeric values stay the same.
- A pull in a sketch with hundreds of connected curves is much quicker. One step needed 11 seconds on a PC in a random sketch, and now 0.3 seconds. One step has a time limit, and the sketch then follows your hand in more steps (#433).
- "Lid" has a fourth type: "With clips". The lid gets arms with hooks, and the box gets openings for them, so the box closes without screws. The app puts the clips at two opposite walls, and you can move them. The table shows how much an arm stretches (#429). An older app cannot open a part with clips.
- Correction: a table hid the help, but the help had the pointer. Now the help shows in front, and a new table closes it (#436).
- Correction: with an open number pad, a longer push of B did nothing. Now it also cancels the number pad (#437).
- "Hole" tells if a face has no corners for "A hole at each corner" (#438).
- "Pipe": B during a pull of a point puts the point back. The thumbstick does not change the pipe while you use a panel (#439).

## 0.15.0 (2027-01-01)

- For "Remove faces", one face of a hole, a pocket, a letter or a shape of a pattern is sufficient. The full shape goes if the app cannot close the solid without only this face. Before, this was an error. It is immediate if you select all faces of the shape (#405).
- "Fill with pattern" is quicker for openings in a round wall: approximately 1.5 times, and up to 4 times on the inner face of a tube (#419).
- "Shell" gives its error immediately for a solid with very many curved faces. Before, it could calculate for 40 seconds first (#419).
- "Hole" on a flat face: move the thumbstick left or right for a hole at each corner, or for holes on a circle. One dimension moves all of them (#427).
- "Pad", "Pocket", "Revolve" and "Hole" operate directly in a sketch with a closed shape. They close the sketch. The hand panel shows them after the shape, and you can also say "extrude ten" (#423).
- The first lesson makes the hole directly on the plate, without a second sketch (#422).
- "Skip" in a lesson: the app does the step for you. A complete lesson does not go back to an earlier step (#421).
- The lesson tells you if your thumb hides the hand panel (#420).
- Correction: "Lid" on some grid boxes stopped the app. Now the lid shows an error, and the grid box does not change.
- The log writes how far the pointer moves on the sketch plane when the user pulls the trigger from 10 % to 60 % (#398).

## 0.14.0 (2027-01-01)

- "Shell" operates after "Fill with pattern" or "Wrap" on a round face, for example for a cup with a grip. The hollow space does not follow the pattern. Before, it almost always gave an error (#408).
- "Boolean" with a clearance is much quicker if the second solid has many curved faces. One example needed 12 seconds on a PC, and now it needs one second. The space around such a solid can have flat triangles (#405).
- The first voice command after a change of a variable, or after you open or close a sketch, gives its answer faster (#389).
- Large sketches are much quicker. In a plate with 40 slots, one step of a pull needs 0.07 seconds and not 2.4 seconds on a PC. Other changes of this sketch are 2 to 8 times quicker (#390).
- A change does not calculate the other curves of a sketch again. For example, a new line beside 600 connected curves needed 9 seconds on a PC, and now less than 0.01 seconds (#390).
- "Offset", "Mirror" and the patterns refuse more curves than the app can calculate in some seconds. Before, the app stopped for minutes (#390).
- Correction: rarely, "Parallel" or "Perpendicular" on two lines that cannot have this direction made the lines almost zero. Now it gives an error (#407).
- The log tells more about a slow calculation of the solids: the number of calculated features, the slowest type and the time for the triangles (#141).
- Clay, meshes and scans: the tool does not jump if you open the grip before the trigger (#411).
- B stops a pull in all modes, and the element or the size goes back. Before, the wheel opened if the hand moved (#412).
- Correction: a command during "Move all clay" left the clay at an incorrect place (#413).
- Correction: a push of the thumbstick changed the size or the distance of the tool in clay, meshes and scans (#414).
- A click on an element far away becomes a pull only after a larger movement, in meshes, joints and "Print plate" (#415).
- Scans: A has no effect during a stroke, and the cut plane stays while you use a panel (#416).
- Correction: the arrow of a feature could jump after you opened the grip. A command during the pull is now a different undo step (#417).
- Correction: a shape of "Wrap" or "Fill with pattern" on a cylinder was a thread for "Remove faces", "Shell" and booleans, and they gave an error (#399).
- Correction: rarely, "Draft" made a solid that was inside out. Now it gives an error (#400).
- Correction: rarely, a pattern or "Mirror" left loose faces in the solid (#401).
- Correction: rarely, "Remove faces" gave a different result after you opened the part again (#402).
- Correction: rarely, the app stopped in "Boolean" with a clearance (#403).
- Correction: rarely, a solid from an imported mesh, or "Boolean" with a clearance, was not valid (#404).

## 0.13.0 (2027-01-01)

- Correction of a serious fault: the app did not show the controllers, the wheels and the panel on the hand, and the buttons did nothing. The app asked Godot for the controller positions with incorrect names. All earlier versions have this fault.
- If the app gets no position of the controllers for 4 seconds, a red text in front of you tells the reason. The log has a line with the details.
- Correction: "Real room" did not show the room, because the app did not start this function of the headset.
- Correction: a tool stopped when the pointer crossed the hand panel. Now the tool keeps the hand while you hold the trigger or the grip, and a short crossing has no effect. Put the thumb of the second hand on the flat pad beside the buttons to hide the panel (#385).
- The app shows a text while it loads the interface. Before, the picture stopped for some seconds at the start. The log shows the time of each part of the start (#381).
- Correction: the log showed 0 MB of memory, and did not show the correct time of a long stop of the picture (#379).
- "Scale" in a sketch: draw a shape without exact sizes, or import an SVG file. Then set two points and type their real distance. All other sizes follow. You can also type a factor (#366).
- "Wrap" puts a text or a shape of a sketch on a cylinder, a cone or in a round hole, raised or cut. The height is equal at all points. It is in "Add", then "Sweep" (#350). An older app cannot open a part with this feature.
- "Shell" operates on a solid with a thread, for example a bottle neck, a bolt or a nut. The hollow space does not follow the thread. Before, the app calculated for 1 to 30 seconds and then gave an error (#353).
- A join of two threads that cross, for example "Mirror" of a bolt through its own axis, gives an error quickly. Before, it could calculate for more than a minute. Two threads with the same pitch that do not fit also give an error, and not an incorrect solid (#358).
- "Fill with pattern" also fills a cylinder, a cone or a round hole, for example with openings in a tube. The new type "Grip" makes a grip for knobs and handles, on round and on flat faces (#355).
- Correction: a sketch command could accept a result that does not fulfil all constraints, for example two connected points with a distance between them (#357).
- Correction: "Symmetric" with two points at the same place showed false conflicts after you opened the part (#359).
- New tool "Printed hinge": joins a box and its lid, or two sides of a divided solid, with a hinge that needs no assembly (#361).
- New tool "Grid box": makes storage boxes and plates for the Gridfinity system, with spaces and holes for magnets (#364).
- Correction: rarely, "Shell" calculated without end (#365).
- Correction: a new shape near a bolt with a thread, but not in contact with it, could need some minutes. Now it needs approximately 2 seconds.
- "Remove faces" is quicker for a solid with many faces, and gives its error earlier if the app cannot close the solid (#370).
- Correction: rarely, the app stopped when it joined two solids, for example an extrusion with a draft angle (#374).
- "Split" in a sketch divides a line or a curve at a point. The two parts stay connected, so you can pull the new point to make a corner (#367).
- "Wrap" and "Fill with pattern": select "Raised" or "Cut" on the number pad, and type a size more than zero (#372). Older files give the same solid.
- Correction: the picture could stop for 0.1 seconds when you start or stop to speak (#380). The probable cause was the start of the microphone, and a test in the headset must show that the correction is sufficient.
- The log has the time to open and close the microphone, the volume and the longest frame for each spoken command. It does not have the words.
- Correction: Undo directly after the start removed the part of the last session, and the automatic save then lost it (#382).
- Correction: the picture stopped for 1.5 seconds at the start of a sculpture. The app does not wait for the ball of clay now, and it prepares the clay shaders when the app starts (#386).
- The log has the commands of the sculptures, the meshes and the scans. It also has the longest stop of the picture at the start of each of these modes (#387).
- Correction in a sketch: a pulled point does not jump if the grip opens before the trigger (#393).
- Correction in a sketch: the pointer does not jump when the controller comes near the sketch plane (#394).
- Correction: a push of the thumbstick does not change the view or the tool at the same time (#395).
- While you hold A in a sketch, the thumbstick of the second hand also selects the snap (#396).
- B during a pull in a sketch puts the elements back (#397).

## 0.12.0 (2027-01-01)

- Correction: rarely, the app stopped when you opened the table of a feature while it calculated a change of the part (#342).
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
- "Shell" and "Lid" are much quicker for a solid with curved walls, for example a gear. If a part of it is too narrow for a hollow space, that part stays full. Before, the app gave an error after some seconds, or needed minutes (#337).
- "Shell", "Lid" and the border of "Fill with pattern" use our own calculation of the smaller outline. Before, some curved outlines gave an error or an incorrect wall, and some stopped the app.
- "Remove faces" on one face of a thread removes the full thread, also from an imported bolt or nut. Before, it calculated for minutes and then gave an error (#332).
- Correction: "Thread" below the head of a bolt made a very small cut in the head.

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
- Correction: with the left hand as the drawing hand, the app lost the other settings at the second start. Examples are the size of the print plate and the completed lessons.

## 0.10.0 (2026-12-31)

- Correction: an export during the work on a sculpture did not have the changes of the last 20 seconds. Also rarely, "Finish sculpture" and "Save" lost the last stroke.
- Correction: if a typed size gave no shape, for example because it was too small, the app put this size on the shape before it.
- Correction: a line with a typed length did not stay parallel or perpendicular to the line of the guide.
- If the sketch sets a size already, a second size now gives a reference and not an error. This applies to "Dimension" between two points, and to a box, a slot, an ellipse and a text.
- Correction: a dimension to an axis had its mark at an incorrect place, and an angle to the vertical axis was drawn at the horizontal axis.
- Correction: "Copy", "Line pattern", "Turn", "Mirror" and "Round pattern" stayed on and did nothing after Undo removed the selected elements.
- "Picture" puts a photo or a plan on the sketch plane, to draw over it. Set two points and type their distance, and the picture has the correct size. You can also move it, make it straight, hide it and change its strength.
- Correction: an STL, 3MF, OBJ or PLY file could have a small hole at the edge of a flat face. Then a program for a 3D printer asks for a repair.
- Joins and cuts are quicker for a solid with many faces, for example with a gear: approximately half of the time on a PC (#141).
- A change of a part with a gear needs approximately 45 % less time on a PC. Other parts need approximately 14 % less (#141).
- "Remove faces" is more than two times quicker for a solid with many faces.
- "Import" reads SVG files, for example a logo or a drawing from Inkscape. "One shape" puts it into the sketch as one object with a width. "Separate lines" lets you change each line (maximum: 500).
- The green tools on the hand panel do not repeat "My tools" if there are more than 7. Thus "Shell" is on the panel after you select the top face of a box (#278).
- "Sweep", "Sweep cut" and "Path pattern" can follow the edges of a solid, for example for the groove of a seal. One pull selects all edges that continue smoothly. "Change path" selects a different path later (#240).
- A sweep can have a twist and a different scale at its end. You select if the shape turns with the path, keeps its direction, or stays upright (#240). An older app cannot open a part that uses these paths or options.
- "Repair the mesh": some STL, OBJ, PLY and 3MF files have holes or too many triangles. The message now has a button that opens such a file in the mesh tools. Before, the app told you to use a PC (#277).
- Correction: an import now closes an open scan, sculpture or mesh first. Before, a DXF file could open a sketch at the same time as a sculpture. Also, "Edit" of a scan now closes the mesh tools.
- Correction: "My tools" keeps the last used tools after a new start of the app.
- Correction: "Make solid from clay" hid the sculpture, also if the app could not make the solid because it still read a different file.
- "Mirror edits" and "Soft movement" are off when you open a different mesh, and the other solids are visible.
- Correction: a fillet of two edges could stop the app, for example near the line between a box and a cone. Also rarely, a different fillet stopped it.
- Correction: a sweep along an arc could give the error "Sweep did not work" if a side of the shape touched the arc.
- The names on the wheel and in "My tools" are larger. A long name has two lines.
- Correction: a dimension in the middle of a sketch could jump to the other side.
- "Make surface" makes a closed surface from a scan. Areas without points are orange. Then sculpt it as clay, or edit it as a mesh. The bottom can be flat, and there are three levels of detail (#271).
- Correction: if "Copy to Download" did not work, for example because the storage was full, the app deleted the file with the same name in Download. Now that file stays.
- Correction: an imported 3MF file filled the closed empty space in a mirrored solid. Now this space stays empty.
- Correction: an export that cannot write the complete file keeps the old file. Before, it destroyed the old file.
- New: "OccuCAD diagnostics", an app for a Linux PC. It gets the log, the errors, the frame rate and the reason of a stop through the USB cable. Then it makes a report. See `diagnostics/README.md`. OccuCAD does not need it.
- The log on the headset now has the names of the last commands, and all errors and warnings. If the app stops, the report of the diagnostics app shows them (#281).
- Correction: a damaged DXF file with a number that is too large could stop the app. Now it gives an error.
- Correction: "Fill", "Close holes" and "Bridge" in the mesh tools used memory that was already free. This could stop the app.
- Clay uses much less memory: a long stroke used approximately 560 MB, and now it uses 30 MB. Undo and the part file are also smaller.
- Clay has a maximum size. Before, a very large clay could use all memory of the headset, or the app could not save it. Now you get an error, and the clay stays as it was.
- The mesh tools are quicker for faces with many corners. A face with 200 corners is approximately 30 times quicker.
- Correction: the import of an OBJ or PLY file keeps the shape of faces with corners that go into the face, for example an L.

## 0.9.0 (2026-12-31)

- "My tools": the hand panel has a row with your favorites and the last used tools. One push starts a tool. To make a favorite, point to a tool on the wheel and push the thumbstick in.
- The wheel shows a short hint for each tool, and the names of the tools in a group. A dim tool tells you what to do first. Tools that fit the selection are green.
- "Help" has a list of all tools, with a hint and the way on the wheel.
- Approximately 90 errors now also tell you what to do next.
- "Gear" makes an external or an internal gear from the module and the number of teeth. The table shows the pitch diameter, and adds a second gear that fits (#248). An older app cannot open a part that has it.
- "Sculpture" makes organic shapes from digital clay, with brushes such as "Clay", "Smooth clay", "Move clay" and "Crease". It starts with a ball or with a copy of a solid, and it is an object in the part. An older app cannot open such a part.
- "Final part" shows the solids and the sculptures together: joined, cut or intersected. STL, 3MF, OBJ, PLY and GLB files contain this result. The objects stay separate in the part, and the edges of the solids stay exact.
- "Mesh" lets you change a shape directly: select, move, add and remove points, edges and faces. It has 43 tools, for example "Extrude", "Inset", "Bevel", "Loop cut", "Bridge", "Fill", "Soft movement", "Mirror edits" and "Smooth surface". You can start with a simple shape or change a solid into a mesh. A mesh is a feature in the history, so it can join, cut or intersect the other solids. Red lines show open edges, and "Close holes" closes them. An older app cannot open a part that has a mesh.
- On the wheel, "Ring" is now in the group "More" of "Solid", together with "Mesh", "Sculpture" and "Gear".
- "Trim" can remove a part of an ellipse (#244).
- "Chamfer" can have two sizes, or a size and an angle. The purple key on the number pad changes the type. An arrow on each face shows its size, and "Change the two faces" exchanges them. You can say "chamfer two by three" (#242). An older app cannot open a part that has it.
- "Point pattern" copies features to each point and each circle center of a sketch (#243). An older app cannot open a part that has it.
- Correction: "Tangent" between a line and an arc or a spline showed an error if their ends were connected. You can now also select the two curves, and the app uses the common end.
- "Scale" changes the size of a solid by a factor or a percentage. The factor can be different for X, Y and Z. You select the point that does not move: the center, the origin or a corner (#245). An older app cannot open a part that has it.
- Weight: select a material for each solid in the table "Solids". The table and the hand panel show the weight. "Weight" puts a mark at the common centre of gravity (#246).
- "Examine fit" shows where solids overlap, and where the gap between them is smaller than you permit (#236).
- "Sketch on shape" makes a sketch on a plane across a line or an edge, on a round face, or in the middle of two faces (#241). "New sketch" also accepts a round face. In "Change plane", "Copy sketch", "Mirror" and "Split solid", push A to use these planes. An older app cannot open a part that has them.
- Correction: a hole through a solid that is not correct could use all the memory and stop the app. Now it is quick (#249).
- A pattern of many copies that touch each other uses less than half of the memory.
- Correction: rarely, a fillet stopped the app. Now it gives an error.
- A new command, for example "Undo", stops a slow calculation of a solid. Before, the app waited for the end of the feature. The hand panel tells you when a calculation needs more than 1.5 seconds. An export does not wait more than 5 seconds for a solid. A feature that needs more than 2 minutes or too much memory gives an error (#257, #258).
- "Move faces" gives an error quickly for a distance that is too large. Before, it could need many seconds.
- A pad or a pocket can have inclined sides, for example for a part that must come out of a mold. Push "Inclined sides" while you pull. It operates with arcs, splines and text. If the sides touch, the message gives the largest possible length (#238).
- A loft can go through more than two sketches. It can end at a point, it can be smooth, and it can close to a ring. The table of the loft moves and removes sections (#239).
- An older app cannot open a part that has inclined sides or a loft of this type.
- Correction: a constraint that does not agree with the others could make a line extremely long, and the app could not open the saved part again. Now it gives an error.
- Correction: rarely, a pad from selected areas of a sketch was not correct where two curves almost touch.
- "Lessons" has five short lessons: a first part, holes and fillets, a scan, a sculpture, and a file for a 3D printer. Each one needs 2 to 5 minutes. Each step shows the correct button. Your part stays safe.
- The names of the buttons on the panel of the second hand are larger. Long names have two lines.

## 0.8.0 (2026-12-31)

- "Cut at sketch" hides the material between you and the sketch plane, so that a solid does not hide the lines (#237).
- "Support faces" colors the faces that need support on a 3D printer, and shows their area. The limit is 45 degrees, and you can change it (#247).
- Correction: the lesson brings back the unsaved changes of the part before it. This is also correct if the user renames or deletes the file of that part during the lesson. Before, renaming that file could delete it.
- Correction: the lesson brings back a part that has only a scan. The app also asks before it removes such a part with changes that are not saved.
- Correction: "From Download" keeps each scan that is already in the app. Before, a new scan with the name of two scans of the same type (for example `.las`) replaced the second scan.
- "Round corner" in a sketch rounds all corners between the selected lines and arcs in one step, and one radius sets all of them. You can also select the corner point. "Cut corner" is new and makes a straight corner. On the wheel, the two tools are in the group "Corner".
- New shapes in a sketch: "Box at an angle" and "Curved slot". A spline can close at its first point, and it is smooth there. "Spline points" adds or removes a point of a finished spline. The angle of "Centre arc" can now be more than 180 degrees. While you draw a slot, push the thumbstick in to type its sizes (#244).
- "Thin wall" makes a wall along the lines of a sketch, so it is not necessary to draw the two sides. "Pad" and "Pocket" offer it if a sketch has open ends. "Rib" goes from a line to the nearest faces of the solid. On the wheel, the two tools are with "Pad" in the group "Add". An older app cannot open such a part (#233).
- "Change plane" puts a finished sketch on a different plane, also if its face is lost. The features that use the sketch follow it. You can turn the sketch by 90 degrees and turn it over. "Copy sketch" makes a second sketch on a different plane. The copy is independent, or it follows the first sketch. An older app cannot open such a part (#232).
- Correction: a sketch on the end of a pad did not turn with the pad if the angle of the first sketch changed.
- Correction: "Sweep" of a selected shape stopped the app if a line with a free end was inside the shape.
- Correction: "Tangent" between the end of a spline and the center of a circle stopped the app. It now shows an error.
- Correction: a dimension between a point and a line showed no text if the constraints made the line very short.
- "Reference" in a sketch shows a size in parentheses, and does not control it. If the sketch already sets a size, the app adds a reference and does not refuse the dimension. A reference can have a name, and later sketches and features can use it. An older app cannot open a part with a reference.
- "Split solid" divides a solid at a plane, at a flat face or at a sketch. Pull the arrow to move the plane. You can keep the two sides or only one.
- "Cut lines" copies the lines where the sketch plane cuts the solids into the sketch.
- "Two lengths": a pad or a pocket goes in the two directions of the sketch with different sizes. A finished pad or pocket has a second arrow, and a revolve can have a second angle.
- A shape that stops at a face can keep a distance from it, for example 0.2 mm for a printed part.
- A hole for a screw can have a pocket or a slot for a nut. "Insert" makes a hole for a heat-set insert.
- "Put on solid" turns and moves a solid until its face or its axis agrees with that of a different solid. A second pair stops the free rotation.
- Correction: some fillets on a solid with inclined sides stopped the app. Now they give an error.
- "Remove faces" removes a hole, a round edge or a text, and closes the solid. "Move faces" moves flat faces, or gives a round face a new radius. Pull the arrow or type the size. The two also operate on imported solids (#234). An older app cannot open a part that has them.
- Correction: a pull on a face of an imported solid does not change the scale of the full solid now.
- Correction: rarely, the join of coplanar faces also changed an edge of an adjacent face, and the solid was not correct after that.
- Correction: a sweep that gives an open shell shows an error. Before, it made a solid that is not correct.

## 0.7.0 (2026-12-31)

- Correction: a damaged `.laz`, `.pcd` or `.abc` file gives an error. Before, some damaged files stopped the app.
- Correction: if a scan stops the app, the app does not open this scan again automatically at the next start. You can open it from the Files panel.
- When you take the headset off, the app writes the scan changes that you did not save to a file with `_unsaved` in its name.
- "Smooth" is up to two times quicker.
- After the load of a lidar file with noise points, the message tells you that the red points are noise and how to remove them. "Smooth" tells you when it changes only the red points.
- Correction: two quick commands, for example an undo and then a selection, could remove the selection of a face. The app also calculated the triangles of all solids again (#223).
- "Compare with part" shows the largest difference outside and inside at its position. "Largest difference" moves the view there. After "Close scan", the colors stay with the part, and the app calculates them again after each change of the solid.
- Correction: "Draft" stopped the app if an edge was parallel to the new face, for example on a letter. The feature now shows an error.
- A constraint that is not possible in a large sketch shows its error earlier. In a sketch with 200 curves, the time went from 10 seconds to 1 second on a PC.
- "Select shapes": a pad, a cut or a revolve can use only some closed shapes of a sketch. Thus one sketch can make parts with different heights. The tool is on the hand panel, for a selected sketch, during the pull, and for a finished feature.
- A sketch with open ends can make a solid if it has a closed shape. The app then asks for the shapes to use.
- "Show the frame times" in the help panel shows how smooth the picture is: frames per second, late frames, and the time of the interface and the graphics. Use it to tell us what is slow in the headset (#225).
- The picture needs less work. A sketch with 60 dimensions needs 8 draw calls, not 128. A part with 40 solids needs 51, not 90. The hand panel needs less than half of the time.
- The picture does not stop at the first use of the section view or the magnifier. It also stops less when you change the size of a large sketch.
- New app icon: an octopus in a gear, with 4 soft arms and 4 mechanical arms.
- Voice: spoken inches can have more forms, for example "an inch and a half", "five sixty fourths" and "two feet three and a half inches". In "box two by three inches", the unit is now for the two sizes. Before, the first size had no unit.
- Voice: a sound after the name of a tool without a size, such as "move solid", cannot become a number. A short word that is not clear starts the wrong tool less frequently.
- Voice: more words for tools, for example "magnify", "fit a sphere", "keep these points" and "smooth points". Say "pointer tool" for "Select", because "pointer" sounded like "point".
- "Open area" in the scan mode: the app reads all points of one area of a large lidar file. Before, it showed only one point of many.
- Correction: a line with an open end in a selected area of a sketch made a solid that is not correct. The full join of some areas also made such a solid.
- Correction: a boolean uses the divided faces if the join of these faces gives a face that is not correct.
- Correction: a sketch with a projected edge sometimes showed an error only after you saved and opened the part.
- The areas of a very complex sketch need approximately 3 seconds, not 10 seconds on a PC.
- Correction: the app reads an STL, 3MF, OBJ or PLY file with triangles without an area. It also reads a file in which two parts of the solid touch along one edge. Before, it told you to repair the file on a PC.
- Correction: some solids made an STL, 3MF or OBJ file with an open edge, or an IGES file that the app could not read again.
- Correction: "Measure" showed a volume that was too small for the shell of a very thin ellipse.
- In a very large sketch, a pull or a constraint that is not possible does not stop the app for some seconds. The slowest command of the random test needs 1.3 seconds, not 3.7 seconds on a PC.
- "Solids" on the wheel "Combine" shows a list of all solids. You can hide a solid, show only one solid, and change the name and the color. A hidden solid does not stop the pointer. 3MF, GLB and STEP files keep the colors.
- "Copy solid" makes a new solid at a position that you select. The copy follows the first solid. The copies of a mirror or a pattern can also be a new solid.
- "Print side": select the face that goes on the 3D printer. STL, 3MF and OBJ files have this face at the bottom. The model does not move.
- Export of a flat face as DXF, with its outline and its holes. A sketch is not necessary.
- The import list shows your saved parts. A saved part comes in as one feature. "Read again" reads the file of an import again.
- Files without a cable: "Copy to Download" puts an export or a saved part in the folder Download of the headset. "From Download" in the import list brings a file into the app. This needs a test in a headset.
- The Export table can put the selected face at the bottom for a printer. After "Pad" on the hand panel, you can push the thumbstick in to type the length immediately. The text of a new tool replaces the last message.
- An older app cannot open a part that has a copied solid or copies that are a new solid.
- New in the core: `part_info` gives the full size of the part and the number of separate solids (#189).
- A change of an early feature is quicker. A box with 20 cylinders needs 150 ms, not 210 ms on a PC. The core measures only the changed faces after a cut, and it uses threads only for large solids.
- A pull in a very large sketch does not stop the app for some seconds if the point cannot go there.
- "Save" writes the file immediately if the part has a name. "Save as" asks for a name. The spoken words "save" and "save as" do the same.
- "New part" and "Open" ask you to save the changes first.
- The hand panel shows the first steps when nothing is selected: a new sketch, a solid, "Open" and "Import", or the commands for the last feature.
- Mirror and patterns can copy the feature of the selected face. The app asks: "This feature" or "Full solid". One pattern can copy more than one feature, for example a boss and its hole. An older app cannot open a part with such a pattern.
- Export asks first if a feature has an error, and it can show this feature. The table shows the size of the part and the number of separate solids.
- Export can make one file for the selected solid, or one file for each solid. The file names contain the names of the solids.
- Correction: "Make variable" in the scan mode uses a new name for each measurement. Before, the second diameter could change the first variable, and thus the part.
- "Extend" makes a line or an arc in a sketch longer until it touches the next curve. The app shows the new part before the trigger. In "Trim", the thumbstick changes to "Extend".
- "Line pattern" in a sketch makes copies in one direction. One dimension sets the distance, and it can use a variable. An older app cannot open a part with such a pattern.
- "Copy" and "Turn" in a sketch copy or turn the selected elements. The sizes and the constraints between them stay. "Round pattern" is now also in the group "Copy" of the wheel "Change", in the same direction.
- Scans: "Fit plane", "Fit cylinder" and "Fit sphere" find the shape below the pointer. A selection is not necessary.
- Scans: "Make solid" makes a cylinder or a sphere from the shape. "Sketch on plane" also operates on a cylinder, a sphere and the cut plane.

## 0.6.0 (2026-12-31)

- "Set as front" turns a scan, so that a surface is parallel to a main plane. "Set as zero" puts a hole, a pin or the selection at X = 0 and Y = 0.
- "Fit to scan" in a sketch finds a line, a circle or an arc in the points of the scan, and proposes a round size.
- The wheel for scans: the tools that move a scan are now in the group "Scan". "Compare with part" and "Color range" are in the group "Measure".
- The text after Undo and Redo tells what changed, for example "Undo: Fillet 2" or "Undo: width = 40".
- The snap in a sketch also finds the edges, corners and hole centers of the solid. A point there makes a guide line that follows the solid. "Solid snap" on the hand panel turns it off.
- Pull a line to move it. If more than one element is selected, all of them move. A pulled point snaps to points and lines, and connects when you release it. One undo removes the movement and the constraint. The edge of an arc changes its radius.
- Tangent arc: in a chain of lines, move the thumbstick left or right. The next part is an arc that is tangent to the last line or arc, and the core adds the tangent constraint. After the arc, the chain continues with a line.
- A new solid snaps to corners, to the middle of an edge, and to the centre of a face or of a round edge. The table shows its position X, Y and Z, and accepts variables.
- "Move solid" moves and turns a full solid: select a point and its new position, or type the values. It is a step in the history. An older app cannot open a part with this step.
- Round pattern and Line pattern accept an edge or a round face as the axis. Mirror accepts a flat face. The copies follow the edge or the face when a size changes.
- Fillet and Chamfer accept a face and use all its edges. "Smooth edges" adds the edges that continue from the selected edge, and "All edges" selects all edges of the solid.
- "Hole" operates directly on a flat face: point to the face and pull the trigger. The pointer finds the centre of the face and the centres of round edges.
- "Hole" has a table of screw sizes from M2 to M10: clearance or thread, with the correct head. The history can change the screw. An older app cannot open a part with these holes.
- Correction: "Thread" in a hole for M3 proposes the pitch of M3. Before, it proposed the pitch of M2.5.
- Sizes in inches: a button in the help panel selects millimetres or inches. The number pad, the voice entry, the dimensions, the measurements and the grid use the unit. The part file does not change.
- A parallel copy, a mirror copy or a polar copy of many curves is much quicker. In one very large sketch, the time went from 158 seconds to 5 seconds on a PC.
- A change to one solid does not calculate independent booleans and body operations again.
- Correction: text files of scans with an intensity get the correct colors. The app reads the names of the columns in the header line.
- Correction: the cut plane of a scan moves with the scan. The display and the tools use the same plane after a movement, a change of size, Undo and Redo.
- Correction: while the cut plane is on, Delete, Keep only these, Fewer points and Smooth do not change hidden points.
- Correction: PLY files with an unknown unit in a comment open. The app estimates the unit.

## 0.5.1 (2026-12-31)

- Correction: if you open a different part during an import, the app does not ask for the unit of the file.
- "Compare with part" colors the points of a scan by their distance from the part. It shows the usual and the largest difference.
- Correction: a sketch command does not put a part of the sketch at an incorrect position. Before, the solver could report success when only one of two independent parts had a solution.
- Commands in a sketch with many connected lines or equal circles are quicker. With 300 equal circles, the solver needs 1 ms and not 127 ms on a PC.
- Correction: "Clean" selects points of a scan that are very far away. Before, one such point stopped the scan tools, and the display showed the points near it at incorrect positions.
- Correction: after Undo of "fewer points", the scan tools use the correct distance again.
- Correction: after Undo of a large delete, the display of a scan keeps its limit of points.
- Correction: a DXF import ignores the frame and the notes of a print layout.
- Correction: the automatic save of a part with a large imported mesh does not stop the picture.
- Correction: a sweep with one sketch as the shape and the path shows an error immediately.
- The part file keeps the name and the position of its scan. When you open the part, the app also opens the scan.
- Correction: Cancel in the number pad keeps the Redo steps.
- Correction: if a scan file does not open, the last scan keeps its name and its state. Before, the app showed the last scan with the name of the new file.
- Correction: more types of damaged part files give an error and do not stop the app. The largest size is 1,000,000 mm.
- Correction: a quick pull in a sketch could move curves many kilometres away. Now the sketch stays near the hand.
- A solid that is larger than 5 m needs fewer triangles, so the app shows it much sooner.
- Export: IGES, BREP, OBJ, PLY and GLB files, and a DXF file of a sketch. The core has the commands. STEP, STL and 3MF continue to operate.
- Import: STEP, IGES, BREP, 3MF, STL, OBJ and PLY files become a solid that you can change with all tools. A DXF file becomes a sketch.
- Correction: the measured volume of a solid with splines is exact. Before, the error could be 0.3 %.
- Correction: the import of a DXF file reads ellipses, blocks and mirrored curves. Curves with 3 degrees and no weights keep their exact shape. If the app cannot read some curves, the core gives their number. The interface does not show it yet.
- After the import of a DXF file, a message gives the number of curves that the app cannot read.

## 0.5.0 (2026-12-31)

- Correction: an offset of smooth curves, for example a slot, follows each size change. Before, the shape could become incorrect, or the app could show a conflict.
- Correction: after a trim, a horizontal line keeps its height dimension, and a vertical line keeps its side dimension.
- A sketch with many constraints moves more smoothly: the view keeps the marks that did not change.
- A constraint in a very large sketch could stop the app for many seconds. Now the limit is approximately 0.5 seconds on a PC.
- A sketch drag draws only the curves that change.
- The app shows a changed solid with many flat faces sooner. A plate with 100 holes needs half of the time.
- Undo and redo in a sketch are faster.
- A drag in a sketch with many connected curves is 3 times faster (100 equal circles).
- Correction: a size in a sketch that has a point on a spline does not make the app stop responding.
- Correction: sketch lines that go to a point and back over themselves could stop the app. Now the app shows an error.
- Point clouds: a new library reads scans and cleans them. It reads PLY, PCD, XYZ, LAS, LAZ, and the files of COLMAP, Meshroom and the USGS lidar surveys.
- `3/8 in` and `1 1/2 in` give the correct size. Before, the unit belonged only to the last number.
- Correction: Redo operates after you open or close a sketch.
- Correction: the solid changes after a pull in a sketch, also for a measurement or an export.
- Correction: the automatic save keeps the last pull in a sketch and the last new name.
- Correction: "Add" and "Cut" in the history change the solid that the shape touches. This is also correct for a box, a cylinder and the other basic shapes.
- Correction: the same shape two times at the same position makes a solid.
- If a feature has an error because an earlier feature is hidden or has an error, the message gives the name of that feature.
- A closed line or spline that goes back on itself does not stop the app. The app gives an error.
- A sketch with a point on a spline does not stop the app during a calculation.
- Each command in a closed sketch is quicker. For a rectangle with 100 circles, the test of the shape is approximately 2.7 times as fast.
- A variable cannot have the name of a function.
- History: a marker shows an earlier state of the part, and new features go there. The app asks before an export if the marker hides some features.
- "Model edges" also copies a corner of the solid into the sketch, as a point. The point follows the solid.
- "Sketch at angle" and "Sketch through points" make inclined sketch planes. They are on the wheel in "Data > Planes", with "Sketch at distance".
- Sketch: Text. A pad makes solid letters, and a pocket engraves them. You can type or say the words, set the height, and change the words later. It is on the wheel in "Curve".
- Path pattern: put copies of a solid or of one feature along the path of a sketch. It is on the wheel in "Copy".
- Change the edges of a finished fillet or chamfer, or the open faces of a shell. The model shows the solid before the feature while you select.
- "Sketch on plane" makes a sketch on a flat area of a scan. The sketch shows the points of the scan near it, and lines snap to them. The scan can stay visible together with the part.
- Scans: open a point cloud from the Files panel, clean it, measure it and save it. You can rename and delete scan files in the panel. The app reads LAS, LAZ, PLY, PCD, XYZ, and the files from COLMAP and Meshroom.
- Thread: select a cylinder or a round hole. The app proposes the standard pitch. It is on the wheel in "Edges".
- Helix: makes a spring from a closed sketch. It is on the wheel in "Add".
- Correction: a typed length for a hole or a pocket has priority over "Through all".
- Correction: the voice command "select solid" without a selected feature gives a message. Before, the tool started and did nothing.
- If a shape touches more than one solid, the table of the feature has the row "Solid that it changes". Push it and select the solid.
- Draft: tilts the faces of a solid, for example for a mold. It is on the wheel in "Edges".
- Import: the Files panel adds STEP, IGES, BREP, 3MF, STL, OBJ, PLY and DXF files to the part. A DXF file becomes a sketch, and the other files become a solid. You can change the scale, the direction and the position later. For a file without a unit, the app asks for the unit.
- Export: the Files panel makes STEP, STL, 3MF, IGES, BREP, OBJ, PLY, GLB and DXF files.
- The table of a box, a cylinder, a sphere, a cone, a torus or an import can change its position.
- The app asks before an export replaces a file that it did not make since the start.
- Pull a face: select a flat or round face and pull its arrow. The app changes the size, the dimension or the variable that controls the face.
- Correction: a cut with a box, a cylinder or a cone on a top face becomes deeper when its height changes.
- Correction: the selection in a sketch stays after a command from the wheel or the hand panel.
- Correction: a command during the pull of a point does not join the later steps into one undo step.
- The app shows a changed solid sooner. A solid with many holes needs half of the time.
- The picture does not stop when a new solid arrives.
- A sketch command is faster when the sketch is open or when its curves do not change.
- Correction: Mirror in a sketch accepts curves that touch the mirror line. Thus you can draw half of a shape and mirror it.
- Correction: Round pattern in a sketch keeps the copies closed after a change. The copies turn around the centre point, and they follow the initial shape.
- Correction: Round corner in a sketch keeps its radius, and the lengths of the lines stay. A guide point stays at the old corner.
- Correction: Trim on a circle keeps its centre, its size and its other constraints.
- Correction: after Trim, Offset, Mirror, Round pattern or Round corner on a model edge, the result follows the solid correctly.
- Offset in a sketch keeps its distance. The distance is a dimension that you can change.
- Correction: Trim, Round corner and Delete on a shape that has copies do not open the copies.
- Correction: Trim finds the intersection at the start of an arc, and the point where a line touches a circle.
- Correction: when a model edge moves past a line of the sketch, the line stays on its side of the edge.
- Correction: a hole with a countersink operates without a depth for the head.
- Correction: a sketch on a face follows only the pad that made the face.
- Correction: Model edges refuses an edge of a feature that is after the sketch in the history, and tells the reason.
- Correction: the size of a round solid is exact when you measure it.
- Correction: a shell can open the bottom of a pocket. Before, that face stayed closed, and sometimes the app said that the wall is too thick.
- Correction: a fillet or a chamfer that is too large shows an error. Before, the solid could cut itself without an error, and some fillets stopped the app.
- Correction: a sweep shows an error if its path turns too tightly for the shape. Before, the solid cut itself without an error.

## 0.4.0 (2026-12-31)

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
- Correction: two fast changes could give a solid with an old size, also in the exported files.
- Sketch: pull a box to select many elements. Pull the trigger two times fast on a line to select the full chain. "Select all" is on the wheel.
- Dimension: two points can have a direct, a horizontal or a vertical distance. The position of the pointer selects it.
- Pad, Revolve, Sweep, Loft and all solids can add, cut or make a new solid. Move the thumbstick up or down. The table of the feature can change this later.
- Voice: a box, a slot and a cylinder can have two sizes in one command, such as "box forty by twenty". Offset and Round corner use a spoken size. A message tells you if a tool cannot use it.
- Section view: a plane in the second hand shows the inside of a solid.
- Magnifier: a round field shows the area near the pointer three times larger.
- Correction: the app asks before Save replaces a different part. It proposes a name that is not in use, and knows the name of the part after a start.
- Correction: if the last part does not open at the start, a panel tells the reason. The file is in the Files panel.
- Correction: the hand panel shows "Same point" for two points and "Round corner" for two lines.
- Standard views: a small cube above the hand panel, and words such as "front view".
- Files: a picture and the date of each part. You can rename, copy and delete a part. The panel shows if there are changes that are not saved.
- History: the model shows the feature of the row below the pointer. The app shows the reason for an error.
- The number pad can make a variable from an unknown name, or give a name to a value.
- "Fit view" is now in the group "Data > View". It has the same direction as before.
- The log on the headset also contains the time of each voice answer. It does not contain the spoken words.
- Select a face of a pad, a pocket, a fillet or a chamfer to see an arrow. Pull the arrow to change the size. The solid changes while you pull.
- Correction: a sketch keeps its shape after a large change of a dimension or a variable. Before, a line could go to the other side.
- Tangent: the end of a spline can continue smoothly from a line, an arc or a different spline.
- Trim can cut a spline. The part that stays keeps its shape. A spline can also cut other curves.
- "Point on line" also keeps a point on a spline.
- A pocket, a hole or a pad changes the solid of its sketch, not the last solid. If the shape touches more than one solid, or if a cut removes no material, the feature shows an error.
- A move in the history does not change the solid that a feature uses.
- Snap finds points on a spline, and its intersections with other curves.
- Closed shapes that overlap in a sketch make one solid. Before, the solid cut itself.
- A loft makes holes, and it uses all closed shapes. If the two sketches do not agree, it shows an error.
- A shell shows an error if the wall is too thick.
- Correction: a damaged file could stop the app. Now it shows an error, and the open part does not change.
- Sketches with many lines react faster. The app solves the independent parts of a sketch separately.
- The calculation of a sketch with many closed shapes is faster.

## 0.3.0 (2026-12-31)

- The app is faster: it keeps data that did not change, and the calculations have a low priority.
- The app writes frame times and calculation times to `log.txt` on the headset. It does not send this file.
- Repeat the last tool: push A in the part, or push in the thumbstick in a sketch. You can also say "again".
- "Make variable" on the hand panel makes a variable from a measurement.
- Voice: a command can make a variable with all words in its name. The app recognizes more of the short tool names.
- A shell, a fillet and a sketch find their faces and edges again after a change of the model. If the item is gone, the feature shows an error.
- A sketch on a flat face follows that face.
- After a line, a circle, an arc or a box, a number pad at the side shows the size. You can type or say the size, or ignore the pad.
- The thumbstick of the second hand locks the direction of a line, and turns the model by 15 degrees. A model that is almost level becomes level.
- The app shows a spoken variable, and you accept it before it changes.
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
