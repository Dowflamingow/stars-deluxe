# Third-party code and credits

| Component | How it's used | Licence |
|---|---|---|
| [Gen6CTRPFrameworkOverhauled](https://github.com/samaBR85/Gen6CTRPFrameworkOverhauled) (samaBR85), a fork of [Gen6CTRPluginFramework](https://github.com/biometrix76/Gen6CTRPluginFramework) (biometrix76) | `3gx.ld` copied; `Makefile` and `usum-onescreen.plgInfo` adapted | GPL-3.0 |
| [CTRPluginFramework](https://gitlab.com/thepixellizeross/ctrpluginframework) (The Pixellizer Group) | Statically linked into the `.3gx` (`libctrpf`) | [CTRPluginFramework licence](https://gitlab.com/thepixellizeross/ctrpluginframework/-/blob/develop/LICENSE.txt): binaries must be free of charge or come with their source |
| [libctru](https://github.com/devkitPro/libctru) (devkitPro) | Statically linked into the `.3gx` | zlib |
| [Azahar](https://github.com/azahar-emu/azahar) 2126.2 | Stars Deluxe ships a **modified** build (Android APK, macOS app): `emulator/stars-deluxe.patch` applied to tag 2126.2 (own app id, defaults, HD overlay host, title screen, plugin-loader fixes; see `emulator/README.md`). The complete corresponding source is the tag plus that patch, published with each release | GPL v2 or later (`license.txt` in Azahar) |
| [Nunito](https://github.com/googlefonts/nunito) | The overlay's font, bundled in both apps | SIL OFL 1.1 |
| Qt 6.10.3, FFmpeg n7.1.3, MoltenVK | Shared libraries inside the macOS app, as in stock Azahar's macOS build | LGPL-3.0, LGPL-2.1+, Apache-2.0 |
| SPIRV-Tools, Vulkan validation layer, libadrenotools, libyuv | Shared libraries inside the APK, as in stock Azahar's Android build | Apache-2.0, BSD-2-Clause, BSD-3-Clause |

The licence texts ship in every release's `licenses/` folder (`licenses/README.md` in the repository maps each file to its licence). The analysis behind this list is in [docs/LICENSING.md](docs/LICENSING.md).

Pokémon Ultra Sun and Ultra Moon are © Nintendo, Creatures Inc. and GAME FREAK inc. No game code, data or assets are included in this repository or its releases; the plugin reads them from the player's own copy at runtime.
