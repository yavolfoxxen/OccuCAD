# Source projects

Date of the last check: 2026-12-31. We read each license in the source of the project, unless the table says "not read".

## 1. In use

`docs/INTERFACE.md`, `docs/BUILD.md` and `third_party/` show that the app uses these projects.

| Project | Version | License | What the app uses | What we must do |
|---|---|---|---|---|
| [FreeCAD](https://github.com/FreeCAD/FreeCAD) | 26.3 | LGPL-2.1-or-later | The sketch solver `planegcs` (11 files) and `boost_graph_adjacency_list.hpp` | Obey the LGPL steps in `LICENSE_RULES.md`. Keep the notices of Konstantinos Poulios and Victor Titov. |
| [OpenCASCADE](https://github.com/Open-Cascade-SAS/OCCT) | 7.9.3 | LGPL-2.1 only, with the Open CASCADE exception 1.0 | The geometry engine, as a static library | Obey the LGPL steps. Say in the documents that the app uses Open CASCADE Technology. |
| Delabella (in OpenCASCADE) | in 7.9.3 | MIT | Triangles for the display | Include the notice. |
| [Eigen](https://gitlab.com/libeigen/eigen) | 3.4.0 | MPL-2.0. Some files are BSD, MINPACK or LGPL. | Matrix calculations for the solver | Include the notices. Tell the user where the source is. Set `EIGEN_MPL2_ONLY` in the build. |
| [Boost](https://github.com/boostorg/boost) | not recorded | BSL-1.0 | Headers for the solver | Keep the notice in the source. The license does not require a notice with only a binary. Record the version in `BUILD.md`. |
| [JSON for Modern C++](https://github.com/nlohmann/json) | 3.11.3 | MIT | Save files | Include the notice. |
| [Godot](https://github.com/godotengine/godot) | 4.8 | MIT. It contains more than 100 parts with other permissive licenses. | The 3D engine | Include `Godot-MIT.txt` and `Godot-COPYRIGHT.txt`. |
| [godot-cpp](https://github.com/godotengine/godot-cpp) | 10.0.1 | MIT | The connection from C++ to Godot | Include the notice. |
| [Godot OpenXR Vendors](https://github.com/GodotVR/godot_openxr_vendors) | 5.2.1 | MIT for the source. See note A for the official binary. | Quest 2 functions | Include the notice. See note A. |
| [OpenXR loader](https://github.com/KhronosGroup/OpenXR-SDK) | 1.1.63, from the Godot 4.8 build settings | Apache-2.0 | The connection to the headset | Include the license text. |
| AndroidX libraries | from the Godot build | Apache-2.0 (license not read) | Android start screen and app parts | Include the license text. |

The shims in `third_party/shims/` are our own code. `third_party/freecad/Mod/Sketcher/SketcherGlobal.h` is different from the FreeCAD file. It is a short replacement of two lines, and it must have a comment that says this.

**Check of the FreeCAD files.** The 11 `planegcs` files and `boost_graph_adjacency_list.hpp` are the same as the files in the FreeCAD tag 26.3.

**Note A: the official Godot OpenXR Vendors binary.** The build script of that project gets preview headers from the Meta OpenXR SDK. The release contains the file `LICENSE-SDK`, which refers to the Meta SDK license. That license is not a FOSS license. [Section 1.2.8](https://developers.meta.com/horizon/licenses/oculussdk/) does not let you put the SDK below an open source license.
- The plug-in is a separate `.so` file, and the license lets you distribute it in an app for Meta headsets. Thus we found no conflict with the LGPL parts.
- Do not write that all parts of the app are FOSS while the app contains this binary.
- For a full FOSS app, build the plug-in from its source without the `meta_headers` option. The build script accepts this. We did not do a test of that build.

## 2. Speech parts for the voice module

The voice thread adds these parts. The versions come from the sherpa-onnx 2.0.4 build files. Correct this table if the voice build uses different versions.

| Project | Version | License | What the app uses | What we must do |
|---|---|---|---|---|
| [sherpa-onnx](https://github.com/k2-fsa/sherpa-onnx) | 2.0.4 | Apache-2.0 | Offline speech to text | Include `Apache-2.0.txt`. |
| [ONNX Runtime](https://github.com/microsoft/onnxruntime) | 1.28.2 (the default of the Android build script) | MIT. It contains parts with other licenses. | Runs the speech model | Include `ONNX-Runtime-MIT.txt` and `ONNX-Runtime-ThirdPartyNotices.txt`. |
| [zipformer-small-en-2023-06-26](https://github.com/k2-fsa/sherpa-onnx/releases/tag/asr-models) | 2023-06-26 | Apache-2.0. See note B. | English speech model | Include `Apache-2.0.txt`. Name the model and its source. |
| kaldifst, kaldi-decoder, kaldi-native-fbank, kaldi-native-io, kaldi-hmm-gmm | 1.9.2, 0.6.5, 1.23.3, 1.23.2, 1.4.0 | Apache-2.0 | Parts of sherpa-onnx | Include `Kaldi-libraries-Apache-2.0.txt` and `Apache-2.0.txt`. |
| OpenFST (copy for sherpa-onnx) | 1.8.5-2026-11-21 | Apache-2.0 | Part of sherpa-onnx | Include `OpenFST-notice.txt`. |
| simple-sentencepiece | 0.7 | Apache-2.0 | Part of sherpa-onnx | Include `Apache-2.0.txt`. |
| kissfft | commit febd4cae | BSD-3-Clause | Part of sherpa-onnx | Include `kissfft-BSD.txt`. |
| utf8proc | 2.12.0 | MIT and the Unicode data license | Part of sherpa-onnx | Include `utf8proc-MIT.txt`. |
| hclust-cpp | 2026-02-25 | BSD-2-Clause | Speaker separation in sherpa-onnx | Include `hclust-cpp-BSD.txt`, or set `SHERPA_ONNX_ENABLE_SPEAKER_DIARIZATION=OFF`. |
| JSON for Modern C++ | 3.12.0 | MIT | Part of sherpa-onnx | Include `nlohmann-json-3.12.0-MIT.txt`. |
| Eigen | 5.0.1 | MPL-2.0 (this version not read) | Part of sherpa-onnx | Include the Eigen files. |

**Result:** we found no GPL part in the sherpa-onnx 2.0.4 build files. Earlier versions contained espeak-ng for text to speech, and its license is the GPL. The change list of sherpa-onnx records that espeak-ng was removed. Do not use an earlier version with text to speech.

**Note B: the speech model.** The file `README.md` in the model package says `license: apache-2.0`. The page of the [original model](https://huggingface.co/Zengwei/icefall-asr-librispeech-zipformer-small-2023-05-16) does not show a license. The model name shows that the training data was LibriSpeech, which has the license [CC BY 4.0](https://openslr.org/12). We recommend that the app names LibriSpeech in the "About" panel.

## 3. Permitted, not in use

| Project | License | Possible use |
|---|---|---|
| [Vosk](https://github.com/alphacep/vosk-api) | Apache-2.0 | Offline speech to text. Its Android build also contains Kaldi and OpenFST (Apache-2.0), OpenBLAS (BSD-3-Clause) and CLAPACK (license not read). JNA is LGPL-2.1-or-later or Apache-2.0: select Apache-2.0. |
| [Vosk model `small-en-us-0.15`](https://alphacephei.com/vosk/models) | Apache-2.0 | English speech model, 40 MB |
| [whisper.cpp](https://github.com/ggml-org/whisper.cpp) and the Whisper models | MIT | Offline speech to text |
| [Godot XR Tools](https://github.com/GodotVR/godot-xr-tools) | MIT | Pointers and hands |
| [Open Brush](https://github.com/icosa-foundation/open-brush) | Apache-2.0 | VR panels and tools. Its source is C# for Unity. |
| [Open Blocks](https://github.com/icosa-foundation/open-blocks) | Apache-2.0 | VR modeling tools and snap. Do not use the Blocks name or logo. |
| [CadQuery](https://github.com/CadQuery/cadquery), [build123d](https://github.com/gumyr/build123d) | Apache-2.0 | Examples of correct OpenCASCADE calls |
| [Manifold](https://github.com/elalish/manifold) | Apache-2.0 | Fast booleans on triangles, for previews. Godot contains a copy. |
| [Clipper2](https://github.com/AngusJohnson/Clipper2) | BSL-1.0 | Offset of 2D shapes |
| [Tabler Icons](https://github.com/tabler/tabler-icons) | MIT | Icons for the wheels |
| [Material Icons](https://github.com/google/material-design-icons) | Apache-2.0 | Icons for the wheels |

FreeCAD icons do not all have the same license. Many are LGPL, and some are CC-BY-SA. Read the data in each SVG file before you use it.

## 4. Ideas only. Do not copy code.

| Project | License | Reason |
|---|---|---|
| [SolveSpace](https://github.com/solvespace/solvespace) | GPL-3.0-or-later | Its code would put the GPL on the full app. |
| [Dune 3D](https://github.com/dune3d/dune3d) | GPL-3.0 | Same reason |
| [CAD Sketcher](https://github.com/hlorus/CAD_Sketcher) | GPL-3.0 | Same reason |
| [OpenSCAD](https://github.com/openscad/openscad) | GPL, with a CGAL exception | Same reason |
| Onshape, Fusion, Inventor, SolidWorks, Shapr3D, Plasticity, Rhino, Gravity Sketch, Tinkercad | Not FOSS | We cannot use the code, icons, sounds or text. |
| TinkerXR, VR-CAD research papers | Papers | Ideas only |

ASD-STE100 is a specification with its own owner. Obey its rules in our text. Do not put a copy of the specification or its dictionary in the project.
