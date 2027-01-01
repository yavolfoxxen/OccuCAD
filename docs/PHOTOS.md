# Photos

This document describes the photo module. It finds a ruler, a sheet of paper, the edges, and the outline of a part in the picture of a sketch. The reasons are in [DESIGN.md](DESIGN.md). The [user guide](USER_GUIDE.md#draw-over-a-photo) tells you how to use it.

No person has tested the module in a headset. The direct tests calculate photos of known scenes. We also tried one real photo (see "Accuracy with a real photo").

## Parts

| Folder | Contents |
|---|---|
| `photo/src/` | The library in C++. It does not use Godot or a different library. `edges.cpp` has the edges, `part.cpp` the outline and the holes of a part, `ruler.cpp` the rulers, `plane.cpp` the sheets and the perspective, and `image.cpp` the brightness and the data of a JPG file. |
| `photo/gdext/` | The class `VrPhoto`: commands for Godot |
| `photo/tests/` | Tests of the library. `photo_tests bench` measures the time, and `photo_tests sweep 0 50` tries 50 random rulers. |
| `app/photo/` | The table "Picture", the questions to the user, and the edges on the plane (`photo_tools.gd`). The sizes that the user can correct (`photo_sizes.gd`). The outline of a part, and the corners that the user moves (`photo_part.gd`). The constraints for this outline (`photo_straight.gd`). The real sizes as dimensions (`photo_dims.gd`). |

The core keeps the picture and its position, but it does not read the picture. If the library is not in the app, the table still has the functions of the core.

## Commands

Positions are in pixels of the picture. X points to the right and Y points down. The top left corner is (0, 0).

`exec(cmd: Dictionary) -> Dictionary` starts a command and gives `ok`. One thread does the commands in sequence. `poll()` gives an Array of the results: the name of the command, and a Dictionary with `ok`, `error` and the fields below. `wait()` stops until all commands are complete.

| `cmd` | Fields | Function and result |
|---|---|---|
| `open` | `image` (`Image`) | Uses this picture. It stops the commands for the last picture. |
| `close` | | Removes the picture from the memory |
| `edges` | `detail` (0 to 1), `smallest` (pixels), `most` | Finds the edges. `count` is their number. The longest one is first. |
| `ruler` | `focal` (pixels, or 0) | `rulers`: an Array, the best one first. `a` and `b` are the first and the last mark, `count` is the number of spaces between them, and `step` is the proposed distance between two marks in mm, or 0. `sure` goes from 0 to 1. `stretch` is the largest space divided by the smallest one. It is 1 for a photo from straight above. `frame`: a rectangle between two rows of marks of one ruler (`corners`, `size` in mm, and `tilt` of the camera in radians), or empty. Use it with `flatten`. |
| `part` | `a`, `b`: two opposite corners of a rough frame | The outline and the holes of the part in this frame. `corners` and `middles`: the start and the middle of each curve of the outline, in sequence. `circles`: an Array of (x, y, radius). A round part is the first circle, and it has no corners. All lists are empty if there is no part in the frame. |
| `sheet` | | `sheets`: an Array with the four corners of each rectangle, the best one first |
| `flatten` | `corners`, `long` and `short` (mm), `focal` (pixels, or 0), `exact` (pixels), `most` (pixels) | Shows the plane of the sheet from above. `image` is the new picture. `rect` is its position in mm: the first corner of the sheet is (0, 0), and Y points down. `sheet` is the size in the sequence of the corners, `corners` the exact corners, and `camera` the position of the camera in mm, or zero. With `exact`, the command first moves each corner to the exact corner of the edges in this distance. |

These functions use the last edges and give their result immediately:

| Function | Result |
|---|---|
| `count()` | The number of edges |
| `curve(number)` | `type` ("line", "arc" or "circle"), `a`, `b`, `center`, `radius` and `sweep` (radians) |
| `snaps(at, radius)` | An Array with `p`, `curve` and `kind`: 1 for an end, 2 for a middle, 4 for a centre, and 128 for the nearest place on an edge |
| `outline(number)` | The numbers of all edges that are connected to this one |
| `direction(file)` | How the camera stored the picture of a JPG file, 1 to 8 |
| `focal(file)` | The focal length in the data of a JPG file, as millimetres on a film of 35 mm, or 0 |

## How it finds a ruler

1. Small windows of the picture look for a pattern that repeats. The search uses the picture in four sizes.
2. From the best windows, the search goes from mark to mark in the two directions. All marks start at one line. This line gives the direction of the ruler.
3. The positions of the marks must agree with equal distances, also in a perspective.
4. The lengths of the marks tell the unit. On a millimetre ruler, each tenth mark is the longest and each fifth is longer. On an inch ruler, the sequence has 16 or 32 marks.

## How the two sides of a ruler give the angle

The marks are perpendicular to the ruler, so the library knows which marks are opposite. The scale of the two rows is different if the camera was tilted. The distance between the rows is not known. It comes from the focal length, or from the usual value of a telephone (27 mm). An incorrect focal length has only a small effect at small angles. The ends of the marks are not exact, for example in a shadow. Thus the position of a mark along the ruler has ten times more weight than its position across the ruler.

## How it finds the outline of a part

The edges alone do not always give a full outline: a shadow, a reflection or a hole near the side stops them. Thus this search uses the colors first.

1. The pixels outside of the frame show the background. The middle of the frame probably shows the part. The library counts the colors of the two areas.
2. It finds the border with the best sum of two values: the agreement of the colors, and a short border that follows strong changes of the color. It then counts the colors again. It does this six times.
3. It removes holes and thin connections to other objects. The border then moves to the strongest change of the color near it.
4. It divides the border into lines and arcs. Each curve has a price, so a small error does not make a new curve. Between two lines, it compares a round corner and a cut corner.
5. For the holes, each strong change of the color votes for the centres that agree with its direction. Thus it also finds a circle that is partly hidden. If a thin ring is around a hole, only the inner circle stays.

## Accuracy with a real photo

One photo from a telephone (4160 x 1872 pixels) shows a steel ruler with reflections and a circuit board next to it. The library found the marks of 0.5 mm, and a tilt of 7 degrees. The distance between the pins of the board is known: 2.54 mm. With only the scale of the best row of marks, the photo shows 2.45 mm, an error of almost 4 %. After the correction of the angle, it shows 2.52 to 2.55 mm, an error of less than 1 %.

In the same photo, the edges did not give the full outline of the board. The search in a frame found the closed outline and the five holes. Four different frames around the board gave a length from 20.46 to 20.54 mm, and a width from 13.34 to 13.37 mm. We do not know the real size of this board. The type of the corners (round or cut) was not the same in all four frames. A frame that also contained a part of the ruler gave an incorrect outline.

## Limits

- The outline of a part needs a frame that is near the part and contains no other object. The color of the part must be different from the background. The app shows the result, and the user can move, add and remove corners.
- The outline is at the height of the plane. The side of a thick part is also visible in a photo from an angle, and it makes the outline larger.
- A space between two marks must have three pixels or more. The app makes a large photo smaller, to 2048 pixels. Thus the photo must show less than approximately 600 mm of a millimetre ruler.
- The library did not always tell sixteenths and eighths of an inch apart. Then `sure` is less than 0.5, and the app asks the user.
- We calculated 60 new photos with a random position, noise and blur. The camera was up to 34 degrees from vertical. It found the correct scale in 58. In the other two it gave a low `sure`. It fails most frequently if the camera is at a large angle.
- The library does not correct the distortion of the lens. Near the corners of a photo with a wide lens, this error can be more than 1 %. Put the object in the middle.
- The edges become lines, arcs and circles. An ellipse or a free curve becomes some arcs. A line of a drawing has two edges, one on each side.
- `flatten` needs a rectangle on the same plane as the object. A surface above this plane stays too large: see "More planes for one photo" in the user guide.
- Without the focal length in the file, the position of the camera comes only from the perspective. If the camera was almost straight above, it is not exact or not known.

## Speed

We measured these times on a PC with a picture of 2048 x 1536 pixels. A Quest 2 is possibly four times slower. The display does not wait.

| Operation | Time |
|---|---|
| Edges | 0.05 s |
| Ruler | 0.3 s |
| View from above | 0.04 s |
| Outline and holes of a part | 0.2 s |
| Snap, 950 edges | 0.08 ms |
