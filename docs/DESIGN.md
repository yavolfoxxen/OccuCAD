# Design

This document tells how OccuCAD works, and why. `INTERFACE.md` has the commands. `FILE_FORMAT.md` has the format of the saved files.

## Parts

```
app/vr  (GDScript)  ---+
app/voice (GDScript) --+--> VrCad node (gdext/) --> Session (core/)
app/main.gd            |                              |-- expr:    expressions and variables
                                                      |-- sketch:  geometry, planegcs solver, snap
                                                      |-- kernel:  OpenCASCADE solids and meshes
                                                      +-- session: document, commands, undo, history
```

`core/` does not use Godot. Thus the tests can run on a PC in approximately two minutes.

The point cloud module (`cloud/`, `app/cloud/`) is a separate library with its own node and its own undo steps. [Point clouds](POINT_CLOUDS.md) describes it.

The sculpt module (`sculpt/`, `app/sculpt/`) is also a separate library with its own node. [Sculptures](SCULPTING.md) describes it.

The photo module (`photo/`, `app/photo/`) measures in photos. It is also a separate library with its own node. [Photos](PHOTOS.md) describes it.

The strength module (`strength/`, `app/strength/`) calculates stress. It is a separate library with its own node. [Strength calculation](STRENGTH.md) describes it.

The mesh library (`mesh/`, `app/mesh/`) has the tools for points, edges and faces. It does not use Godot or OpenCASCADE. The core uses it for the feature `mesh`, and the node `VrMesh` uses it for the display. [Mesh editing](MESH_EDITING.md) describes it.

### Files of the session

Each file in `core/src/` has one function group. The session has these files:

| File | Content |
|---|---|
| `session.h` | The document and the class `Session`. All other code uses only this file. |
| `session.cpp` | The threads, the undo steps, and the general commands |
| `document.cpp` | The version of the file, and how the core reads and writes it |
| `evaluate.cpp` | `Evaluator`: it calculates the solids from the features |
| `own_copy.h`, `own_copy.cpp` | The copies of the solids for the main thread |
| `line_pattern.h`, `line_pattern.cpp` | The positions of the copies in a line pattern with one or two directions |
| `measures.h`, `measures.cpp` | Measurements, kept measurements and kept views |
| `keep_data.h`, `keep_data.cpp` | The data of the solids before a feature, because OpenCASCADE changes it |
| `inserted.cpp` | A saved part in the open part |
| `screws.cpp` | The sizes of screws, nuts and bolts |
| `cmd_sketch.cpp` | The commands `sketch.*` |
| `cmd_feature.cpp` | The commands `feature.*`, and the checks of a feature |
| `cmd_table.cpp` | The commands for the print plate, the joints and the sculptures |
| `pictures.cpp` | The pictures on the sketches |
| `state.cpp` | The state for the interface, and the search for the place where the user points |
| `session_util.h`, `session_util.cpp` | The functions and the tables that two or more of these files use. Only these files include it. |

To add a feature:

1. Put its geometry in a new file, for example `core/src/lid.cpp`. Put the declaration in `kernel.h`. This file does not know the document.
2. Add its type to the tables in `session_util.h`. Each table has one line for each type, so two new features cause no conflict.
3. Add its calculation in `evaluate.cpp` and its checks in `cmd_feature.cpp`.
4. If an older app cannot open the new data, add it to the tables of the file version in `document.cpp`.

## Decisions

| Decision | Reason |
|---|---|
| Native app, no web page | Decision of the project owner |
| Godot, not Unity or Unreal | Free and open source. It can build the APK without a window. The app is small. |
| Compatibility renderer | It is the safest choice for the Quest 2 graphics processor. We did not compare the speed in a headset. |
| C++ for the core | planegcs and OpenCASCADE are C++ libraries. |
| planegcs and OpenCASCADE, not all of FreeCAD | The other FreeCAD code depends on Qt and Python. |
| Commands are JSON data | One interface for the app, the tests and the random test |
| Point clouds are not in the document | One undo step is a copy of the document, and a scan has millions of points. An error in the cloud library cannot change the CAD core. |
| Sculptures are in the document | Without the clay, a part is not complete. All copies of the document share the data of a sculpture, so an undo step needs no more memory. |
| One undo step is a copy of the document | A document is small. Solids are not in it, because the core can calculate them again. |

## Digital clay

| Decision | Reason |
|---|---|
| A grid of distances, not a mesh with triangles | The user can add clay, make a hole or join two shapes, and the surface is always closed. With triangles, long pulls make bad triangles, and a new shape needs a new mesh. A grid needs more memory for small details. |
| Only blocks near the surface, with 16-bit values | The memory increases with the surface, not with the volume. |
| A block does not change after it is made | A stroke makes new blocks. Thus an undo step keeps only the old blocks. |
| One thread for each sculpture | The display never waits for the clay. |
| A tree of areas with five levels for the display | A headset with too many triangles shows only 10 frames per second, and the step from 70 to 10 is sudden. All levels come from the same grid, and the higher ones extend over the next area. Thus there are no openings between the areas. |
| The library makes triangles only for the areas that the app shows | The triangles of very large clay use more memory than the grid: with 25 million of them, the app used 2.2 GB in the headset. |
| Levels 3 and 4 use a second grid with each fourth value and correct distances | The first grid has distances only up to 4 steps. With larger steps between the values, the surface would have stairs. |
| The app halves the resolution when the memory for the clay is full | The user can continue to work and can always save. An error at this time would lose the last strokes. |
| Solids and clay stay separate until the export | The user can change a size or the clay at any time. |
| The final combination uses triangles, not the grid | The grid makes sharp edges round. With triangles, the edges and the flat faces of the solids stay exact. |
| The mask is a second grid with one byte for each value, and only near the surface | It uses half of the memory of the clay, and most clay has no mask. For a value far from the surface, the protection is the same as at the nearest surface. Thus a large brush leaves no clay above a protected area. |
| "Pose" moves the triangles of the surface and then calculates the grid again | The parts can overlap, and the protected part stays exact. A movement of the grid values can fold them. |
| "Repeat around an axis" puts near places together in one box, or changes them one after the other if the box is too large | One box gives an exactly equal result, but its size can be much larger than the brush. |
| The paint is a grid with half of the resolution, near the surface | A color for each grid value needs 8 times the memory. A picture on the triangles is not possible, because the triangles are new after each change. |
| A stamp is a mesh that the library adds to the clay, not a grid of its own | It has the full resolution of the clay in each size and direction. |
| The grid always has the full clay. The empty space is only a thickness and a list of openings | The empty space follows each change of the surface, and the user can fill the clay again. The app calculates the empty space for a view and for a file. |
| The empty space uses the distance to the corners of the surface | The grid has distances only up to 4 steps. A wall can have more steps. |
| Manifold for the combination, not OpenCASCADE | OpenCASCADE is much too slow for 100 000 faces. Manifold always gives a closed surface. |
| Manifold is only in the library of the sculptures | Its license is Apache-2.0. OpenCASCADE has the LGPL 2.1 only. See [LICENSE_RULES.md](research/LICENSE_RULES.md). |

## Meshes

| Decision | Reason |
|---|---|
| A mesh is a feature of the part, not a separate object | It has a position in the history and the same undo steps. It can join, cut and intersect the other solids, and STEP files contain it. |
| Faces can have more than four corners | Tools such as "Inset" and "Loop cut" need the faces that the user sees, not triangles. |
| The core makes an exact solid from the mesh | Round holes and fillets of the other features stay exact. The time increases with the number of triangles, so the limit is 20 000. |
| Each change sends the full mesh to the core | The meshes are small, and an undo step then needs no special code. |
| An open mesh stays in the part, with an error | The user must be able to remove a face and close the hole later. |
| "Change into a mesh" replaces the solid with a feature | The first solid stays in the history. The user can go back to it. |
| Our own code for the tools | The code of Blender has the license GPL, so we cannot copy it into this app. We used only the known ideas and published methods (Catmull-Clark, edge collapse). |

## Inserted parts

| Decision | Reason |
|---|---|
| The import keeps the full saved part, not a link to its file | The user can move or delete the file, and the part is still complete. "Read again" gets a newer file. |
| The saved part has its own variables | Equal names are normal, for example `width`. In one list, a name would have two values. |
| `set` has only the changed values | "Read again" can then give a newer value to each variable that the user did not change. |
| `Inserted` in `session.h` has its own `Evaluator` | It calculates only the features that a new value changes. It also keeps the last 8 solids, so an undo needs no time. |
| Features in an inserted part obey the stop rules of the feature that contains them | If not, five levels could each need 120 seconds. |
| A maximum of 5 levels, examined when the app reads the file | A part can contain itself through a changed file. |

The idea is from "copy on change" of `App::Link` in FreeCAD. The code is our own.

## Calculation of the solids

1. A command changes the document on the main thread.
2. `Session::submit` gives a copy to the worker thread.
3. `Evaluator::run` goes through the features in order. It keeps the result of each feature.
4. Each feature has a key: its data with all values calculated. If the key is the same as before, the evaluator uses the old result. After a different key, it can also reuse a solid, boolean or body operation when its inputs are the same. It calculates features with automatic body selection and patterns again.
5. If a newer document arrives, the evaluator stops and starts with that one. It also stops during a feature (`stop.h`).
6. If a feature has an error, the evaluator keeps the bodies from before it and continues.

**Sweep with a twist, and closed paths that are not flat.** OpenCASCADE can turn a shape to a second line (`SetMode` with a guide). `railOf` calculates 100 positions for each curve. The direction to the side turns only as much as the path does, and then the twist is added. `twistLine` puts the second line through these positions, near to the path. We use the mode without equal lengths (`CurvilinearEquivalence` = false), because the other mode inclines the shape, and the volume was up to 14 % too small.
On a closed path that is not flat, the side has a different direction after one turn. OpenCASCADE then gives an error. `railOf` divides this angle along the path. `sweep` makes two halves, which start at the shape, and connects them.
OpenCASCADE gives no error if the shape folds into itself. `foldsAlong` finds this for a flat path. `foldsOn` does it for each other movement: each point of the shape must always move to the front side.

**Pattern that fills a face.** `fill.cpp` makes flat shapes, and one extrusion and one boolean cut them all. A pattern of features needs one boolean for each row. For a cut in a flat face or a cylinder, the shapes always have a wall between them. Thus `boolean()` gets them as one object (`apart`), and OpenCASCADE does not calculate the intersections between them (#419). The volumes were the same for 329 random patterns. On a cone, the shapes can touch. And with one object, a join gives an incorrect result. To find the full shapes, we measure the distance between each shape and the edges of the face with our own calculation in 2D. OpenCASCADE is only necessary for the shapes that the border cuts. The border comes from `inset.cpp` (see "smaller outline" below).
On a PC, 331 shapes through a plate need 4.6 s. Almost all of this time is the boolean. We estimate five times more on the headset. A grip on a cylinder is not possible now.

**Pipe.** `pipe.cpp` makes the path: lines with arcs, or one interpolated curve. Thus the error can give the number of the point that is not correct. `MakePipeShell` with round corners of OpenCASCADE does not tell this. Each point is an item of `way`. A point on a solid is a signature of a corner or of a round edge. Thus it follows the solid. `Tool.line` keeps the path of the pipe for a later sweep or a path pattern.

**Stop of a slow feature.** `Stop` in `stop.h` has the rules for one feature: a newer document, 120 seconds, or 1500 MB more memory than before the feature. The evaluator puts it in `stopNow()` for its thread. `Progress` gives it to OpenCASCADE, which asks `UserBreak` many times during a boolean operation, a shell, "Remove faces" and a mesh. Give `Progress::range()` to each new call of this type. After a stop, a function of OpenCASCADE can return a result that looks correct. Thus the evaluator looks at `Stop::why()` after each feature and does not use such a result. OpenCASCADE does not ask during a fillet, a sweep or `UnifySameDomain`. There, the stop comes at the start of the next operation.
After a stop during a mesh, a face can have triangles that do not agree with its edges. The next mesh of the solid then had small gaps. Thus `tessellate` removes the triangles after a stop.

The worker thread and the threads of OpenCASCADE have a low priority. Thus the frame rate has priority on the headset.

## Speed

The commands and `get_state()` operate on the main thread, between two frames. These rules keep them fast:

- **A sketch does not change after it is made.** A change makes a new `Sketch`. Thus the pointer tells if kept data is correct: the solver result, and the JSON of the sketch in `Session::state`. The app gets the same data for a sketch that did not change.
- **Solver results of earlier versions.** `Session` keeps the solver results of the last 8 sketch versions. Thus undo and redo do not solve the sketch again.
- **Groups in the solver.** The time of the solver increases with the third power of the number of values. `Sketch::solve` divides the sketch into parts that have no common constraint. `solveGroup` solves small groups of these parts.
- **Equal values are one unknown.** Most constraints only tell that two values are equal: connected points, horizontal and vertical lines, equal circles. In a group with 80 or more values, `Sketch::Shared` gives such values one common unknown, if they are already equal at the start. The constraint is then not necessary, and the rank stays exact. 300 equal circles need 1 ms and not 127 ms. If a constraint is redundant or in conflict, the full examination does the work again, because it must tell which constraint is wrong.
- **Fewer steps in the test for redundant constraints for a large group.** `planegcs` solves the group again for this test, with a maximum of 100 steps. One step for 700 values is 40 ms. `solveGroup` decreases the maximum for a group with more than 215 values. If the steps are not sufficient, the solver reports a conflict and the command has no effect.
- **Fewer steps for a large group without a solution.** `planegcs` tries three methods, each with a maximum of 100 steps. If a large group has a solution, the first method usually finds it in less than 10 steps. If not, 100 steps of two methods were 10 seconds for a sketch with 200 curves. `solveValues` now permits 20 steps or more, as a function of the size. In `GCS.cpp`, the second method uses a Cholesky decomposition (a sparse one from 60 unknowns), because its matrix is symmetric and positive definite. The results are the same.
- **The sparse method during a drag.** `planegcs` examines each group with a dense matrix (rank, redundant constraints). The sparse method is 3 times quicker for 300 values, but FreeCAD found incorrect ranks with it for some sketches. During a live drag the constraints do not change. Thus `Sketch::solve` uses the sparse method and compares its result with the last result of the dense method. If they are different, the dense method does the work again.
- **Sparse matrices in the solver.** Most values in the matrix of a sketch are zero. `third_party/shims/sparse_pivot.h` makes the two decompositions with full pivoting, and changes only the columns that are not zero. The pivots are the same as in Eigen. `sparse_step.h` calculates one step of a pull from 60 unknowns. It solves `A A^T` with a sparse Cholesky decomposition. It first gives each row of `A` the length 1, because lengths and angles have very different sizes. If the constraints are almost dependent, `qp_eq` of planegcs does the work. In a plate with 40 slots, one step of a pull needed 2.4 s on a PC, and now 0.07 s.
- **A time limit for a live pull.** After 0.25 s (`Sketch::liveSeconds`), the solver goes to the nearest position that fulfils all constraints. If that position is not nearer to the hand, the sketch stays. The next pull continues from there. The time is the time of the thread, so other programs do not change the result. The examination of the constraints has no limit. It needs 0.4 s for 1100 values on a PC.
- **The last results of the solver.** `SolveMemory` in `solve_memory.h` keeps the last 24 results of `solveGroup`. The key contains all data that the solver reads. Thus a change of one curve does not calculate the other groups again. It is not for a pull.
- **A limit for one step.** An offset or a mirror copy of hundreds of curves can connect them all. Then the matrix is almost full, and no sequence of its columns helps. 2000 equations need some seconds on a PC, and 4000 need minutes. `Sketch::mostEquations` makes these commands fail above 2000.
- **Derivatives only for the values of a constraint.** planegcs asked each constraint for its derivative for each value of the sketch. Now it asks only for the values that the constraint uses.
- **No thread for a small sketch.** `planegcs` starts a thread for each calculation. On a processor with much work, the wait for this thread was 14 ms. `third_party/shims/small_qr.h` prevents this.
- **Small steps after a turn.** A dimension has no side. Thus a large change of its value can put a line on the other side. After each calculation without a drag, `Sketch::solve` compares the direction of each line and the side of each corner with the start. If one turned, it goes back and changes the dimensions in smaller steps. The first value of each dimension comes from the geometry. If no path is without a turn, the direct result stays. A large sketch gets fewer steps. A line can turn if its length goes through zero.
- **A model edge that moves.** The sketch gets the new position of its copied edges in `Sketch::solve`. Each distance and each tangent line keeps the side that it had before. If an arc or a line turns over, the edges also move in small steps.
- **Copies of a round pattern.** One `rotated` constraint gives the full position of a copy. If a copy has no other constraint, the solver does not get it: the core turns the initial curve. A pattern with 48 copies thus needs less than 1 ms.
- **Constraints that can be redundant.** A tool puts them in a list (`Sketch::Wish`). `Sketch::addWishes` adds only those that remove a free movement. First, it tries all of them together. If some are redundant and there are more than 8, `independent` in `sketch.cpp` finds the good ones with one calculation (method of Gram and Schmidt). The solver then examines the result. If the result is not correct, the older search in many steps does the work.
- **Trim on a curve that has copies.** The full curve becomes a guide line and keeps all constraints. The parts that stay are on this line. Thus the copies do not open.
- **No test for a closed shape during a drag.** This test is slower than the solver. The core does it after the drag.
- **The test for a closed shape runs only when it is necessary.** If a curve has a free end, the sketch is open, and the core does not make a face. If the curves and their joins did not change (a new dimension, for example), the core keeps the last result.
- **One plane for all faces of a sketch.** Each edge keeps its 2D curve on this plane. If not, OpenCASCADE calculates that curve again for each test.
- **Loops over many triangles or edges are in C++**, not in GDScript.
- **The sketch view keeps the marks of a constraint that did not change.** `load_sketch` compares each curve and each point with the last data. A dimension also changes if it must go to the other side of the sketch. `run_random_test.gd` compares the kept marks with the marks of a new view.
- **The sketch view keeps the triangles of a curve that did not change.** The line width is part of this test. Thus `sketch_editor.gd` gives the same width until the correct width is 15 % different.
- **The key of a sketch for the worker thread.** The worker makes the key text of a sketch one time for each sketch pointer.
- **The solids of a result are copies.** OpenCASCADE changes the edges of a solid that it only reads: the calculation of triangles adds data to each edge. The steps of a part use the same edges. Thus the worker changed a solid while the main thread read it. Rarely, the app stopped. Now the evaluator keeps its solids, and a `Result` has copies with their own faces and edges (`own_copy.cpp`). The copies share the curves, the surfaces and the finished triangles, and a face that did not change keeps its copy. A part with 3400 faces, edges and points needs 1 to 4 ms and 2 MB on a PC. Code of the main thread that makes triangles uses `ownEdges()`.
- **The worker thread prepares the pointer search.** It makes a tree of boxes around the triangles of each solid (`core/src/pick.cpp`). `pick_ray` uses this tree. Before, the main thread made a `TriangleMesh` for each new solid, and the picture stopped for that time.
- **No Delabella method for the triangles.** On a PC, this method of OpenCASCADE uses a third of the time of the default method. But it calculates with `long double`. An ARM64 processor has no such numbers, so software calculates them, and that is slow. Also, the method stopped the app on ARM64 for a box with changed fillets. Thus `tessellate` uses the default method. A measurement on a PC is not sufficient for such a change: run the ARM tests also.
- **Flat faces get their triangles from the "ear" method.** Most faces of a part are flat, and OpenCASCADE needs most of its time for flat faces with many holes. `tessellate` gives all other faces to OpenCASCADE first. Then it takes the points of each edge from those triangles, and `earcut.hpp` makes the triangles of each flat face. This method calculates with `double`, thus it is safe on ARM64. It ignores a point on a straight line between its neighbours. `flatTriangles` puts these points back, because the adjacent face uses them. If the triangles do not fill the face, `tessellate` uses only OpenCASCADE for the full solid. The test `flat faces` compares the two methods. The points of an edge never come from a flat face: it can still have the triangles of an earlier, rougher mesh, and the export would then have a hole.
- **Lines inside a face get no triangles.** If a hole only touches a plane, the face of the hole keeps a line inside it. OpenCASCADE then makes no triangles for this face, and the other edges get hundreds of points. `withoutInnerLines()` removes the line for the triangles only. The solid keeps it.
- **Many solids that touch are joined in groups.** OpenCASCADE keeps the data of each pair of solids that touch until the end of the full operation. That is 6 MB for two boxes with round edges, and a pattern of 100 such copies needed 660 MB. `joinNear` in `kernel.cpp` joins the tools in groups of 32 first, and then the memory maximum is 260 MB. Groups of 8 need less memory, but three times the time.
- **Less work for the faces that a boolean does not change.** For a plate with 200 faces, OpenCASCADE needed 5 ms to find the intersections, but 120 ms to make the result. `occt-quick-boolean.patch` changes three steps. The test if a point is in a solid prepares a face only at its first use. The test if a solid is turned inside out examines only the faces whose box meets the line. The correction of the tolerances ignores the source faces. The result is the same, and the full boolean needs 82 ms in place of 146.
- **Exact curves in place of a search.** A gear has many curved sides, and OpenCASCADE needed most of its time for them. Two patches change this. `occt-quick-curves.patch`: if a plane cuts an extruded spline, and the profile is parallel to the plane, the result is the moved profile. OpenCASCADE followed the curve in small steps and then made a new spline. The same patch stops the search for the largest distance between two curves when it is less than 3e-8 mm. The smallest tolerance is 1e-7 mm. `occt-empty-shape.patch` also changes `CurveOnPlane`: the projection of a line or a spline on a flat face only changes its points. A part with a gear needs approximately 45 % less time, and other parts 14 % less. The volumes of 360 parts are the same.
- **A long edge beside a surface.** To find if an edge touches a surface, OpenCASCADE examined it in steps of 0.0001 mm. An edge of some kilometers, which "Shell" can make, needed up to 2,000,000,000 steps. `occt-long-edge.patch` permits a maximum of 100,000 steps.
- **Search for the solid that touches a new feature.** The exact distance between two threads can need some minutes. Thus `contact.cpp` first looks for a corner of one solid in the other one. Then the triangles show which faces are near each other, and only these get the exact calculation. Solids with simple faces use the exact calculation immediately.
- **Cones with a useful length.** For "Shell", OpenCASCADE makes each face larger and then cuts it with the other faces. It made a cone 10 km long, and the search on this cone could need some minutes. `occt-short-cones.patch` adds a maximum of 10 times the size of the solid to a cone or a cylinder. The slowest case changed from 271 s to 0.3 s on a PC. 1236 shells of random parts kept the same volume. The patch also stops this step when the user selects "Undo".
- **The search for a solid that cuts itself examines only the new faces.** `needClean` compares the surface and the border of each face with those before the operation, because "Remove faces" makes all faces again. Then it examines only the new faces and the faces that they can touch.
- **One command for the features of all faces.** `face_features` goes through the history one time. `face_info` for each face was slow for a solid with many faces.
- **One body in memory for the search for faces and edges.** `refs.cpp` keeps the data of the last body of each thread. Many calls for one body read its faces and edges one time.
- **Few draw calls.** Each mesh and each text (`Label3D`: two) is one more command for the graphics processor in each frame. Thus one mesh has the edges of all visible solids (`bodies_edges`), and one mesh has all icons and all texts of the dimensions in a sketch. `sketch_view.gd` puts each new character into the picture that also has the icons.
- **New lines only after a change of the size.** The width of the lines depends on the size of the view. `ViewControl.other_width()` permits a larger difference while the size changes. After that, `part_editor.gd` makes the lines of one sketch in each frame.
- **Shaders at the start.** A graphics driver compiles a shader at its first use, and the picture stops. `Shaders.warm()` draws each special material one time, too small to see, in the first frames. The list contains the clay shaders, the solids with their edges, the controller materials, a text and a small panel. It also contains the picture for the Files panel. Use a mesh with the same data as the real one, because some drivers compile again for different data. On a PC without a graphics processor, the longest frame at the start of a sculpture decreased from 430 ms to 50 ms.

`core_bench` and `run_bench.gd` measure the speed on a PC. `frame_times.gd` shows the times in the headset. Refer to `docs/BUILD.md`.

## References to faces and edges

OpenCASCADE numbers change when the model changes. FreeCAD calls this the "topological naming problem".

The core keeps the data of each selected face and edge (`EdgeSig`): number, type, direction, center, size, and position in the box of the body. `core/src/refs.cpp` finds the item again in this order:

1. The same item: nothing changed.
2. The same item in the comparison of the old and the new solid (see "Comparison of two solids" below).
3. The same number, if the numbers of faces and edges did not change, and the type and the direction agree. This is usual after a size change.
4. An item on the same line, circle, plane or cylinder. This is usual after a new feature.
5. An item at the same place in the box of the body, for example the top edge.

If the round face of a pattern axis is lost, the core uses a different cylinder with the same axis. A sketch on a round face and "Wrap" do the same, but only with the same radius. If the radius changed, the comparison of the two solids gives the new radius from the other faces of the old cylinder.

The axis of a joint and the print side of a solid use the same search, at the end of each calculation.

If the core does not find an item, the feature shows an error. After each calculation, the core keeps the new data (`now`). Thus it compares each change only with the state immediately before it.

**Comparison of two solids.** `track.cpp` uses the full solids, because the data of one edge is not sufficient after two changes together. For each feature, the evaluator keeps the solids before it in the last three correct calculations (`past_`). If the two solids have the same numbers and the same neighbors, each face keeps its number. If not, each pair of faces gets a value for its likeness: surface, position, size, and then the likeness of the neighbors. A face goes to the face with the highest value only if the second value is clearly lower. An edge is between two faces, and the faces at its ends show the correct one. If the result is not certain, steps 3 to 5 operate. The core also keeps which item became which in these calculations (`Track::Link`). If a feature is hidden and then shown, the solid is the same as an older one. Then each reference gets the item that it had there. The numbers of the faces can be different in the same solid, for example after "Shell". A comparison cannot find it, if one face became two again. A file does not contain the old solids. This is not a problem, because the part is calculated after it opens. An inserted part with changed sizes uses this comparison only if a feature has an error without it. Thus a part from an older version does not change. To measure the curved faces is the slowest step. Thus the comparison measures the faces on all processor cores, and the core keeps the values of each face that does not change. Then the neighbors show if two faces have each other's partner, for example if a block now has the old height of the plate. If a step now has the old height of the top, the top goes to the new top. At the end, a face without a partner gets the only possible face that moved along one axis.

A `transform` or a `place` can turn a solid, and then no item has its old direction. So the core also keeps the movement of each solid in `now`. Before the search, it moves the old data by the difference between the old and the new movement. The search for the feature that made a face goes in the opposite direction: it moves the solid back.

**Walls.** `thinFace()` in `kernel.cpp` makes the two lines beside the sketch line, and closes the ends. It does not use the offset functions of OpenCASCADE, because the side of an open line is not certain there. Each curve moves alone. An outer corner stays sharp, up to a limit for a very sharp angle. At an inner corner, the curves end at their intersection. If there is no intersection, the thickness is too large, and the user gets this error. One operation joins all walls, because one operation for each wall is much slower.

**Ribs.** `rib()` fills the sketch plane from the line in one direction, gives it the thickness, and removes the solid from it. Only the parts at the line stay. If such a part continues to the end of the filled area, the rib does not stop at the solid. Then this direction is not possible.

A sketch can also get a different plane (`sketch.set_plane`). Then the solid that a pad, a revolve or a helix makes from it moves. The core keeps the first plane (`home`), and records the difference as a movement of this solid. Thus the later features find their faces and edges with the same method. This does not operate for a feature that adds to a different solid. There, a later feature shows an error if its edge is gone.

- **Line where the sketch plane cuts a face:** the core keeps the face, not the line. It finds the face again and cuts it again. If a face has more than one line, each copy uses the line that is nearest to its last position.
- **All edges of a face in a sketch (`face_copy.cpp`):** the core keeps the face too. It compares the lines of the sketch with the edges of the face, and adds or removes lines. A line with a dimension or a constraint of the user is not removed: the sketch then shows an error.
- **Solid on a solid (`place`):** each pair of faces or axes uses a part of the free movement: first the direction, then the position. The result is always the same for the same pairs, and no numeric solver is necessary. The core keeps the faces of the moved solid at their new position, because `now` has the movement after the feature.
- **Sketch on a face:** the sketch moves with the plane of the face. It does not move along the plane. If a `transform` moved the solid before the sketch, the sketch goes with the solid.
- **Sketch on the end face of a pad that has a length:** the sketch keeps the pad and the end. No search is necessary.
- **Corner:** the core keeps two edges that end at the corner, and finds them again. Thus a corner needs no search of its own. If two edges have two common ends, the core uses the end that is nearest to the last position. The seam of a cylinder is not a corner, because the user does not see it.
- **Fillet, chamfer, shell, projected edges, a pad up to a face, and the axis or the plane of a pattern** use the search.
- A file from version 0.2.1 or before has less data. The core then uses the number or the nearest edge.

## Quick access to the tools

The wheel has more than 100 tools. Many tools need three steps. We did not move them, because the hand learns a direction, and a different place makes this practice useless. The row "My tools" on the hand panel gives a shorter way. A tool keeps its place in the row until a new tool replaces it. A row that sorts the tools again after each use moves the buttons, and the user must then read them each time.

The wheel does not hide the tools that cannot start. It shows them dim and tells the reason. A tool that is not there teaches nothing.

## Automatic constraints

Each snap hit gives a possible constraint. The core adds it, runs the solver, and removes it if it is not necessary or if it causes a conflict.

A tangent line that ends on a curve uses the angle at the common point. The usual tangent constraint is not stable there, because its derivative is zero. FreeCAD uses the same method.

## Reference dimensions

A reference dimension has no expression, and the solver ignores it. The core calculates its value from the geometry after each solve. A name gives this value to later sketches and features only. The evaluator and the session go through the history in its sequence and add the names of each sketch after it. Thus a loop is not possible, and each sketch is solved one time. We did not make the names available to variables, because the core calculates all variables before the history.

## Chamfer at a cone

OpenCASCADE cannot make a chamfer at a cone if the circle of the edge goes in the opposite direction to the cone. Each round pad that becomes wider has such circles. If a chamfer fails, `turnedRims()` turns these circles, and the core tries it again. Thus no correct part changes.

A fillet with two radii (`two_radii.cpp`) sets the radius at the two ends of each chain. OpenCASCADE then uses a smooth curve between them (3t² − 2t³). Its function for a straight change of the radius has no effect. `sides` keeps the direction from the first end to the second one, because the numbers of the edges can change.

Known limit: at a sharp edge of a cone, OpenCASCADE makes a chamfer with two sizes incorrect, if one size is much smaller. Example: 1 mm and 0.6 mm at an edge of 50 degrees.

## Pattern along a path

**Rows and copies that are left out.** `line_pattern.cpp` calculates the positions of a line pattern. The copies of the two directions are one list, and the evaluator joins them in one step. 400 holes need approximately 1 s, a little less than a pattern of a pattern. `skip` has the numbers of steps from the source, not the position in the list. Thus a copy stays out when `count` or `both` changes.

A path is flat, because it is one sketch. Thus the direction of the path and the normal of the sketch give a full position for each copy, and the copies do not twist. Each copy keeps its position relative to the path, so the source does not have to be on the path. At a corner, the copy uses the direction after the corner.

The start is the end that is nearest to the source, not the first point that the user drew. The user does not have to know the direction of the path.

## Pull a face

The core does not have a table that tells which size moves which face. `faceHandle` changes each size of the feature a little, calculates only this feature again, and measures how far the face moves. Thus new feature types operate without more code.

For the sketch of a pad or a revolve, the core does not calculate the solid. It finds the curve that makes the face, and solves the sketch again with each dimension changed. If more than one dimension moves the curve, the core uses the one that moves the smallest number of other curves.

## Scale a solid

With one factor, the core uses a normal transformation (`gp_Trsf`). All faces keep their type, and the core treats the scale as a movement of the solid. Thus later features find their faces again.

With different factors, OpenCASCADE makes splines from all faces and edges (`BRepBuilderAPI_GTransform`). `core/src/scale.cpp` then makes the planes and the straight edges again, because a sketch or a hole needs a real plane. The numbers of the faces stay the same. This function stopped the app for a solid that has a triangle mesh on a spline face: OpenCASCADE 7.9.3 then makes a face without a surface. Thus the core uses a copy without meshes.

## Pins between two sides

`core/src/pins.cpp` makes each pin and its hole as two simple shapes with different sizes. The test if a place has sufficient material is slow beside a helix. Thus triangles of a copy give the answer for a point that is 0.15 mm or more from the surface. An offset of a finished pin is not necessary. The pins are a feature of their own, not fields of the split: loose pins are a new solid and need an id, and the user can hide or delete the pins without a change of the split.

The evaluator keeps the plane of each flat split and the solid before it (`Cut`). Thus the cut face does not change if later features change the two sides. If a side moved after the split, the core moves it back, adds the pins, and moves it again.

Before the booleans, the core examines points around each hole. This gives a clear error for a hole that comes out of the solid. A very small opening between these points, for example a thin cross hole, can stay undetected.

## Printed hinge

`core/src/hinge.cpp` puts cones with sides of 45 degrees between the round parts. A printer makes this angle without support, and the cones hold the parts in all directions. The space between two cones is the gap at a right angle to their sides, so the play is equal in all directions.

The axis is exactly on the edge. Thus two solids with outer corners at this edge turn by 180 degrees and do not touch. The tests turn the solids and measure the overlap.

## Examine the fit

`core/src/fit.cpp` has its own thread, because an overlap of large solids can take many seconds, and the thread for the features must stay free. OpenCASCADE calculates the overlap (`BRepAlgoAPI_Common`). An average thickness of less than 0.0002 mm comes from tolerances, and is a touch.

For the gap, the core makes fine triangles of the two solids and divides large triangles until each part is near or far. An exact distance (`BRepExtrema_DistShapeShape`) for each place is too slow. The core uses it one time for each pair, only for the number in the list.

## Find thin walls

`core/src/thin.cpp` sends a ray from the centre of each triangle into the object. The ray stops at the first face where it goes out. The length is the thickness of the wall. The idea is from the 3D Print Toolbox of Blender, but we did not read or copy its code.

- **Large triangles** are divided, because a thin place can be below only a part of a face. A piece has a side of half the limit or more. An object gets approximately 150,000 pieces or less. Thus a thin place in a large part can be smaller than a piece. In a box of 200 x 200 x 50 mm, a piece has a side of approximately 1.5 mm.
- **Smaller pieces** are necessary if the opposite face is inclined and the thickness is near the limit, or near the smallest wall until now.
- **Sharp edges:** near each edge, the distance between the two faces goes to zero. The limit is an angle of 30 degrees between the faces. A chamfer of 45 degrees or the thread of a screw (60 degrees) is thus not an error, but the point of a needle is. At 30 degrees and a limit of 0.8 mm, a red line can be at most 1.4 mm wide.
- A rough surface can have opposite triangles with a larger angle. The colors then have small holes, but the other triangles show the wall.

## Strength calculation

**A grid, and no mesh that follows the surface.** `strength/src/grid.cpp` divides the box of the solid into equal cells. Rays find how full each eighth of a cell is. This operates with each closed solid, needs little time, and cannot fail on small faces. The cells agree with the sides of the box, so flat sides of a box are exact. The disadvantage: a thin wall that is not parallel to the axes is too stiff if it has less than 3 cells. `wall` tells this.

**The cell** has 8 corners and 9 more values (incompatible modes). Without them, a beam with few cells is much too stiff. A cell that is not full uses only the full part. The empty part has 0.1 % of the stiffness, or a corner could be free. The mean of the added strains must be zero, or a constant stress is not exact.

**Speed.** All times are for a PC with 2 threads:

| Method | Result |
|---|---|
| Coarser grids remove the slow errors (multigrid). The coarser grids also have rotations, or thin walls could not bend in them. | Inclined plate of 100 x 80 x 3 mm with 41,000 cells: 10 steps and 0.5 s. With the usual method (conjugate gradients with only the diagonal blocks): 2901 steps and 15 s. |
| Each grid starts with the result of the grid before it. | 2 steps and not 4 for a block. The user also sees a first result quickly. |
| Equal cells have one matrix. | 80 MB for 251,000 cells of a block. A thin ball has few equal cells: 577 MB for 328,000 cells. |
| Only half of each matrix is in the memory. | Approximately 40 % less memory for the thin ball |
| A new size of one force, or a new strength, needs no new calculation. | The result is in proportion to the force. |
| The calculation stops if a finer grid changes the result by less than 2 %. | |

Each grid has 8 times more cells than the one before it. `strength_node.cpp` makes the last grid less fine if the estimated memory is more than 400 MB.

**Rounding errors.** The matrices have 32 bits. Their rounding errors are as weak springs to the ground. A beam of 400 x 4 x 4 mm was then 40 times too stiff. Thus `Solver::exact()` removes the movement and the rotation of each cell before the multiplication, and the sum of the forces after it. Do not remove this step.

**Stress.** In the middle of the material of a cell, the stress is the most exact. Each place on the surface uses a linear function through the middles of the adjacent cells. If a wall has only one layer of cells, the function uses the bend of the cell itself.

## Examine a boolean

If many faces are at the same place, OpenCASCADE can leave single faces or closed shells without a volume in the result. In a closed solid, each edge is two times in the faces. `withoutLoose()` removes the faces that do not obey this rule, and the shells without a volume (#401).

## Subtract with a gap

`withGap` in `core/src/gap.cpp` makes the second solid larger. It uses the offset of OpenCASCADE (`BRepOffset`). First it continues the faces until they touch. If that does not work, it puts round faces at the edges. OpenCASCADE can give an incorrect result without an error, so the app measures the distance to the initial solid. If no result is correct, the app moves the points of a mesh, and the space has flat triangles. For more than 150 faces or 12 free curved faces, only 9 of 85 exact calculations operated, and some needed more than 40 s. Thus the app uses the mesh immediately there (#405).

`openWay` makes the space that the solid goes through when it moves in one direction. It divides round faces at their outline, extends each face that looks in this direction, and joins the results. The second method uses triangles.

The field has the name `clearance`, because `gap` is the distance before a face in a pad or a pocket. The idea is from the "Offset" feature of FreeCAD. The code is our own.

## Remove and move faces

`core/src/direct.cpp` changes a solid without its history. `BRepAlgoAPI_Defeaturing` of OpenCASCADE removes faces. FreeCAD uses the same function, but we did not copy its code. It cannot make one side of a thread longer: it calculates for minutes and then gives an error. Thus `threadAt()` finds all faces that turn around the same axis with the same pitch, and the app removes them together, which is quick. A face that touches a thread gives an error immediately. An inclined line of a wrapped shape also makes a screw surface. Thus one side must turn more than 60 degrees, or it is not a thread (#399).

OpenCASCADE can also move single faces (`BRepOffset_MakeOffset`). But in our tests it failed for each solid that has a round edge, and one time it gave an incorrect solid without an error. Thus the core tries these methods in this order:

1. **Slide.** The adjacent faces are parallel to the movement, or they are round edges and move too. The faces then go through a space, and the core adds or cuts this space.
2. **Ring.** A full cylinder between two flat faces gets a new radius.
3. **Enclose.** The core makes the adjacent surfaces much larger. Together with the old face and the new surface, they enclose the space to add or to cut. If more than one space is possible, this method stops.
4. **Offset of OpenCASCADE.** Only for a solid that has no smooth edges.

The core examines each result. An error is better than an incorrect solid.

OpenCASCADE uses the display mesh of a solid in some calculations, for example to find its size. Thus `removeFaces()` uses a copy without a mesh, and the result does not change after you open the part again (#402).

To remove a face, OpenCASCADE makes the adjacent faces much larger and cuts them with each other. Before, two later steps cut all the pieces with each other again, which needed most of the time. `occt-quick-remove.patch` changes this (#370):

- The last step does not calculate the curves between these pieces again. Faces on the same surface are an exception, because they can overlap.
- The step that cuts one face with its old border does not examine its pieces against each other. If the pieces overlap, it uses the full calculation, because the first step then missed an edge. Without this exception, some possible removals gave an error.

A full hole, pocket or raised shape needs no intersection. Its border is an inner border of the face around it, and `withoutShapes()` removes this border. The result is the same as from OpenCASCADE. If the user selects only some faces of the shape, OpenCASCADE is first. The full shape goes only if that gives an error. A quicker sequence is not possible: it changes the result for a chamfer on a raised shape, and thus saved parts. In a random test of 1,186 faces, 55 % of the cases operate, and before 36 %. A shape on the seam of a cylinder has no inner border, so it uses only OpenCASCADE.

For 3222 removals on 130 random solids, no possible case was lost. The time decreased from 1077 to 764 s, and the slowest case from 121 to 25 s. Limit: a case with many adjacent faces can still need more than 10 s. "Undo" stops it. A quick test for faces that cannot go (flat, and the faces around them do not come together) is not safe: 67 of 1,133 such faces can go, because OpenCASCADE can also remove the full shape below the face. To compare the results of the two versions, use many random solids, because a single test does not show a lost case.

OpenCASCADE examines each new solid, and compares each hole of a face with each other hole. On a flat face, `occt-quick-check.patch` skips a pair if the boxes of the two holes do not touch. The results are the same for 20,000 random faces, correct and incorrect ones.

## Helix and thread

`BRepOffsetAPI_MakePipeShell` moves a profile along a helix. Each turn of the helix is a separate edge. With one edge for all turns, OpenCASCADE gives an incorrect solid without an error. The direction of the axis controls the profile, so it does not turn around the helix.

A thread cuts a groove from the solid. The groove is less wide than the pitch, because its turns must not touch. At an open end, the groove continues past the end, so it also cuts a chamfer correctly. The core tests points beside the cylinder to find an open end.

Rarely, OpenCASCADE gives no error and the cut does nothing. We saw this in 10 of 60 bolts and nuts. `cutThread` measures the removed volume. If it is too small, the sweep starts at a different position of the same helix, and this corrects it.

With a gap, each surface of the thread moves into the material by this distance. The groove gets wider and deeper, and the cylinder gets a smaller radius (a hole gets a larger one). With a large gap, the groove would be wider than the pitch. Then the top of the thread becomes lower, so that a small flat face stays.

`core/src/bolt.cpp` makes bolts and nuts. A nut and a bolt are two features, so each one can have its own position and its own changes. The idea of the gap is from the "Hole" feature of FreeCAD. We copied no code.

## A sketch on a round face

`core/src/wrap.cpp` makes each curve of the sketch as a curve in the two parameters of the round face. This change is linear, so the curves stay exact. The same parameters on a second face with a different radius give the top. Ruled faces between the two are the sides.

- The tool goes 0.05 mm past the face. Two faces at the same place make the boolean slower and less safe.
- `volume()` has an error of approximately 1 % of the wrapped shape. The tests thus use a more exact calculation.
- Limits: no shape can go fully around the face, and a ball or a free face is not possible.

`fillRound()` uses the same method for a pattern. It makes the round face flat, and `fillFace()` puts the shapes on it.

- A boolean with many bent sides is slow: 100 openings in a tube needed 13 seconds. Thus a small shape has straight sides, and one boolean with a layer gives the exact depth. This needs 1.5 seconds.
- To the axis, the space between the shapes becomes smaller. Thus the shapes also become smaller when the depth is large.

## Kept measurements

`core/src/measures.cpp` measures on the solids at the end of the history. The evaluator calculates a measurement again only if one of its solids changed.

A size can use the name of a measurement. The evaluator then measures on the solids before that feature. After each later feature, it compares the value. If a feature changes the value, this feature has no effect and shows an error. Thus the value in the size and the value on the screen are always the same, and there can be no loop. A more simple rule, "the solid must not change", also refused a hole in the measured solid.

**The longest distance.** The two farthest points are at the ends of the items in two opposite directions. Thus `farthest()` examines 300 directions first. Then it improves one point at a time on its curve or its surface.

## Construction objects

`core/src/datum.cpp` changes each selected item into a point, a line, a plane, a curve or a surface. The number of items of each type then selects the rule. Thus one tool is sufficient for each kind, and a new rule needs only one line. All rules use formulas. Only positions on free curves and surfaces need a search.

- A selection with more than one result gives all of them in a fixed sequence. `solution` stays correct when a size changes.
- The items use the same references as a fillet or a sketch on a face.
- An error shows when the user makes the object, not later in the calculation.
- A change to a construction solid first writes the present solid into each feature that found it automatically. If not, these features would go to a different solid.
- In a sketch, `extBody` of a guide line can also be the id of a `datum`. `datumGuide()` gives its position. If its type changes, for example from a line to a point, the sketch has an error.
- Limits: no tangent plane to two balls, to a cone or a free face without a point. A construction plane has no angle from a second plane without a line.

## Grid boxes

`core/src/gridbox.cpp` makes each shape from planes, cylinders and cones, because the booleans are then quick and exact. The feet and the edges have the sizes of Gridfinity. The tests put a box in a plate and on a second box, and measure the overlap.

The sharp upper ends of the box and of the plate are 0.25 mm lower than in Gridfinity. A printer cannot make them.

## Gears

`core/src/gear.cpp` has our own calculation. The idea and the default values of FreeCAD helped, but its code uses a straight line below the base circle. For a gear with less than 17 teeth, the tip of the other gear then goes into this line.

Our external gear has the shape that the standard rack (ISO 53) cuts. The corner of the rack makes the curve at the root of the tooth, and also the undercut of a small gear. The side of the tooth is an involute through 9 points. In our test, two gears turn with an overlap of less than 0.001 mm, also with 6 teeth.

`gear_mate.cpp` calculates the position of a gear with `mate`. The turn of its teeth comes from the turn of the first gear and the angle on the circle: at the point where the two pitch circles touch, a tooth of the one gear is in the middle of a space of the other. The core does not keep the result, so the gear is always correct after a change. The step key contains the position of the first gear.

`twist.cpp` makes the faces of slanted teeth directly. The turn is a curve of degree 5 in the complex plane. Its poles, multiplied by the poles of the outline, are the poles of a face. The error is less than 1e-9 of the radius. The tips and the roots are cylinders, so a joint or a measurement can use them. The outline is the same at each height, thus the volume is area x height.

`rack.cpp` makes a rack. Its spaces have the shape of the rack that cuts the gears, so the contact is correct. With slanted teeth, the bar is longer at first, and a box cuts its ends square. In a pair, the teeth move along the bar to fit, and the bar does not move.

`bevel.cpp` makes a bevel gear. All lines of a tooth go to the point where the two axes cross. The outline is on the back cone. This cone, made flat, is a part of a usual gear with teeth / cos(cone angle) teeth (the method of Tredgold). The sides of the teeth are thus not exact spherical involutes, but the gap in the tests is correct to 0.01 mm. The faces are made directly. The same gear from a boolean needs 50 times more time.

A worm is a helical gear with few teeth and a large slant. Its gear is a usual helical gear, not a hollow one. Thus the teeth touch at a point, not along a line. This is sufficient for small loads, and the position along the axis of the gear does not need to be exact.

The teeth of an internal gear are 0.6 modules high at the tip, not 1. If not, they touch the root of the gear inside. FreeCAD uses the same value.

## Colors in STEP files

`colorStep` in `kernel.cpp` adds the colors as text at the end of the file, after OpenCASCADE wrote it. The color module of OpenCASCADE (`TKXCAF`) needs its viewer libraries, and they make the app larger. The module read the file correctly in a test on the PC.

## Closed shapes of a sketch

`sketchFace` in `kernel.cpp` makes the flat faces for a solid.

1. It connects the curves to closed lines. If more than two curves end at one point, the constraints between the ends tell which curves continue.
2. A shape in a different shape is a hole. A shape in a hole is material again.
3. Two shapes that overlap, or that have a common edge, become one shape. This is also correct for two holes.
4. A fast test with straight pieces finds the shapes that are near each other. Only these need the slow boolean operation.

A loft connects each shape and each hole with the nearest one in the next sketch. All sketches must have the same number of them.

**Loft.** OpenCASCADE (`BRepOffsetAPI_ThruSections`) makes the open lofts. `loft.cpp` gives it outlines that have the same direction and start at corresponding corners. The search of OpenCASCADE fails if the planes have a large angle between them. If the outlines have different numbers of edges, `loft.cpp` divides them at equal fractions of their length. A closed smooth loft has its own surface: a closed cubic spline goes through the control points of the sections. OpenCASCADE makes a bend of 16 to 57 degrees where the last section meets the first one. A quick test with triangles finds a loft that cuts itself. The test of OpenCASCADE can need 16 s for these surfaces.

**Lid.** `lid.cpp` gets the outline of the edge from `taper()` with 45 degrees: at the height h, the outline moved by exactly h. Thus round corners, ellipses and splines use the same tested method, and the core needs no second method to move an outline. The ridge of a snap is also a taper with two sides, and needs no support on a printer. With screws, the places are in axes that start at the point of the plane nearest to the origin of the part. Thus a place that the user selected stays when the size of the box changes. The movement of the solid also moves these axes. An automatic place is a corner of the opening that moved in by 0.4 of the diameter of the post. Thus the post goes into the two walls and needs no support.

**Ends of a pad.** `extrude_end.cpp` makes a solid from the full surface of a round face, and then uses the usual cut. A free face becomes larger and divides a long shape. The part that touches the sketch stays. If this part has the full length, the surface does not close the shape. With inclined sides, a long shape is not always possible. Thus the core first tries a short one.

**Screw connection.** `screw_joint.cpp` follows a line from each point through the solids. It finds where the screw goes into each solid and where it goes out. The length of the screw must fit all positions, so one list of screws is sufficient. Limit: the length is 0 if the solids have very different thicknesses.

**Screw posts.** `screw_post.cpp` makes a post with its foot as one solid of rotation. The holes are a second step after the posts are on the solid. Thus a wall in a post does not close its hole. A pattern copies the two steps. If a post only touches a wall at a line, the result is not a correct solid for a printer. The core finds this (`lineContact()`) and makes all posts 0.1 mm wider.

**Clips of a lid.** `clips.cpp` makes each arm from one flat shape. The upper side of the hook has 45 degrees, so it prints without support, and the user can open the box. The opening is higher than the hook by half of the gap. Thus the lid can go up by this distance, and then the hooks hold it. The core calculates the stretch of the arm as 1.5 * thickness * hook / length², in which the length goes to the start of the hook. This is the usual formula for an arm with a constant section. There is no limit for it in the app, because a printed material has no fixed value. An arm gets a place only at a straight wall. An arm at a round wall would be much stiffer. With "auto", the core looks for a different place only if the usual place gives an error. Thus a part from an older version does not change. It moves the two opposite clips together in steps of 1 mm, and keeps 1 mm of flat wall beside each opening. Then it tries two shorter lengths.

**Inclined sides.** `taper.cpp` makes the solid without the draft operation of OpenCASCADE. That operation does not accept splines, it cannot remove a side, and with the letter "8" of a font it did not end. At the height h, the outline moves by h * tan(angle). Lines give planes, and arcs give cones. Two sides meet in a line or in a part of a conic, which is exact. Other curves first become arcs that are tangent to each other. If the length of a side becomes zero, the side ends in a point, and the two sides next to it meet. If an inner corner next to an arc opens, a cone fills it. Sixteen or more distances are examined for sides that touch, and a search then finds the largest length.

OpenCASCADE can make an incorrect shell without an error if the wall is too thick. Thus the core measures the distance between the new inner faces and the outer faces.

The general function for a shell compares all pairs of walls in 3D. A gear with 12 teeth needed 7 s and gave an error, because the inner walls of a tooth meet. Thus `hollow.cpp` has a second method for a solid with the same outline at each height: the hollow space is a pad of the smaller outline. The core uses it first if a wall is a spline, and after an error of the general function for all other walls. 140 older parts with a shell have the same volumes as before.

**Balls with flat sides.** The seam of the inner ball could go through the opening. The general function then gave an error or an incorrect solid. Such a solid is convex, so `ball_shell.cpp` cuts the smaller ball with the same planes after they move in.

**Solids with a thread.** The general function gave an error for each of them, after 1 to 30 s. Thus `thread_shell.cpp` cuts the threads off to the bottom of their grooves. The hollow space of this smooth solid is then cut from the original solid. It does not follow the thread. Sometimes OpenCASCADE cannot make the step at the end of a thread. Then the full cylinder gets the radius of the groove, and the wall is thicker beside the thread. `threadsCross()` refuses a boolean of two threads on one axis with different pitches or directions, because each side crosses all turns of the other thread. With equal pitches, the boolean runs, and the app examines the result: surfaces at the same place can give a solid that is not valid.

**Solids with a pattern.** OpenCASCADE cannot move the many small curved faces of "Fill with pattern" or "Wrap" on a round face. Thus `Evaluator::beforePattern()` finds the solid before the last features of this type, and `patternShell()` uses its hollow space. If the pattern is a cut, the wall is thicker by the depth. Then the thinnest place has the correct thickness. In a random test, 133 of 206 solids operate, and the others give their error early. If all faces are simple and there are 60 or less, the general function is first, so the results of older parts do not change (#408). The general function gave an error for 36 of 36 random solids with more than 40 free curved faces, or more than 150 faces. Some needed 40 s. Thus `shell()` does not start it there (#419).

**Smaller outline.** `inset.cpp` makes it for "Shell", "Lid" and "Fill with pattern". `BRepOffsetAPI_MakeOffset` of OpenCASCADE has the same function. But a random test found that it can stop the app, and that it refuses or damages many spline outlines. Our function moves each edge, and adds an arc at each outer corner. Then it cuts the moved edges where they cross, and removes the parts that are too near to the old outline. Lines stay lines, and circles stay circles. It needs 2 to 4 ms. The test "curved shells" compares the result with a calculation on a grid.

`volume()` is not exact for spline walls (error to 1 %). `exactVolume()` is exact, but needs up to 1 s. Thus `hollow.cpp` calculates the volume from the areas of the flat ends.

A feature can also use only some areas of the sketch. `sketchAreas` divides all curves where they meet (`BRepAlgoAPI_BuilderAlgo`), and then makes the smallest areas (`BOPAlgo_BuilderFace`). The core identifies an area by the curves of its outer border and the side of each curve. The size of the sketch does not change them. If two areas have the same curves, the core uses the nearest one. If the user adds or removes a curve, the core uses the area at the last position. All old curves that exist must be at its border. If not, the feature gets an error. A different area without a message would be worse than an error.

## Splines

A spline goes through its points and has no jump in curvature. `core/src/spline.cpp` calculates the curve. The solid uses the same end directions and the same parameters, so it has the same shape.

- **End direction:** without a tangent constraint, the points give the direction. With a tangent constraint, the direction is one more unknown for the solver. Thus the spline bends at its end, and its points can stay. The solver gets this unknown as a short line at the end of the spline.
- **After you remove the constraint:** the end keeps its direction, so the shape does not jump. It turns with the curve when the points move.
- **Trim:** the cut makes a new end point. The core keeps the direction at the cut and the parameter length of each part. Thus the part that stays has the same shape as before.
- **Examination of the result:** `planegcs` gives the status `Converged` if it finds the smallest error, and this error can be more than zero. Thus `solveValues` examines each constraint after the solver. An error of more than 1e-6 is a failure.
- **Own equations:** the class `Equation` is for constraints that planegcs does not have, or that divide by zero. An example is `symmetric` with two points at the same place. Give the exact derivatives if possible. With numeric derivatives, the examination does not find some redundant constraints.
- **Changed file in planegcs:** `System::solve` in `GCS.cpp` solves independent parts of a sketch one after the other. The FreeCAD version reports only the status of the last part. Thus a sketch with an incorrect part was accepted. Our version reports the worst status. FreeCAD had this fault on 2026-12-31. When you update planegcs, keep this change until FreeCAD corrects it. `System::solve_LM` has a second change, for the speed. See "Fewer steps for a large group without a solution". The comment "OccuCAD" in `GCS.cpp` and `SubSystem.cpp` shows the changes for "Sparse matrices in the solver". `GCS.h` has one new function, `constraints()`, for "Constraints that can be redundant".
- **Closed spline:** the start and the end have the same direction and curvature, so the shape does not depend on the first point. A constraint keeps the two ends together. Trim first moves the start into the part that goes away. Thus one spline stays, and not two.
- **Part of an ellipse:** it is an ellipse with two more points, its ends. The center and the ends of the axes stay, so all constraints of the ellipse also stay. The two ends have the positions 10 and 11, because 1 and 2 are the axes.
- **New point:** the curve does not change when the user adds a point, because the new point gets the parameter of its position (`pace`). Only near an open end, the shape can change a little.
- **Point on a spline:** planegcs has a constraint only for splines with control points as unknowns. The class `PointOnSpline` in `sketch.cpp` uses the points of our spline. It measures the distance along the normal at the nearest point. After an end, the spline continues as a straight line for this constraint. The search always starts at the same position: the solver repeats without an end if the same values give a different result. The data of the solver is in one block of memory, because it sorts by address. Thus a sketch gives the same result each time.

## Ellipses

For the solver, an ellipse is three points: the center and one end of each axis. One constraint makes the axes perpendicular. We do not use the ellipse of planegcs, because its first axis must always be the long one. The user can thus make each axis long or short, and a circle is not a problem. `Equation` in `sketch.cpp` gives planegcs the constraints for a point on the ellipse and for a tangent.

## Texts

A text is a line with outlines (`Geometry::outline`). The outlines move, turn and change their size with the line. Thus the solver, the snap and the constraints need no new code for a text. The solver sees only two points.

**SVG files.** `svg.cpp` is our own small reader, without a library. A logo can have thousands of curves, and the solver is too slow for them. Thus "One shape" uses the outlines of a text with no words. Separate lines stay possible for a simple drawing. Curves of the third degree and arcs become curves of the second degree, because an outline has only these.

**Pictures.** The picture of a sketch is in the document, not in a separate file, so a part stays complete when you copy it. All undo steps share its data. The interface makes a large photo smaller (maximum 2048 pixels) before it sends it. The core does not read the picture. It changes only the numbers of its position. A picture has no effect on the solids. An old app ignores pictures, so the file version stays the same.

**Measures in pictures.** The library in `photo/` finds rulers, sheets and edges. We did not use OpenCV, because we need only some of its functions, and our own code is small. The app always asks before it uses a scale or a frame, because a false one makes an incorrect part. The edges are not in the document. The app calculates them again when it is necessary, and only the copies are curves of the sketch. The edges do not know which lines are one part. For a full outline, the user sets a rough frame, because this step is short and it removes most incorrect results. Then the colors separate the part from the background. The user can correct each corner before the copy. The perspective needs a rectangle of a known size, or a ruler with marks at its two sides. One row of marks gives the scale only along the ruler. A real size that the user gives changes the scale of the picture and not the curves of the sketch, because these can have constraints. The result replaces the photo, so the rest of the app needs no perspective. The position of the camera stays as three numbers. The lines from the camera keep the shape on parallel planes. Thus these numbers give the correct picture for a parallel plane, with only a different size and position.

- **Letters:** the interface gets the contours from the font of Godot. The core gets lines and quadratic curves, which are the shapes in a TrueType font. The solid has the same curves, with no approximation.
- **Holes in letters:** the core finds them in the same way as all other closed shapes in a sketch.

## Protection from data loss

- `main.gd` saves the document 2 seconds after the last calculation, and also when the headset stops the app. It saves with a temporary file and then renames it.
- `main.gd` loads the scripts of the interface in a different thread, because this is the slowest part of the start. `start_view.gd` shows a text during this time.
- After a long stop, Godot makes `delta` shorter. To measure a time, read the clock.
- If a restored document stops the app, the app does not load it again. The file stays as `autosave.vrcad.stopped`.
- If the app cannot read the document, the file stays as `autosave.vrcad.damaged`.
- If such a file exists, the app adds a number to the name of the new file. When the interface starts, it copies these files to the Files panel. If a copy fails, the next start tries again.

## Use while lying down

- The app turns the full room around the head, and not each panel. Thus the modes and the tools need no change, and a new mode cannot forget it.
- The view goes up by more than 30 degrees, or the head has an angle of more than 45 degrees to one side: the user lies down, and the direction of the view becomes the front. A look down is the look of an upright user to a table, so the vertical direction stays. The limits are estimates.
- The change is one step without a movement. A movement of the full room can make the user feel sick.
- The app does not turn the room without a command. If the user sits up or lies down, a text tells to hold the menu button after 4 seconds.
- The setting "Lying Down Mode" of the headset turns the space of the headset. The view is then horizontal in that space, and our calculation adds nothing. The app does not stop this setting (`com.oculus.app_opt_out_lying_down_mode`). Source: [Meta, Lying Down Mode](https://developers.meta.com/horizon/documentation/native/ps-lying-down-mode/).
- There is no setting to save, because the app examines the position of the head at each start.

## Files without a cable

- The app writes to `Download/OccuCAD` with a normal path. Android 11 and later permit this for the files that the app makes, without a permission.
- To read a file of a different app, the app uses the file selector of Android. The permission "All files access" also permits this, but it opens all files of the headset to the app. Thus the app does not use it.
- Developers of other apps report that a Quest gives the answer of the selector late or not at all. The folder of the parts and the USB cable stay as the safe method.

## Files from the network

- The page for a browser is our own code in GDScript (`app/net/upload_server.gd`). A library is not necessary for it, and the thread of the server does not stop the picture.
- HTTPS is not possible without a warning in the browser, because no authority gives a certificate for a local address. Thus the page uses HTTP. HTTP Digest protects the password, but the files have no encryption.
- The servers of the headset are off at each start of the app. Only the login stays. There is no password from the factory.
- The app does not save the password of the headset. It saves hashes of the name and the password in `user://share.cfg`. HTTP Digest needs exactly these hashes, and the SFTP server uses the same ones.
- A client cannot replace or delete a file. Thus a mistake on a PC cannot remove a part that is open in the headset.
- The library for servers (`net/`) uses libssh, libcurl, libsmb2 and Mbed TLS. libssh can also be a server, and it knows Ed25519 keys. libssh2 cannot do this. libcurl also knows SFTP and SMB, but only SMB 1, and it cannot show a folder through a shell. Thus it does only FTP. The program Samba has the GPL-3.0, so we do not use its code.
- A server at home has no public certificate. Thus the app shows the fingerprint of an SSH or FTPS server at the first connection, and remembers it. If the fingerprint changes, the app tells the user before it sends the password.
- With a user name, each SMB message must have a signature. Thus a different computer cannot change the data.
- The app saves the password of a server only if the user sets "Save the password" to "On". A key in the Android Keystore encrypts it, so a copy of `user://servers.cfg` does not show it. If the encryption does not operate, the app does not save the password. The log does not contain the servers.
- A command that waits for a server examines the stop signal each 0.1 s. Thus the app can close at all times. Only the search for a name can need more time.
- The app has the permission `INTERNET`, because Android needs it for each network connection. The app opens no connection without a command of the user.

## Known limits

- No test in a headset is complete.
- A spline can be tangent only at its ends.
- Offset does not use splines, ellipses and texts.
- If one change moves an item and also changes the numbers of faces and edges, the core can lose the item. The feature then shows an error.
- A pad or a pocket can stop only at a flat face.
