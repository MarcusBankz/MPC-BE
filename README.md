# MPC-NX

**Media Player Classic – Next Generation**

MPC-NX is an independently customized fork of MPC-BE for Windows, focused on expanded playback controls, interface customization and usability.

## Editions

| Edition | Status |
| --- | --- |
| MPC-NX v2.1.1 Portable (x64) | In development |
| MPC-NX v2.1.1 Master | Development suspended; not yet released |

Development builds are available through [GitHub Actions](https://github.com/MarcusBankz/MPC-BE/actions/workflows/compact-x64.yml) after successful compilation. No stable MPC-NX release is claimed yet.

## What's different from MPC-BE

- Compact playback controls and customizable timeline and toolbar.
- Redesigned modeless Preferences with grouped navigation, search and page-level reversion of unapplied settings.
- Multiple saved A/B segments with repeat counts, playback speed and navigation options.
- Expanded playback speed, volume amplification, seeking and repeat controls.
- Playlist docking, appearance, navigation and file handling improvements.
- Reorganized audio, subtitle and renderer settings.
- Dark interface with purple accents.

## Retained MPC-BE functionality

The project retains the MPC-BE playback foundation, internal filters, media format support, decoders, renderers, hardware acceleration and native playback functionality. Existing upstream system requirements and third-party dependency information are documented below. The active development target is Windows x64.

## Portable updates

Back up your existing player folder and settings before updating. Development packages omit the settings INI to avoid overwriting an existing configuration. Executable and configuration naming migration is in progress.

## Credits and licensing

Based on [MPC-BE](https://github.com/Aleksoid1978/MPC-BE), with original contributor attribution and [GPL v3 licensing](LICENSE.txt) retained. The original documentation remains unchanged at [docs/README.md](docs/README.md).

<details>
<summary>Original MPC-BE README</summary>

# Media Player Classic - Black Edition (MPC-BE)
---

MPC-BE – универсальный проигрыватель аудио и видеофайлов для операционной системы Windows.
Этот проект имеет свою независимую разработку на базе оригинального кода «Media Player Classic» (Gabest) и «Media Player Classic - Home Cinema» (Casimir666).

## Системные требования:
* Процессор с поддержкой SSE2
* Видеокарта с поддержкой DirectX9.0c (PS 3.0)
* Windows 7, 8, 8.1, 10, 11 32-bit/64-bit

---

MPC-BE is a free and open source audio and video player for Windows.
MPC-BE is based on the original Guliverkli project and "Media Player Classic Home Cinema" project, contains additional features and bug fixes.

## System requirements:
* An SSE2 capable CPU
* Video card supporting DirectX9.0c (PS 3.0)
* Windows 7, 8, 8.1, 10, 11 32-bit/64-bit

## Downloads
- [Releases      ](https://github.com/Aleksoid1978/MPC-BE/releases)
- [Nightly Builds](https://github.com/Aleksoid1978/MPC-BE/wiki/Nightly-builds)

## Links
- [Project Page  ](https://sourceforge.net/projects/mpcbe/)
- [Wiki          ](https://github.com/Aleksoid1978/MPC-BE/wiki)
- [Get code      ](https://github.com/Aleksoid1978/MPC-BE.git)

---
 
For the people involved in the development, see Authors.txt.
MPC-BE's code is licensed under GPL v3 (see LICENSE).

Translations are done by various translators (see Authors.txt).

---

MPC-BE makes use of the following 3rd party code:

| Project           | License             | Website                                               |
|-------------------|---------------------|-------------------------------------------------------|
| Bento4            | GPLv2               | https://www.bento4.com/                               |
| CFileVersionInfo  |                     |                                                       |
| CLineNumberEdit   |                     |                                                       |
| compact_enc_det   | Apache-2.0 license  | https://github.com/google/compact_enc_det             |
| coolsb            |                     | https://www.codeproject.com/KB/dialog/coolscroll.aspx |
| CSizingControlBar | GPLv2               | http://datamekanix.com/sizecbar/                      |
| Detours           | MIT License         | https://github.com/microsoft/detours/                 |
| fdk-aac           |                     | https://github.com/mstorsjo/fdk-aac/                  |
| FFmpeg            | GPLv3               | http://ffmpeg.org/                                    |
| dav1d             | BSD License         | https://code.videolan.org/videolan/dav1d/             |
| libdivide         | zlib/Boost License  | https://libdivide.com/                                |
| libflac           | GPLv2/BSD License   | https://github.com/xiph/flac                          |
| libpng            | zlib/libpng License | https://github.com/glennrp/libpng/                    |
| libspeex          | BSD License         | https://speex.org/                                    |
| Little CMS        | MIT License         | https://littlecms.com/                                |
| Logitech SDK      |                     |                                                       |
| MediaInfo         | BSD License         | https://mediaarea.net/MediaInfo                       |
| mfx_dispatch      | MIT License         | https://github.com/Intel-Media-SDK/MediaSDK           |
| RapidJSON         | MIT License         | https://github.com/Tencent/rapidjson                  |
| ResizableLib      | Artistic License    | https://github.com/ppescher/resizablelib              |
| soxr              | LGPL                | https://sourceforge.net/projects/soxr/                |
| TreePropSheet     |                     |                                                       |
| uavs3d            | BSD License         | https://github.com/uavs3/uavs3d                       |
| VirtualDub        | GPLv2               | https://virtualdub.org/                               |
| ZenLib            | zlib License        | https://github.com/MediaArea/ZenLib                   |
| zlib              | zlib License        | https://zlib.net/                                     |
| bs2b              | MIT License         | https://bs2b.sourceforge.net/                         |
| VVdeC             | BSD License         | https://github.com/fraunhoferhhi/vvdec/               |

</details>
