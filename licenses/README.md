# Licences of what Stars Deluxe ships

Copies of these texts go into every release (`licenses/` in the APK zip and the macOS zip).
Credits and how each part is used: `plugin/THIRD-PARTY.md`.

| What | Where it ships | Licence | File |
|---|---|---|---|
| Stars Deluxe plugin (`usum-onescreen.3gx`) and this repository | both | GPL-3.0 | `GPLv3.txt` |
| Azahar 2126.2 with `emulator/stars-deluxe.patch` (the app itself, and the libraries it links statically: see Azahar's `externals/`) | both | GPL-2.0 or later | `Azahar-GPLv2.txt` |
| Nunito font | both | SIL Open Font License 1.1 | `Nunito-OFL.txt` |
| Qt 6.10.3 (`Contents/Frameworks/Qt*.framework`, dynamically linked) | macOS | LGPL-3.0 (with the GPL-3.0 it builds on) | `LGPLv3.txt`, `GPLv3.txt` |
| FFmpeg n7.1.3 (`libav*`, `libsw*` dylibs, built without `--enable-gpl`) | macOS | LGPL-2.1 or later | `LGPLv2.1.txt` |
| MoltenVK (`libMoltenVK.dylib`) | macOS | Apache-2.0 | `Apache-2.0.txt` |
| SPIRV-Tools, Vulkan validation layer (`libSPIRV-Tools-shared.so`, `libVkLayer_khronos_validation.so`) | Android | Apache-2.0 | `Apache-2.0.txt` |
| libadrenotools hooks (`lib*_hook.so`, `libhook_impl.so`) | Android | BSD-2-Clause | `libadrenotools-BSD-2-Clause.txt` |
| libyuv (`libyuv.so`) | Android | BSD-3-Clause | `libyuv-BSD-3-Clause.txt` |

The LGPL libraries in the macOS app are separate, replaceable files: swap the framework or
dylib for your own build of the same version and the app uses it. Their sources:
Qt 6.10.3 from https://download.qt.io/archive/qt/6.10/6.10.3/single/ and FFmpeg n7.1.3 from
https://github.com/FFmpeg/FFmpeg/tree/n7.1.3. The app's own complete source is published with
each release (see `source/SOURCE.txt` in the APK zip).

Pokémon Ultra Sun and Ultra Moon are © Nintendo, Creatures Inc. and GAME FREAK inc. No game
code, data or assets are included.
