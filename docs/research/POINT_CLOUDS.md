# Point cloud module: research and recommended design

Date: 2026-12-31. This is the research before the work. [Point clouds](../POINT_CLOUDS.md) describes the module that we made. The open work is in the [GitHub issues](https://github.com/yavolfoxxen/OccuCAD/issues).

## Result

1. The module is possible on the Quest 2. We recommend a first limit of 5 million points in memory and about 500 000 points on the display at the same time. The two numbers are estimates. The first task must measure them in the headset.
2. Use five automatic functions: downsample, statistical filter, small-group filter, plane removal and smoothing. All can use one search structure.
3. Use a sphere in the hand as the primary manual tool. Two studies found that VR users select points faster with this tool than with a desktop program.
4. Write the filters in our own C++ code, with the small library nanoflann. PCL and Open3D are permitted, but they are large and hard to build for Android.
5. The value for a CAD app is the step after the cleaning: make a plane, an axis or a section from the points, and use it in a sketch.

## Changes after the research

- The statistical filter uses the median, not the mean. With the mean and n = 1, it removed good points from a clean scan. The start values are now k = 8 and n = 6.
- "Clean" does not downsample. The user starts that function separately.
- We wrote the PLY reader. The module does not use tinyply.
- LAS, LAZ, Alembic, USD text and COLMAP files are in the first version, because the project owner asked for them.

## Automatic cleaning

| # | Function | How it works | Use it for | Weak point | Order |
|---|---|---|---|---|---|
| 1 | **Downsample (voxel grid)** | Divides space into small cubes. Keeps one point in each cube. | Large scans, and equal density | Removes small details if the cube is too large | First |
| 2 | **Statistical filter (SOR)** | Calculates the mean distance from each point to its k nearest points. Removes a point if the distance is more than the mean of all points + n × the standard deviation. [CloudCompare](https://cloudcompare.org/doc/wiki/index.php/SOR_filter) and PCL have this filter. | Single points in the air | Does not find a dense group of bad points. Can remove good points where the scan is thin. | First |
| 3 | **Radius filter** | Removes a point that has fewer than m points in a radius r. | The same use, when the density is equal | The user must know the radius | Second |
| 4 | **Small-group filter (connected components)** | Puts the points in cubes. Cubes that touch are one group. Removes groups with few points. [CloudCompare](https://www.cloudcompare.org/doc/wiki/index.php/Label_Connected_Components) uses the same principle. | Floating pieces that filter 2 does not find | Does not work if the piece touches the part | First |
| 5 | **Plane removal (RANSAC)** | Tries many planes through three random points. Keeps the plane with the most points. | The table or the floor below the part | Can select a large flat face of the part. Show the plane before the removal. | First |
| 6 | **Surface noise filter** | Fits a plane to the near points. Removes a point that is too far from it. [CloudCompare](https://cloudcompare.org/doc/wiki/index.php/Noise_filter) | A thick, rough surface | Can remove corners. CloudCompare recommends a small radius and a high limit. | Second |
| 7 | **Smoothing (MLS)** | Moves each point to a smooth surface through its near points. [PCL](https://pointclouds.org/documentation/tutorials/resampling.html) uses it also for double walls. | Small measurement noise | Changes the positions. It can make sharp edges round. | Second |
| 8 | **Smoothing (guided filter)** | Moves each point with one linear calculation for its near points. The method is in the paper "Guided 3D point cloud filtering" (doi 10.1007/s11042-017-5310-9). We did not read the paper. | A possible replacement for filter 7 | Not tested | Later |

Do not use filters with neural networks now. [Surveys](https://arxiv.org/html/2508.17011v1) describe many of them, but they need a trained model and much more calculation. We did not do a test of them.

**Recommended order for one button "Clean":** downsample, small-group filter, statistical filter. Each step only marks the points in red. The user sees the result and then removes them. Plane removal is a separate button, because it can select a face of the part.

**Start values.** Statistical filter: k = 8, n = 1. Cube for the small-group filter: 2 to 3 times the mean distance between points. Let the user change them with a slider and see the marks immediately.

## Manual tools in VR

| Study | Persons | Result |
|---|---|---|
| [Cleaning of sonar points, HTC Vive](https://repository.library.noaa.gov/view/noaa/48025/noaa_48025_DS1.pdf) | 11 | VR with a sphere tool was usually faster than a desktop lasso on difficult data. The error rate was almost the same. |
| [Selection of particles, VR and desktop](https://arxiv.org/pdf/2610.17094) | 34 | VR was approximately 23% faster. The accuracy was almost the same (91.6% and 93.1%). The work felt easier. |

The studies used other data and other headsets. No study used the Quest 2 or a scan of a machine part.

| # | Tool | Operation | Order |
|---|---|---|---|
| 1 | **Sphere** | Hold the trigger to select. The thumbstick changes the size and the distance. The points in the sphere change color. The [UNH editor](https://vislab-ccom.unh.edu/tools/point_cloud_editor/) uses almost the same controls. | First |
| 2 | **Add, remove, invert** | One button changes between "add to the selection" and "remove from the selection". | First |
| 3 | **Delete, and keep only the selection** | Delete hides the points. Undo shows them again. | First |
| 4 | **Box** | Put a box around the part with two hands. Keep only the points in it. In our opinion, this is the best first step for most scans. | First |
| 5 | **Cut plane in the hand** | Hides all points on one side. The user can then clean the inner side. | First |
| 6 | **Grow from a point** | Point at one item. The selection grows through all points that touch it. | Second |
| 7 | **Lasso** | Draw a line around the points. It selects all points behind it also, so show the depth limit. | Second |

Rules:
- One full trigger pull is one undo step.
- The sphere on the display must have the same size as the calculated sphere.
- Do not use a long ray for small points. Hand movement has a large effect at a distance.
- Give a small vibration when the sphere touches points.
- Use the same grip functions as the model view: one hand moves, two hands change the scale.

## What the Quest 2 can process

| Limit | Value | Source |
|---|---|---|
| Memory for one app | 4.4 GiB | [Meta](https://developers.meta.com/horizon/documentation/unity/po-memory-ram/) |
| Frame rate | 72 frames each second, or 13.9 ms for a frame | [Meta](https://developers.meta.com/horizon/documentation/unity/unity-perf/) |
| Triangles in one frame | 750 000 to 1 million (recommended range, not for points) | Same page |

**Memory is not the problem.** One point needs approximately 21 bytes (position, color, direction, state). 5 million points need approximately 105 MB, and the search structure adds more.

**The display is the primary limit.** We found no published frame rate for point clouds drawn by a Quest 2 without a PC. One [Unity viewer](https://github.com/StoryLab-Research-Institute/pointcloudrenderer) shows 57.8 million points in a Quest 2, but a PC with an RTX 3060 draws them. It changed from 81 ms to 5 ms for a frame with blocks and levels of detail. We must use the same two methods.

**Calculation time.** We wrote a small test: points on the faces of a box, with small noise and 2% bad points in the air. The computer was a PC with a 2.1 GHz Xeon processor.

| Step | 1 million points | 4 million points |
|---|---|---|
| Sort into cubes and downsample | 0.11 s | 0.49 s |
| Small groups | 0.07 s | 0.42 s |
| Make the search tree | 0.14 s | 0.69 s |
| Statistical filter, 4 threads | 0.26 s | 1.09 s |
| Statistical filter, 1 thread | 1.06 s | not measured |
| Sphere tool, look at all points | 1.0 ms | 9.0 ms |
| Find one plane | 2 ms | 10 ms |

The statistical filter (k = 8, n = 1) found 98% of the bad points and removed less than 0.001% of the good points. This data is simple. A real scan will give a worse result.

The Quest 2 is slower. Our estimate is 2 to 5 times. Thus a filter for 1 million points needs a few seconds. It must operate on a second thread, show its progress and have a Cancel button. The sphere tool must use the blocks, not all points.

## Libraries

| Library | Version | License | Use | Decision |
|---|---|---|---|---|
| [nanoflann](https://github.com/jlblancoc/nanoflann) | 1.10.0 | BSD-2-Clause | Search for near points. One header file. | **Use** |
| [tinyply](https://github.com/ddiakopoulos/tinyply) | 3.0 | Public domain or BSD-2-Clause | PLY files | **Use** |
| [laz-perf](https://github.com/hobuinc/laz-perf) | 3.4.0 | Apache-2.0 and BSD | LAZ files. LAS files need only our own code. | Second step |
| [libE57Format](https://github.com/asmaloney/libE57Format) | 3.5.0 | BSL-1.0 | E57 files. It also needs Xerces-C++ (license not read). | Later |
| [PoissonRecon](https://github.com/mkazhdan/PoissonRecon) | 18.76 | MIT | Makes a closed mesh from points | Not used. "Make surface" has our own code for the same method. See [the measurements](../POINT_CLOUDS.md#the-surface). |
| [small_gicp](https://github.com/koide3/small_gicp) | 1.0.1 | MIT | Puts two scans together | Later |
| [Alembic](https://github.com/alembic/alembic) with [Imath](https://github.com/AcademySoftwareFoundation/Imath) | 1.8.13 | BSD-3-Clause | `.abc` files of Meshroom | Permitted. Meshroom can also write PLY. |
| [PCL](https://github.com/PointCloudLibrary/pcl) | 1.15.1 | BSD-3-Clause | All filters | Permitted. Large, with many dependencies. Read the code as an example. |
| [Open3D](https://github.com/isl-org/Open3D) | 0.20.0 | MIT | All filters | Same decision |
| [CCCoreLib](https://github.com/CloudCompare/CCCoreLib) | not selected | LGPL-2.0-or-later | The algorithms of CloudCompare | Permitted. It agrees with our license. |
| [CloudCompare](https://github.com/CloudCompare/CloudCompare) | - | GPL-2.0-or-later | - | Ideas only |
| MeshLab, VCGlib | - | GPL-3.0 | - | Ideas only |
| CGAL | - | GPL or LGPL, different for each part | - | Do not use. Examine each part first. |
| [Efficient RANSAC](https://cg.cs.uni-bonn.de/backend/v1/files/publications/schnabel-2007-efficient.pdf) of Schnabel, original code | 1.1 | **Research use only** | Finds planes, spheres, cylinders, cones and tori | Do not copy the code. Use the published method. |

## Recommended design

### Parts

```
app/cloud  (GDScript: panel, tools, display) --> VrCloud node (cloud/gdext) --> cloud library (cloud/src)
```

- `cloud/` is a new folder with its own C++ library and its own `.gdextension` file. The voice module uses the same structure. An error in the cloud code then does not change the CAD core.
- `cloud/src` does not use Godot. Thus the tests can run on a PC.
- The library does not use OpenCASCADE or planegcs.

### Data

- Positions are 32-bit numbers relative to an origin. The origin has 64-bit numbers. LAS files can have very large coordinates, and 32-bit numbers alone are not accurate enough.
- Each point also has a color, a direction (normal) and a state: visible, selected, marked or deleted.
- Points are in blocks of approximately 16 000 points that are near each other. In each block, the sequence is random. To draw a block at a distance, draw only the first part of it. This gives levels of detail without more memory.
- The units are millimetres. Most PLY, XYZ and PCD files have no unit. The app must ask, and it must show the size of the scan before the user accepts.

### Undo

Do not put the points in the CAD document, because one CAD undo step is a copy of the document. The cloud has its own list of undo steps. A step contains only the numbers of the changed points. Smoothing changes positions, so its step keeps the old positions of the changed points. Set a memory limit for the list.

### Files

- Step 1: read PLY, XYZ and PCD. Write PLY and XYZ. Step 2: LAS and LAZ. Later: E57.
- Do not change the original file. Write a new file with `_clean` in the name.
- The `.vrcad` file keeps only the name of the cloud file and its position.

### Commands of the `VrCloud` node

Use the same form as `VrCad`: `exec(cmd: Dictionary) -> Dictionary`, with `ok` and `error`. Long commands operate on a second thread and send the signals `progress(value)` and `finished(result)`.

| `cmd` | Fields |
|---|---|
| `load`, `save` | `path`, `unit` |
| `cancel`, `undo`, `redo` | |
| `select.sphere` | `center`, `radius`, `mode` ("add" or "remove"), `live` |
| `select.box`, `select.half` | position and size, `mode` |
| `select.grow` | `point`, `distance` |
| `select.invert`, `select.clear` | |
| `delete`, `keep` | |
| `mark.outliers` | `k`, `n` |
| `mark.small_groups` | `cell`, `min_points` |
| `mark.plane` | `tolerance` |
| `downsample` | `cell` |
| `smooth` | `radius` |
| `fit` | `shape` ("plane", "cylinder", "sphere"). It uses the selection. |
| `slice` | `plane`, `thickness`. It gives 2D points. |

A `mark` command selects the points that the filter found. The user then uses `delete`, or changes the selection first.

### Connection to CAD

1. `fit` with a plane gives a sketch plane. This needs [issue 23](https://github.com/yavolfoxxen/OccuCAD/issues/23) (a sketch plane at an angle).
2. `fit` with a cylinder gives an axis and a radius. The radius can be a variable.
3. `slice` gives a section below an open sketch. The user draws lines on it and snaps to its points.
4. Later: color the points by their distance from the solid. The user sees where the part and the scan are different.

This is more useful than an automatic change from points to a solid. An automatic mesh has no features or sizes to edit.

### Sequence of the work

| Step | Contents | Complete when |
|---|---|---|
| 0 | **Test of the display.** Draw 100 000, 250 000, 500 000 and 1 million points in the headset, with points of 2 and 4 pixels. | We know the number of points at 72 frames each second. Correct the limits in this document. |
| 1 | Read PLY and XYZ, blocks, display, movement | A scan of 1 million points moves smoothly |
| 2 | Sphere, box, cut plane, delete, undo, save | A user can clean a scan by hand |
| 3 | Automatic filters 1, 2, 4 and 5 | The tests find the bad points in artificial data and in one real scan |
| 4 | Plane, cylinder and section for sketches | A user can make a part from a scan |
| 5 | Smoothing, LAS and LAZ, grow, lasso | |

Do step 0 first. It is small, and all other numbers depend on it.

## Open questions

1. Which scanner or app makes the scans, and what is the file format?
2. How does the file get into the headset? A USB cable and the app folder are the simplest method. A file window needs more work.
3. What is the usual size of a scan?
