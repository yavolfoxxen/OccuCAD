# Screw sizes

Date of the last check: 2026-12-31. The table is `kScrews` in `core/src/session.cpp`. All sizes are in millimetres.

| Screw | Fine | Normal | Coarse | Thread | Counterbore | Depth | Countersink |
|---|---|---|---|---|---|---|---|
| M2 | 2.2 | 2.4 | 2.6 | 1.6 | 4.4 | 2.4 | 4.5 |
| M2.5 | 2.7 | 2.9 | 3.1 | 2.05 | 5.5 | 2.9 | 5.6 |
| M3 | 3.2 | 3.4 | 3.6 | 2.5 | 6.5 | 3.4 | 6.5 |
| M4 | 4.3 | 4.5 | 4.8 | 3.3 | 8 | 4.4 | 9.6 |
| M5 | 5.3 | 5.5 | 5.8 | 4.2 | 10 | 5.4 | 10.65 |
| M6 | 6.4 | 6.6 | 7 | 5 | 11 | 6.4 | 12.85 |
| M8 | 8.4 | 9 | 10 | 6.8 | 15 | 8.6 | 17.55 |
| M10 | 10.5 | 11 | 12 | 8.5 | 18 | 10.6 | 20.3 |

## Sources

- **Fine, normal and coarse** are the clearance holes of ISO 273 (fine, medium, coarse). A [table of these holes](https://rapidmanufacturing.com.au/tools/metric-tap-drill-chart) is public.
- **Thread** is the drill for a coarse ISO metric thread: the outer diameter minus the pitch. The same page has these sizes.
- **Counterbore** is for ISO 4762 socket head screws. The diameter is from DIN 974-1, row 1. The depth is the height of the head, which is equal to the size of the screw, and 0.4 mm more. For M8 and M10, it is 0.6 mm more. [RoyMech](https://www.roymech.co.uk/Useful_Tables/Screws/cap_screws.htm) has the sizes of the heads.
- **Countersink** is the largest diameter in ISO 15065, for heads that agree with ISO 7721. The angle is 90 degrees. The core calculates the depth. ISO 10642 socket head screws can have a larger head. For these screws, type the sizes.

The sizes come from pull request 102. We did not read the standards, because they are not free. We compared the values with each other: each hole is larger than the one before, and the depth of a countersink agrees with its two diameters.

These sizes are for machined parts. A 3D printer usually makes holes smaller. If a screw does not fit, select the coarse clearance.
