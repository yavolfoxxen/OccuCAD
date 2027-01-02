# Strength calculation

This document describes the library and the node for the strength calculation. The reasons are in [DESIGN.md](DESIGN.md#strength-calculation). The [user guide](USER_GUIDE.md#calculate-the-strength) tells you how to use the tool.

No person has tested this in a headset. The time on a Quest 2 is not known.

## Parts

| Folder | Contents |
|---|---|
| `strength/src/` | The library in C++. It does not use Godot, OpenCASCADE or a different project. `grid.cpp` divides the solid into cells, `element.cpp` has the stiffness of a cell, `solver.cpp` solves the equations, and `strength.cpp` has the forces and the stress. |
| `strength/gdext/` | The node `VrStrength` |
| `strength/tests/` | Comparison with formulas. `strength_tests bench` measures the speed. |
| `app/strength/` | The tool for the headset (`strength_tool.gd`) and the shader for the colors |

## The node `VrStrength`

`exec(cmd: Dictionary) -> Dictionary` gives `ok`, and `error` for an unknown command. The calculation has its own threads with a low priority. Units: mm, N and MPa.

| `cmd` | Fields | Function and result |
|---|---|---|
| `start` | `triangles` (the closed surface), `fixed` (triangles of the held faces), `loads` (Array of `triangles` and `force`, a `Vector3` for the full area), `stiffness` (Young's modulus), `poisson` (0 to 0.49), `layers` (optional: the direction through the layers of a print), `cells` (the maximum for the last grid), `memory` (optional: bytes, 400,000,000), `threads` (optional) | Stops the calculation before it, and starts a new one. Use `VrCad.face_triangles()` for the triangles. |
| `stop` | | Stops. The result of the last complete grid stays. |
| `clear` | | Stops, and removes the result |
| `state` | | `running`, `progress` (0 to 1, for this grid), `grid` (0, 1 or 2), `next_seconds` (the estimated time for this grid, 0: not known), `failure` (the error, or ""), `result` |

`result` is empty before the first grid is complete. Then it has:

- `move`, `move_at`: the largest movement in mm, and its place.
- `stress`, `stress_at`: the largest stress (von Mises).
- `layer`, `layer_at`: the largest stress that pulls the layers of a print apart.
- `change`: the difference from the grid before it, as a part of the value. -1: there is none.
- `wall`: 95 % of the surface has a wall with this number of cells or more. If it is less than 3, the calculated stress can be too small.
- `at_fixed`: the largest stress is at the edge of a held face.
- `cells`, `size` (of a cell in mm), `steps`, `seconds`, `bytes`.

`mesh() -> ArrayMesh` gives the surface for `stress.gdshader`. `CUSTOM0` has the movement and the stress, and `UV.x` has the pull between the layers.

## Limits

- The calculation is linear. It is not correct for a large movement, for rubber, or after the material starts to flow.
- The material is the same in all directions, and the solid is full. The fill pattern of a print is not in the calculation.
- There is one solid. Contact between solids, screws, weight, impact, heat and fatigue are not in the calculation. A thin part that is pushed can also bend to the side suddenly (buckling). The calculation does not find this.
- At a sharp inner corner and at the edge of a held face, the exact stress has no limit. Thus the value increases with each finer grid.
- The strength values of the materials are typical values. The strength between the layers is an estimate from tests with hooks by [CNC Kitchen](https://www.cnckitchen.com/blog/comparing-pla-petg-amp-asa-feat-prusament): PLA 55 %, PETG 46 % and ASA 29 % of the strength along the layers.
