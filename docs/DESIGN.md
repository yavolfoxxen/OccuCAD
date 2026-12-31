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

`core/` does not use Godot. Thus the tests can run on a PC in less than one second.

## Decisions

| Decision | Reason |
|---|---|
| Native app, no web page | Decision of the project owner |
| Godot, not Unity or Unreal | Free and open source. It can build the APK without a window. The app is small. |
| Compatibility renderer | It is the safest choice for the Quest 2 graphics processor. We did not compare the speed in a headset. |
| C++ for the core | planegcs and OpenCASCADE are C++ libraries. |
| planegcs and OpenCASCADE, not all of FreeCAD | The other FreeCAD code depends on Qt and Python. |
| Commands are JSON data | One interface for the app, the tests and the random test |
| One undo step is a copy of the document | A document is small. Solids are not in it, because the core can calculate them again. |

## Calculation of the solids

1. A command changes the document on the main thread.
2. `Session::submit` gives a copy to the worker thread.
3. `Evaluator::run` goes through the features in order. It keeps the result of each feature.
4. Each feature has a key: its data with all values calculated. If the key is the same as before, the evaluator uses the old result. It starts again at the first different key.
5. If a newer document arrives, the evaluator stops and starts with that one.
6. If a feature has an error, the evaluator keeps the bodies from before it and continues.

The worker thread and the threads of OpenCASCADE have a low priority. Thus the frame rate has priority on the headset.

## Speed

The commands and `get_state()` operate on the main thread, between two frames. These rules keep them fast:

- **A sketch does not change after it is made.** A change makes a new `Sketch`. Thus the pointer tells if kept data is correct: the solver result, and the JSON of the sketch in `Session::state`. The app gets the same data for a sketch that did not change.
- **Groups in the solver.** The time of the solver increases with the third power of the number of values. `Sketch::solve` divides the sketch into parts that have no common constraint. `solveGroup` solves small groups of these parts.
- **No thread for a small sketch.** `planegcs` starts a thread for each calculation. On a processor with much work, the wait for this thread was 14 ms. `third_party/shims/small_qr.h` prevents this.
- **No test for a closed shape during a drag.** This test is slower than the solver. The core does it after the drag.
- **One plane for all faces of a sketch.** Each edge keeps its 2D curve on this plane. If not, OpenCASCADE calculates that curve again for each test.
- **Loops over many triangles or edges are in C++**, not in GDScript.
- **The worker thread prepares the pointer search.** It makes a tree of boxes around the triangles of each solid (`core/src/pick.cpp`). `pick_ray` uses this tree. Before, the main thread made a `TriangleMesh` for each new solid, and the picture stopped for that time.
- **Triangles with the Delabella method.** For the same number of triangles, this method of OpenCASCADE uses a third of the time of the default method.
- **One body in memory for the search for faces and edges.** `refs.cpp` keeps the data of the last body of each thread. Many calls for one body read its faces and edges one time.

`core_bench` and `run_bench.gd` measure the speed. Refer to `docs/BUILD.md`.

## References to faces and edges

OpenCASCADE numbers change when the model changes. FreeCAD calls this the "topological naming problem".

The core keeps the data of each selected face and edge (`EdgeSig`): number, type, direction, center, size, and position in the box of the body. `core/src/refs.cpp` finds the item again in this order:

1. The same item: nothing changed.
2. The same number, if the numbers of faces and edges did not change, and the type and the direction agree. This is usual after a size change.
3. An item on the same line, circle, plane or cylinder. This is usual after a new feature.
4. An item at the same place in the box of the body, for example the top edge.

If the core does not find an item, the feature shows an error. After each calculation, the core keeps the new data (`now`). Thus it compares each change only with the state immediately before it.

- **Sketch on a face:** the sketch moves with the plane of the face. It does not move along the plane.
- **Sketch on the end face of a pad that has a length:** the sketch keeps the pad and the end. No search is necessary.
- **Fillet, chamfer, shell, projected edges, and a pad up to a face** use the search.
- A file from version 0.2.1 or before has less data. The core then uses the number or the nearest edge.

## Automatic constraints

Each snap hit gives a possible constraint. The core adds it, runs the solver, and removes it if it is not necessary or if it causes a conflict.

A tangent line that ends on a curve uses the angle at the common point. The usual tangent constraint is not stable there, because its derivative is zero. FreeCAD uses the same method.

## Protection from data loss

- `main.gd` saves the document 2 seconds after the last calculation, and also when the headset stops the app. It saves with a temporary file and then renames it.
- If a restored document stops the app, the app does not load it again. The file stays as `autosave.vrcad.stopped`.
- If the app cannot read the document, the file stays as `autosave.vrcad.damaged`.

## Known limits

- No test in a headset is complete.
- A spline has no tangent constraint.
- Trim cannot use a spline.
- If one change moves an item and also changes the numbers of faces and edges, the core can lose the item. The feature then shows an error.
- A pad or a pocket can stop only at a flat face.
