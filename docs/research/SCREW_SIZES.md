# Screw sizes

Date of the last check: 2026-12-31. The table is `kScrews` in `core/src/session_util.h`. All sizes are in millimetres.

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

## Nuts and heat-set inserts

This table is for [issue 235](https://github.com/yavolfoxxen/OccuCAD/issues/235). The app uses it for `nut` and for `fit` = `insert`. All sizes are in millimetres.

| Screw | Nut: width | Nut: height | Insert: hole | Insert: outer diameter | Insert: length, short | Insert: length, long |
|---|---|---|---|---|---|---|
| M2 | 4 | 1.6 | 3.2 | 3.6 | - | 3 |
| M2.5 | 5 | 2 | 4 | 4.6 | - | 4 |
| M3 | 5.5 | 2.4 | 4 | 4.6 | 3 | 5.7 |
| M4 | 7 | 3.2 | 5.6 | 6.3 | 4 | 8.1 |
| M5 | 8 | 4.7 | 6.4 | 7.1 | 5.8 | 9.5 |
| M6 | 10 | 5.2 | 8 | 8.7 | 6.8 | 12.7 |
| M8 | 13 | 6.8 | 9.7 | 10.2 | 6.8 | 12.7 |
| M10 | 16 | 8.4 | 12 | 12.6 | - | 12.7 |

- **Nut** is the largest width across the flat sides and the largest height in ISO 4032. [Wermac](https://wermac.org/bolts/dimensions_hex-nuts_across-flats-and-heights_din-iso.html) has these sizes. [Fasten.it](https://fasten.it/norms/norm/din_en_iso_4032) agrees, but gives 5 for the height of M6. A DIN 934 nut for M10 is 17 wide (general knowledge, not verified).
- **Insert** is for the inserts of CNC Kitchen, from [a shop that sells them](https://kb-3d.com/store/inserts-fasteners-adhesives/927-cnckitchen-lead-cadmium-free-heat-set-inserts-multiple-sizes-metric.html). The page does not name the columns of the outer diameter and the length. We found their order from a [second page](https://qidi3d.com/blogs/guides/heat-set-inserts-3d-prints), which has the same sizes for M2 to M5. That page gives 0.1 mm more for the holes of M4 and M5.
- The same shop also has an M3 insert with a length of 4 and a hole of 4.4. Other manufacturers have different sizes. Thus the user must be able to change each value.
- **Depth of the hole for an insert:** the length of the insert and 1 mm more, from the second page.
- **Gap for a nut:** a pocket with the exact width is too small for most printers. Propose 0.2 mm on each side. This value is our estimate, without a test.

## Heads and lengths of screws

"Screw connection" uses these sizes when it shows the screws. They are general knowledge, and we did not compare them with a source.

- **Head:** the largest diameter for ISO 4762, from M2 to M10: 3.8, 4.5, 5.5, 7, 8.5, 10, 13 and 16 mm. The height is equal to the size of the screw.
- **Lengths** (ISO 888, `core/src/screw_joint.cpp`): 3, 4, 5, 6, 8, 10, 12, 16, 20 and 25 mm. Then each 5 mm to 70, each 10 mm to 160, 180 and 200 mm.

## Bolts

"Bolt and nut" uses this table (`core/src/bolt.cpp`). All sizes are in millimetres.

| Screw | Width across the flat sides | Height of the head |
|---|---|---|
| M2 | 4 | 1.4 |
| M2.5 | 5 | 1.7 |
| M3 | 5.5 | 2 |
| M4 | 7 | 2.8 |
| M5 | 8 | 3.5 |
| M6 | 10 | 4 |
| M8 | 13 | 5.3 |
| M10 | 16 | 6.4 |

- **Head:** the nominal height in ISO 4014 and ISO 4017 (general knowledge). [Engineers Edge](https://engineersedge.com/iso_hex_head_screw.htm) has the largest heights for M3 to M10. They are 0.125 to 0.18 mm more, which agrees with the tolerance.
- **Nut:** the table above.
- **Other diameters:** the width is 1.6 times the diameter, the head 0.65 times and the nut 0.85 times. This is our estimate.
- **Pitch:** the coarse pitch of ISO 261 for M1.6 to M64 (general knowledge). A different diameter gets the pitch of the nearest size.
