# License rules

Date: 2026-12-31. This is not legal advice.

## Result

The components in use can go together in one app. We found no conflict that stops the work.

| Combination | Result | Reason |
|---|---|---|
| LGPL-2.1 libraries with our code | Permitted | [LGPL section 6](../../app/licenses/LGPL-2.1.txt) lets us link our code with these libraries, if we do the steps below. Our code has the same license. |
| LGPL-2.1 libraries and Apache-2.0 libraries, as separate libraries | Permitted | Each library keeps its license. |
| Apache-2.0 code copied into an OpenCASCADE file | Do not do this | OpenCASCADE is LGPL-2.1 only. The [FSF says](https://www.gnu.org/licenses/license-list.html) that Apache-2.0 is compatible with version 3 of the GPL, but not with version 2. |
| MIT, BSD and BSL-1.0 with all other parts | Permitted | Keep the notices. |
| MPL-2.0 (Eigen) with LGPL | Permitted | Eigen files keep the MPL license. |
| GPL-3.0 code in the app | Do not do this | The GPL would then apply to the full app. |
| Parts of the Meta SDK | Do not add them | The license is not a FOSS license. The Vendors plug-in 5.2.1 contains none. See note A in `SOURCE_PROJECTS.md`. |

## License of our own code

The license of our own code is **LGPL-2.1-or-later**. The project owner made this decision on 2026-12-31. FreeCAD has the same license, so code can move between the two projects.

1. The file `LICENSE` in the top folder contains the license text.
2. Put this line at the top of each new source file, after the comment mark of the language: `SPDX-License-Identifier: LGPL-2.1-or-later`.
3. Do not put this line in files from other projects. These files keep their own license.

## LGPL steps

OpenCASCADE and planegcs are in our `.so` file as static libraries. The LGPL steps apply when you give the app to other persons. They do not apply when the project owner uses the app privately.

1. Show in the app and in the documents that the app uses OpenCASCADE and FreeCAD `planegcs`, and that the LGPL applies to them.
2. Include the text of LGPL-2.1.
3. Supply the source of the two libraries, with our changes, from the same location as the app.
4. Supply the source or the object files of our `.so` code. The user must be able to change the libraries and build the `.so` again. If all our source is public, this step is complete.
5. Supply the build scripts and the exact versions.
6. If you change a file of OpenCASCADE or planegcs, write a notice with the date at the top of that file. For a patch, put the notice in the patch. This is also necessary for files with the Apache-2.0 license, for example laz-perf.
7. Do not add terms that prevent changes for private use, or reverse engineering to find faults in those changes.

A user can sign a changed APK with a different key and install it. Tell the user to remove the first app before that.

## Steps before each release

- [ ] `SOURCE_PROJECTS.md` agrees with the libraries in the APK.
- [ ] The APK contains the files from `app/licenses/`, and the license files for new parts.
- [ ] The app has an "About" panel that shows the notice below.
- [ ] The release has the source, or a link to the source at the same location.
- [ ] The build uses `EIGEN_MPL2_ONLY`.
- [ ] The app name does not contain "FreeCAD", "Open CASCADE", "Meta" or "Quest". This prevents confusion about who made the app.

## File formats

We write our own code for STL, OBJ, PLY, GLB, 3MF and DXF. STEP, IGES and BREP use OpenCASCADE. We found no license condition that prevents this. We did not do a patent search.

| Format | What we found | Rule |
|---|---|---|
| 3MF | The [core specification](https://github.com/3MFConsortium/spec_core/blob/master/LICENSE) has the BSD-2-Clause license. The [Library of Congress](https://loc.gov/preservation/digital/formats/fdd/fdd000557.shtml) knows no patent problem. | Use the core specification only. Before you add an extension, examine it. |
| GLB (glTF 2.0) | Khronos calls it royalty-free. But its [text](https://github.com/KhronosGroup/glTF/blob/main/specification/2.0/Specification.adoc) gives no patent license to a person who is not an "Adopter". | Do not use the glTF logo. Before you add compression (Draco, Basis), examine it. |
| DXF | Autodesk owns the format and publishes the description. The [Library of Congress](https://loc.gov/preservation/digital/formats/fdd/fdd000446.shtml) says that there are no license or patent problems, and that the description has a non-commercial license. | Do not copy text, tables or examples from the description into our code or documents. Do not add DWG without a check. |
| STL, OBJ, PLY | We know no conditions. We did not do a search. | - |

## Text for the "About" panel

> OccuCAD: © 2026 the OccuCAD contributors. The license is the GNU Lesser General Public License, version 2.1 or later.
>
> This app uses Open CASCADE Technology and the planegcs solver from FreeCAD. The GNU Lesser General Public License, version 2.1, applies to these libraries. You can change these libraries and build the app again.
>
> Open CASCADE Technology: © Open CASCADE SAS. planegcs: © 2011 Konstantinos Poulios, © 2014 Victor Titov.
>
> This app uses Godot Engine: © 2014-present Godot Engine contributors, © 2007-2014 Juan Linietsky, Ariel Manzur.
>
> This app also uses Eigen, Boost, JSON for Modern C++, Delabella, puff (zlib, © Mark Adler), earcut.hpp, the sizes of Gridfinity (© 2023 Zachary Freedman and Voidstar Lab LLC), godot-cpp, Godot OpenXR Vendors, the Khronos OpenXR loader with JsonCpp, AndroidX, Kotlin and libc++ from LLVM. Voice entry uses ONNX Runtime and the speech model sherpa-onnx-zipformer-small-en-2023-06-26 (Apache License 2.0), which was trained with LibriSpeech (CC BY 4.0). The guesses for unknown words use the English word vectors wiki-news-300d-1M of fastText (Mikolov and others, 2018), which we changed. Their license is CC BY-SA 3.0 (https://creativecommons.org/licenses/by-sa/3.0/), and our changed file has the same license. Sculptures use Manifold (Apache License 2.0). Point clouds use laz-perf, nanoflann, Alembic and Imath. Files from the network use libsmb2 (GNU Lesser General Public License, version 2.1 or later), libssh2, curl and Mbed TLS (Apache License 2.0). Open "Licenses" to read all license texts. Eigen source: https://gitlab.com/libeigen/eigen
