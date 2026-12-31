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

## References to faces and edges

OpenCASCADE numbers change when the model changes. FreeCAD calls this the "topological naming problem".

- **Sketch on the end face of a pad:** the sketch keeps the pad and the end. It moves when the length changes.
- **Sketch on other faces:** the sketch keeps a fixed plane. It does not move.
- **Fillet, chamfer and projected edges:** each edge has a number, its middle point and its length (`EdgeSig`). If the number of edges is the same, the core uses the edge number. If not, it uses the nearest edge with a similar length. A large change can give the wrong edge.
- **Shell:** it keeps face numbers only. This is the weakest reference.

## Automatic constraints

Each snap hit gives a possible constraint. The core adds it, runs the solver, and removes it if it is not necessary or if it causes a conflict.

A tangent line that ends on a curve uses the angle at the common point. The usual tangent constraint is not stable there, because its derivative is zero. FreeCAD uses the same method.

## Splines

A spline goes through its points and has no jump in curvature. `core/src/spline.cpp` calculates the curve. The solid uses the same end directions and the same parameters, so it has the same shape.

- **End direction:** without a tangent constraint, the points give the direction. With a tangent constraint, the direction is one more unknown for the solver. Thus the spline bends at its end, and its points can stay. The solver gets this unknown as a short line at the end of the spline.
- **After you remove the constraint:** the end keeps its direction, so the shape does not jump. It turns with the curve when the points move.
- **Trim:** the cut makes a new end point. The core keeps the direction at the cut and the parameter length of each part. Thus the part that stays has the same shape as before.
- **Point on a spline:** planegcs has a constraint only for splines with control points as unknowns. The class `PointOnSpline` in `sketch.cpp` uses the points of our spline. It measures the distance along the normal at the nearest point. After an end, the spline continues as a straight line for this constraint.

## Ellipses

For the solver, an ellipse is three points: the center and one end of each axis. One constraint makes the axes perpendicular. We do not use the ellipse of planegcs, because its first axis must always be the long one. The user can thus make each axis long or short, and a circle is not a problem. `Equation` in `sketch.cpp` gives planegcs the constraints for a point on the ellipse and for a tangent.

## Protection from data loss

- `main.gd` saves the document 2 seconds after the last calculation, and also when the headset stops the app. It saves with a temporary file and then renames it.
- If a restored document stops the app, the app does not load it again. The file stays as `autosave.vrcad.stopped`.
- If the app cannot read the document, the file stays as `autosave.vrcad.damaged`.

## Known limits

- No test in a headset is complete.
- A spline can be tangent only at its ends.
- Trim cannot remove a part of an ellipse. Offset does not use splines and ellipses.
- A sketch on the end of a pad does not follow that end if the pad stops at a face.
- A pad or a pocket can stop only at a flat face.
