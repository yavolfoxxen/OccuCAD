# Source projects

Date of the last check: 2026-12-31. We read each license in the source of the project, unless the table says "not read".

## 1. In use

`docs/INTERFACE.md`, `docs/BUILD.md` and `third_party/` show that the app uses these projects.

| Project | Version | License | What the app uses | What we must do |
|---|---|---|---|---|
| [FreeCAD](https://github.com/FreeCAD/FreeCAD) | 26.3 | LGPL-2.1-or-later | The sketch solver `planegcs` (11 files) and `boost_graph_adjacency_list.hpp` | Obey the LGPL steps in `LICENSE_RULES.md`. Keep the notices of Konstantinos Poulios and Victor Titov. |
| [OpenCASCADE](https://github.com/Open-Cascade-SAS/OCCT) | 7.9.3 | LGPL-2.1 only, with the Open CASCADE exception 1.0 | The geometry engine, and STEP, IGES and BREP files, as a static library | Obey the LGPL steps. Say in the documents that the app uses Open CASCADE Technology. We change twenty-four files (2026-12-31 and 2027-01-01): `scripts/patches/occt-empty-curve.patch`, `occt-empty-shape.patch`, `occt-parallel-draft.patch` and `occt-fillet-no-curve.patch` give an error for an empty curve, an empty shape, a draft beside a parallel edge, or a fillet that does not find a curve or a shape. The last patch also corrects a fillet of two edges, which used the data of the incorrect edge. `occt-unify-no-end.patch` stops a loop without an end for a face with a closed line of internal edges. It also gives an error for an edge without a curve on the face. `occt-quick-boolean.patch` prevents work for faces that do not change in a boolean operation. `occt-quick-curves.patch` and a part of `occt-empty-shape.patch` calculate some curves directly, without a search. `occt-short-cones.patch` limits the length of the cones and cylinders that "Shell" uses. `occt-long-edge.patch` limits the steps for a very long edge. `occt-quick-remove.patch` prevents a second calculation in "Remove faces". `occt-quick-check.patch` prevents comparisons of holes that are far from each other. `occt-empty-projection.patch` gives an error when the projection of an edge fails. `occt-missing-section-edge.patch` gives an error when an intersection for "Shell" or "Lid" has no edge. The license of the patches is the same as for OpenCASCADE. |
| Delabella (in OpenCASCADE) | in 7.9.3 | MIT | A part of the OpenCASCADE library. The app does not use it. | Include the notice. |
| [earcut.hpp](https://github.com/mapbox/earcut.hpp) | 2.2.4 | ISC | Triangles for flat faces (`third_party/earcut/`, one file, no change) | Include the notice (`app/licenses/earcut-ISC.txt`). |
| [Gridfinity](https://www.youtube.com/watch?v=ra_9zU-mnl8), a design by Zack Freedman | read on 2027-01-01 | MIT | The sizes of the feet, the edges and the plate, for the tool "Grid box". We read the license and the sizes in the source of [gridfinity-rebuilt-openscad](https://github.com/kennetek/gridfinity-rebuilt-openscad) (MIT), and copied no code. We could not read gridfinity.xyz. | Include the notice (`app/licenses/Gridfinity-MIT.txt`). |
| [Eigen](https://gitlab.com/libeigen/eigen) | 3.4.0 | MPL-2.0. Some files are BSD, MINPACK or LGPL. | Matrix calculations for the solver | Include the notices. Tell the user where the source is. Set `EIGEN_MPL2_ONLY` in the build. |
| [Boost](https://github.com/boostorg/boost) | 1.83, from the system package | BSL-1.0 | Headers for the solver | Keep the notice in the source. A binary alone needs no notice. |
| [JSON for Modern C++](https://github.com/nlohmann/json) | 3.11.3 | MIT | Save files | Include the notice. |
| [puff, from zlib](https://github.com/madler/zlib/tree/master/contrib/puff) | 2.3 | Zlib | The method that reads Huffman codes, for compressed 3MF files. `inflate` in `core/src/formats_mesh.cpp` is our own text, but this part is almost the same as `decode` in `puff.c`. Thus we use the rules for a changed copy. | Include `zlib-puff.txt`. Name puff in a comment at `inflate`, and say that the code is changed. |
| [Godot](https://github.com/godotengine/godot) | 4.8 | MIT. It contains more than 100 parts with other permissive licenses. | The 3D engine | Include `Godot-MIT.txt` and `Godot-COPYRIGHT.txt`. |
| [Open Sans](https://github.com/googlefonts/opensans) | the copy in Godot 4.8 | OFL-1.1 | All text in the app, and the letters of the tool "Text" | The notice is in `Godot-COPYRIGHT.txt`. A part with letters has no conditions from this license. |
| [godot-cpp](https://github.com/godotengine/godot-cpp) | 10.0.1 | MIT | The connection from C++ to Godot | Include the notice. |
| [WebXR Input Profiles](https://github.com/immersive-web/webxr-input-profiles), package `@webxr-input-profiles/assets` | 1.0.20 | MIT | The models of the Quest 2 controllers (`oculus-touch-v3`) in `app/vr/controllers/`. We removed the pictures from the model files. The two models use one picture. | Include the notice (`app/licenses/WebXR-controller-models-MIT.txt`). |
| [Godot OpenXR Vendors](https://github.com/GodotVR/godot_openxr_vendors) | 5.2.1 | MIT | Quest 2 functions | Include the notice. See note A. |
| [OpenXR loader](https://github.com/KhronosGroup/OpenXR-SDK) | 1.1.63, from the Godot 4.8 build settings | Apache-2.0 | The connection to the headset | Include the license text. |
| [JsonCpp](https://github.com/open-source-parsers/jsoncpp) (in the OpenXR loader) | 1.9.6 | MIT or public domain | A part of `libopenxr_loader.so` | Include `JsonCpp-MIT.txt`. |
| [AndroidX](https://github.com/androidx/androidx) | from the Godot build, for example `fragment` 1.8.6 | Apache-2.0 | Android start screen and app parts | Include the license text. |
| [Kotlin](https://github.com/JetBrains/kotlin) standard library | from the Godot build | Apache-2.0 | Java part of Godot | Include the license text. |
| [Kotlin coroutines](https://github.com/Kotlin/kotlinx.coroutines) | 1.6.4, from the Godot build | Apache-2.0 | Used by AndroidX | Include the license text. |
| [libc++](https://github.com/llvm/llvm-project/tree/main/libcxx) from the Android NDK | NDK 29.0.14206865 | Apache-2.0 with LLVM exceptions. Old parts are MIT or NCSA. | `libc++_shared.so`, and a static copy in each of our libraries | Include `LLVM-libcxx.txt`. The exception covers the static copies, but `libc++_shared.so` is a separate file. |

**Check of version 0.10.0 (2027-01-01).** We compared the APK of version 0.9.0 and the source of version 0.10.0 with this list. Manifold is the only new library. The mesh tools, "Make surface", the SVG reader, the gear and the diagnostics app are our own code. The diagnostics app uses only the standard library of Python.

**Check of the app package (2026-12-31).** We compared this list with all libraries and Java packages in the APK of version 0.6.0. JsonCpp, Kotlin, Kotlin coroutines and libc++ were not in the list before.

The shims in `third_party/shims/` are our own code. `third_party/freecad/Mod/Sketcher/SketcherGlobal.h` is different from the FreeCAD file. It is a short replacement of two lines, and it has a comment that says this.

`CMakeLists.txt` includes `third_party/shims/small_qr.h` before `GCS.cpp`. This stops the start of a thread for a small sketch. The FreeCAD file does not change.

**Check of the FreeCAD files.** The 11 `planegcs` files and `boost_graph_adjacency_list.hpp` were the same as the files in the FreeCAD tag 26.3. After that check, we changed `GCS.cpp` in two functions and added one function to `GCS.h`. [DESIGN.md](../DESIGN.md) gives the changes. These two files must have a notice with the date (LGPL).

**Note A: the official Godot OpenXR Vendors binary.** The release contains the file `LICENSE-SDK`, which refers to the Meta SDK license. That license is not a FOSS license. But the libraries of version 5.2.1 contain no part of the Meta SDK (#33):
- We built the source for arm64 without the option `meta_headers`. The result is the same as the official library, byte for byte.
- Only `OpenXRStationaryReferenceSpaceExtension` needs the Meta headers, and the official libraries do not contain it.
- Before you use a new version, do this comparison again. Issue #33 gives the commands. If the result is different, use our own build.

## 2. Speech parts for the voice module

The voice module has its own sound feature code and its own decoder. The voice thread wrote them and did not copy code from other projects. The methods come from the published descriptions of [Kaldi](https://github.com/kaldi-asr/kaldi) (sound features) and [icefall](https://github.com/k2-fsa/icefall) (modified beam search). These two projects are sources of ideas only.

| Project | Version | License | What the app uses | What we must do |
|---|---|---|---|---|
| [ONNX Runtime](https://github.com/microsoft/onnxruntime) | 1.28.2 | MIT. It contains parts with other licenses. | `libonnxruntime.so` for arm64, from the sherpa-onnx 2.0.4 Android package | Include `ONNX-Runtime-MIT.txt` and `ONNX-Runtime-ThirdPartyNotices.txt`. |
| Speech model `sherpa-onnx-zipformer-small-en-2023-06-26` | 2023-06-26 | Apache-2.0 | English speech to text | Include `Apache-2.0.txt`. Name the model and its training data in the "About" panel. |
| [fastText word vectors](https://fasttext.cc/docs/en/english-vectors.html) `wiki-news-300d-1M` | 2018 | CC BY-SA 3.0 | 20,000 words, changed by our training, in `app/voice/model/meaning.bin` | Name the source, the license and the change in the "About" panel. Our changed file keeps the license CC BY-SA 3.0. |

Do not use all-MiniLM-L6-v2 for the meaning of sentences. Its license is Apache-2.0, but its training data contains MS MARCO, whose [terms](https://github.com/microsoft/msmarco/blob/master/Notice.md) permit only non-commercial research. Note B gives the reason.

If a person copies code from sherpa-onnx or its libraries into the decoder, add that project to this record first. The license is Apache-2.0.

### Speech models

All models come from the [asr-models release](https://github.com/k2-fsa/sherpa-onnx/releases/tag/asr-models) of sherpa-onnx. "Size" is the size of the int8 encoder.

| Model | Size | License of the model | Training data | Result |
|---|---|---|---|---|
| `sherpa-onnx-zipformer-en-libriheavy-20230926-medium` | 69 MB | Apache-2.0, on the page of the [original model](https://huggingface.co/pkufool/icefall-asr-zipformer-libriheavy-20230926/commits/main). The package has no license file. | [Libriheavy](https://github.com/k2-fsa/libriheavy) (Apache-2.0), from LibriVox audio books | **Permitted** |
| `sherpa-onnx-zipformer-en-2023-06-26` | 69 MB | Apache-2.0, in the package | LibriSpeech ([CC BY 4.0](https://openslr.org/12)) | **Permitted** |
| `sherpa-onnx-zipformer-small-en-2023-06-26` | 26 MB | Apache-2.0, in the package | LibriSpeech (CC BY 4.0) | **In use** |
| `sherpa-onnx-zipformer-gigaspeech-2023-12-12` | 73 MB | Apache-2.0, in the package and on the page of the [original model](https://huggingface.co/yfyeung/icefall-asr-gigaspeech-zipformer-2023-10-17) | [GigaSpeech](https://huggingface.co/datasets/speechcolab/gigaspeech) | **Do not put it in the repository or in the app.** See note B. |

The training data in this table comes from the names of the models.

The voice thread did a test of the three permitted models and the small Libriheavy model with number and command phrases. No model was better than the small LibriSpeech model.

**Note B: GigaSpeech.** The published license of this model lets us distribute it. But the terms of the training data are not clear:
- The terms of access permit only non-commercial research and educational use of the data.
- The owner of the data set does not own the copyright of the audio.
- The owner says that a trained model "may be eligible for commercial license", if it obeys the terms of the audio. The owner accepts no responsibility for the license of a model.

Our license, LGPL-2.1-or-later, permits commercial use. We cannot make sure that this model permits the same. Models without this problem are available, so use one of them.

## 3. Point cloud module

These parts go into our library `liboccucloud.so` as static code. 

| Project | Version | License | What the app uses | What we must do |
|---|---|---|---|---|
| [laz-perf](https://github.com/hobuinc/laz-perf) | 3.4.0 | Apache-2.0. Five files are BSD-3-Clause (Hobu). The arithmetic coder also has a BSD-2-Clause notice (Amir Said, William A. Pearlman). | LAZ files | Include `laz-perf-notices.txt` and `Apache-2.0.txt`. See note C. We change two files (2026-12-31): `scripts/patches/laz-perf-damaged-file.patch` prevents a crash for a damaged file. Each changed file must have a notice (license condition). |
| [nanoflann](https://github.com/jlblancoc/nanoflann) | 1.10.0 | BSD-2-Clause | Search for near points | Include `nanoflann-BSD.txt`. |
| [PoissonRecon](https://github.com/mkazhdan/PoissonRecon) | 18.76 | MIT | Only for a comparison. The app does not contain it. "Make surface" uses the published method (Kazhdan and Hoppe, 2013) with our own code. The idea to find the normals with repeated solutions is from "Iterative Poisson Surface Reconstruction" (Hou and others, 2022). | None |
| [JSON for Modern C++](https://github.com/nlohmann/json) | 3.11.3 | MIT | Meshroom scene files | The notice is included. |
| [Alembic](https://github.com/alembic/alembic) | 1.8.13 | BSD-3-Clause | `.abc` files of Meshroom, without HDF5 | Include `Alembic-BSD.txt`. We change one file (2026-12-31): `scripts/patches/alembic-damaged-file.patch` prevents a crash for a damaged file. Each changed file has a notice. |
| [Imath](https://github.com/AcademySoftwareFoundation/Imath) | 3.2.2 | BSD-3-Clause | Numbers and vectors for Alembic | Include `Imath-BSD.txt`. |

The photo library (`photo/`) is our own code. It uses published methods. Edges: Canny (1986) and Devernay (1995). Circles: Pratt (1987). Perspective: Heckbert (1989). A part in a frame: Rother, Kolmogorov and Blake ("GrabCut", 2004). The shortest border: Chambolle and Pock (2011). It does not use OpenCV.

The strength library (`strength/`) is our own code. It uses published methods. Cells of a grid that are not full: Parvizian, Düster and Rank ("finite cell method", 2007). Bend of a cell: Wilson and Taylor (1973), Simo and Rifai (1990). Multigrid: Brandt (1977).

The readers for USD text, COLMAP, PLY, XYZ, PCD, LAS and Meshroom scenes are our own code. A file format is not a source project. If a person copies code from COLMAP, AliceVision or OpenUSD, add that project here first.

**Changed files.** Pull request 218 adds `scripts/patches/alembic-damaged-file.patch` and `laz-perf-damaged-file.patch`. Each changed file of laz-perf must have a notice that we changed it (Apache-2.0, section 4(b)). Use the same text as in the OpenCASCADE patches.

**Is a static link permitted?** Yes. BSD and MIT code can go into a library with the LGPL. Apache-2.0 is compatible with version 3 of the GNU licenses, but not with version 2. Our license is "2.1 or later", so the library with laz-perf can use version 3. Do not put OpenCASCADE code (version 2.1 only) into `liboccucloud.so`.

**Note C: laz-perf.** `portable_endian.hpp` (Mathias Panzenböck) has no license text in this project. On Android, this file only includes the system file `endian.h`. Do not copy it into our own code. Old copies of laz-perf can have a different license, so use version 3.4.0.

### Sculpt module

This part goes into our library `liboccuclay.so` as static code. OpenCASCADE is not in this library.

| Project | Version | License | Use | Duties |
|---|---|---|---|---|
| [Manifold](https://github.com/elalish/manifold) | 3.5.5 | Apache-2.0 | Joins, cuts and intersects triangles | Include `Apache-2.0.txt` and `Manifold-notices.txt`. We do not change its files. |

**Parts in Manifold.** `svd.h` has the MIT license (wi-re). `disjoint_sets.h` has a license with the text of zlib (Wenzel Jakob). Parts of `linalg.h` (Sterling Orsten) and `quickhull` (Antti Kuukka) are in the public domain. We build Manifold without `CROSS_SECTION` and without threads, so Clipper2 and TBB are not in the app.

The ideas for the brushes come from Adobe Medium and Shapelab. We used no code from them.

### Network module

libsmb2, libssh and curl go into our library `liboccunet.so` as static code. Mbed TLS is the separate library `liboccutls.so`.

| Project | Version | License | Use | Duties |
|---|---|---|---|---|
| [libsmb2](https://github.com/sahlberg/libsmb2) | 7.0.0 | LGPL-2.1-or-later. `md4c.c` has the license of RSA Data Security. Some files are in the public domain or from RFC 4634. | Samba and Windows folders. We do not build `libdcerpc`. | Obey the LGPL steps. Include `libsmb2-notices.txt`. |
| [libssh](https://gitlab.com/libssh/libssh-mirror) | 0.12.2 | LGPL-2.1-or-later. Some files are LGPL-2.1 only, for example `curve25519.c`. Files in `src/external` are BSD, MIT, ISC or in the public domain. | SFTP and the SSH shell, and the SFTP server of the headset | Obey the LGPL steps. Include `libssh-notices.txt`. |
| [curl](https://github.com/curl/curl) | 8.24.0 | curl (similar to MIT). Two files are ISC. | FTP and FTPS. All other protocols are off. | Include `curl-notices.txt`. |
| [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) | 3.6.8 | Apache-2.0 or GPL-2.0-or-later. We select Apache-2.0. | The encryption of SSH and TLS | Include `Apache-2.0.txt` and `MbedTLS-notice.txt`. |

We do not change their files. Do not put Mbed TLS (Apache-2.0) into `liboccunet.so`, because some files of libssh have version 2.1 of the LGPL only. Look for new versions before each release, because these parts read data from the network.

## 4. Permitted, not in use

| Project | License | Possible use |
|---|---|---|
| [sherpa-onnx](https://github.com/k2-fsa/sherpa-onnx) 2.0.4 | Apache-2.0 | Speech to text. Do not use an old version with text to speech: it contained espeak-ng, and that license is the GPL. |
| [Vosk](https://github.com/alphacep/vosk-api) | Apache-2.0 | Offline speech to text. Its Android build also contains Kaldi and OpenFST (Apache-2.0), OpenBLAS (BSD-3-Clause) and CLAPACK (license not read). JNA is LGPL-2.1-or-later or Apache-2.0: select Apache-2.0. |
| [Vosk model `small-en-us-0.15`](https://alphacephei.com/vosk/models) | Apache-2.0 | English speech model, 40 MB |
| [whisper.cpp](https://github.com/ggml-org/whisper.cpp) and the Whisper models | MIT | Offline speech to text |
| [Godot XR Tools](https://github.com/GodotVR/godot-xr-tools) | MIT | Pointers and hands |
| [Open Brush](https://github.com/icosa-foundation/open-brush) | Apache-2.0 | VR panels and tools. Its source is C# for Unity. |
| [Open Blocks](https://github.com/icosa-foundation/open-blocks) | Apache-2.0 | VR modeling tools and snap. Do not use the Blocks name or logo. |
| [CadQuery](https://github.com/CadQuery/cadquery), [build123d](https://github.com/gumyr/build123d) | Apache-2.0 | Examples of correct OpenCASCADE calls |
| [Manifold](https://github.com/elalish/manifold) | Apache-2.0 | Fast booleans on triangles, for previews. Godot contains a copy. |
| [Clipper2](https://github.com/AngusJohnson/Clipper2) | BSL-1.0 | Offset of 2D shapes |
| [tinyply](https://github.com/ddiakopoulos/tinyply) | Public domain or BSD-2-Clause | PLY files. See [POINT_CLOUDS.md](POINT_CLOUDS.md) for other point cloud libraries. |
| [Tabler Icons](https://github.com/tabler/tabler-icons) | MIT | Icons for the wheels |
| [Material Icons](https://github.com/google/material-design-icons) | Apache-2.0 | Icons for the wheels |

FreeCAD icons do not all have the same license. Many are LGPL, and some are CC-BY-SA. Read the data in each SVG file before you use it.

## 5. Ideas only. Do not copy code.

| Project | License | Reason |
|---|---|---|
| [SolveSpace](https://github.com/solvespace/solvespace) | GPL-3.0-or-later | Its code would put the GPL on the full app. |
| [Dune 3D](https://github.com/dune3d/dune3d) | GPL-3.0 | Same reason |
| [CAD Sketcher](https://github.com/hlorus/CAD_Sketcher) | GPL-3.0 | Same reason |
| [OpenSCAD](https://github.com/openscad/openscad) | GPL, with a CGAL exception | Same reason |
| [PrusaSlicer](https://github.com/prusa3d/PrusaSlicer) | AGPL-3.0 | Same reason, also for other slicers from the same source |
| [Blender](https://projects.blender.org/blender/blender) and its add-ons | GPL (general knowledge, not read) | Same reason |
| CloudCompare, MeshLab, VCGlib | GPL | Same reason |
| Efficient RANSAC (original code of Schnabel and Wahl) | Research use only | This is not a FOSS license. |
| Onshape, Fusion, Inventor, SolidWorks, Shapr3D, Plasticity, Rhino, Gravity Sketch, Tinkercad | Not FOSS | We cannot use the code, icons, sounds or text. |
| TinkerXR, VR-CAD research papers | Papers | Ideas only |

The idea for the tool "Pipe" (a line through points in space, with round corners) comes from the wire tool of FreeCAD Draft (LGPL-2.1-or-later). We copied no code from it.

The ideas for the gap of "Subtract" (`FeatureOffset.cpp`) and the gap of a thread (`FeatureHole.cpp`) come from FreeCAD. We copied no code from these files.

ASD-STE100 is a specification with its own owner. Obey its rules in our text. Do not put a copy of the specification or its dictionary in the project.
