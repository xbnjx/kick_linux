# Third-Party Software Notices and Licenses

This document contains licensing and copyright notices for third-party software packages and assets incorporated into or linked by **Kick Linux** (ported from **Kick Vita**).

---

## Table of Contents

1. [Project Overview and Disclaimer](#project-overview-and-disclaimer)
2. [Third-Party Libraries and Components](#third-party-libraries-and-components)
   - [vita-hw-decoder (PS Vita target)](#1-vita-hw-decoder)
   - [vita-https (PS Vita target)](#2-vita-https)
   - [FFmpeg](#3-ffmpeg)
   - [Jansson](#4-jansson)
   - [QR Code Generator (qrcodegen)](#5-qr-code-generator-qrcodegen)
   - [vita2dlib (PS Vita target) / SDL2 Backend (Linux target)](#6-vita2dlib)
   - [libwebp](#7-libwebp)
   - [FreeType 2](#8-freetype-2)
   - [SDL2, libcurl, libvlc, Intel VA-API, and stb_image (Linux target)](#9-sdl2-libcurl-libvlc-intel-va-api-and-stb_image-linux-target)
3. [Fonts and Visual Assets](#fonts-and-visual-assets)
   - [DejaVu Sans Font](#dejavu-sans-font)
   - [Noto Color Emoji](#noto-color-emoji)
   - [Controller Icons](#controller-icons)
4. [Trademarks Notice](#trademarks-notice)

---

## Project Overview and Disclaimer

**Kick Linux** is an unofficial, independent open-source client developed by **Benjamin Duarte** (<https://benjaminduarte.lat/>) for Linux (`x86` and `x86_64`), ported from the PlayStation Vita / PlayStation TV client.

The core of this software is licensed under the **GNU General Public License Version 3 (GPLv3)**. Some components and libraries integrated into this project are distributed under their own respective open-source licenses as set forth below.

---

## Third-Party Libraries and Components

### 1. vita-hw-decoder
- **Description**: Hardware-accelerated H.264 video decoder, audio synchronization pipeline, and presentation engine for PlayStation Vita.
- **License**: GNU General Public License Version 3 (GPLv3)
- **Copyright**: Copyright (C) 2026 Benjamin Duarte / Vita Homebrew Contributors
- **Notice**: Distributed under the terms of the GNU General Public License Version 3 as published by the Free Software Foundation. A complete copy of the GPLv3 license is available in the root `LICENSE` file.

---

### 2. vita-https
- **Description**: High-performance HTTP/HTTPS networking client with TLS 1.2/1.3 session management for PS Vita.
- **License**: GNU General Public License Version 3 (GPLv3)
- **Copyright**: Copyright (C) 2026 Benjamin Duarte / Vita Homebrew Contributors
- **Notice**: Distributed under the terms of the GNU General Public License Version 3 as published by the Free Software Foundation. A complete copy of the GPLv3 license is available in the root `LICENSE` file.

---

### 3. FFmpeg
- **Description**: Demuxing, container parsing (HLS, MP4, TS), and audio/video elementary stream handling.
- **Upstream**: <https://ffmpeg.org/>
- **License**: GNU Lesser General Public License Version 2.1 or later (LGPLv2.1+)
- **Copyright**: Copyright (C) 2000-2026 the FFmpeg developers.
- **Notice**:
```
This library is free software; you can redistribute it and/or
modify it under the terms of the GNU Lesser General Public
License as published by the Free Software Foundation; either
version 2.1 of the License, or (at your option) any later version.

This library is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
Lesser General Public License for more details.

You should have received a copy of the GNU Lesser General Public
License along with this library; if not, write to the Free Software
Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA
```

---

### 4. Jansson
- **Description**: C library for encoding, decoding, and parsing JSON data structures.
- **Upstream**: <https://github.com/akheron/jansson>
- **License**: MIT License
- **Copyright**: Copyright (c) 2009-2020 Petri Lehtinen <petri@digip.org>
- **License Text**:
```
Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
```

---

### 5. QR Code Generator (qrcodegen)
- **Description**: High-quality, compact QR Code generator library in C for the Device Flow login screen.
- **Upstream**: <https://github.com/nayuki/QR-Code-generator>
- **License**: MIT License
- **Copyright**: Copyright (c) Project Nayuki. (<https://www.nayuki.io/>)
- **License Text**:
```
Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
the Software, and to permit persons to whom the Software is furnished to do so,
subject to the following conditions:

- The above copyright notice and this permission notice shall be included in
  all copies or substantial portions of the Software.

- The Software is provided "as is", without warranty of any kind, express or
  implied, including but not limited to the warranties of merchantability,
  fitness for a particular purpose and noninfringement. In no event shall the
  authors or copyright holders be liable for any claim, damages or other
  liability, whether in an action of contract, tort or otherwise, arising from,
  out of or in connection with the Software or the use or other dealings in the
  Software.
```

---

### 6. vita2dlib
- **Description**: Hardware-accelerated 2D graphics rendering library targeting the PS Vita GXM GPU.
- **Upstream**: <https://github.com/xerpi/libvita2d>
- **License**: MIT License
- **Copyright**: Copyright (c) 2015 xerpi
- **License Text**:
```
Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
```

---

### 7. libwebp
- **Description**: WebP image decoder for channel thumbnails and avatars.
- **Upstream**: <https://chromium.googlesource.com/webm/libwebp>
- **License**: BSD 3-Clause License
- **Copyright**: Copyright (c) 2010, Google Inc. All rights reserved.
- **License Text**:
```
Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are
met:

  * Redistributions of source code must retain the above copyright
    notice, this list of conditions and the following disclaimer.

  * Redistributions in binary form must reproduce the above copyright
    notice, this list of conditions and the following disclaimer in
    the documentation and/or other materials provided with the
    distribution.

  * Neither the name of Google nor the names of its contributors may
    be used to endorse or promote products derived from this software
    without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
"AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

---

### 8. FreeType 2
- **Description**: Vector font rendering engine used by vita2d / Kick Linux for typography rasterization.
- **Upstream**: <https://www.freetype.org/>
- **License**: The FreeType Project License (FTL) / GNU General Public License Version 2
- **Copyright**: Copyright (C) 1996-2002, 2006 by David Turner, Robert Wilhelm, and Werner Lemberg.

---

### 9. SDL2, libcurl, libvlc, Intel VA-API, and stb_image (Linux target)
- **SDL2 (Simple DirectMedia Layer)**: Cross-platform 2D rendering, audio output, and keyboard/mouse/gamepad input (<https://www.libsdl.org/>), licensed under the zlib License.
- **libcurl**: Client-side URL transfer and HTTPS library (<https://curl.se/>), licensed under the curl License (MIT/X derivative).
- **VLC / libvlc (`libvlc5`, `libvlccore9`, and VLC plugins)**: Media playback engine, HLS/adaptive demuxing, and audio/video output plugins (<https://www.videolan.org/vlc/>), licensed under the GNU Lesser General Public License Version 2.1 or later (LGPLv2.1+) and GNU General Public License Version 2 or later (GPLv2+) depending on the bundled plugins.
- **Intel Media Driver (`intel-media-va-driver` / `iHD_drv_video.so`) & Intel VA-API Driver (`i965-va-driver` / `i965_drv_video.so`)**: Hardware-accelerated VA-API video decoding drivers for Intel GPUs (<https://github.com/intel/media-driver>), licensed under the MIT License.
- **libva (`libva2`, `libva-drm2`, `libva-x11-2`, `libva-wayland2`)**: Video Acceleration (VA) API runtime libraries (<https://github.com/intel/libva>), licensed under the MIT License.
- **stb_image.h**: Single-file public domain / MIT image decoder for PNG and JPEG assets (<https://github.com/nothings/stb>).

> **Self-contained Linux packages (`.deb`, `.rpm`, `AppImage`)**: Prebuilt Linux packages bundle the runtime shared libraries, curated VLC plugins, and Intel VA-API drivers from Debian Bookworm (`amd64` and `i386`) under `deps/` (installed to `/usr/lib/kick-linux/` or inside the `AppImage`), along with their transitive runtime dependencies (such as GnuTLS, OpenSSL, PulseAudio, Opus, FAAD2, x264, x265, and dav1d), under their respective open-source licenses.

---

## Fonts and Visual Assets

### DejaVu Sans Font
- **Path**: `assets/fonts/font.ttf`
- **License**: Bitstream Vera Fonts Copyright / DejaVu Fonts License
- **Copyright**:
  - Copyright (c) 2003 by Bitstream, Inc. All Rights Reserved.
  - Copyright (c) 2006 by Tavmjong Bah.
- **License Details**: Refer to [assets/fonts/FONT-LICENSE.txt](assets/fonts/FONT-LICENSE.txt) for complete details.

---

### Noto Color Emoji
- **Path**: `assets/fonts/emoji.ttf`
- **License**: SIL Open Font License, Version 1.1 (OFL-1.1)
- **Copyright**: Copyright 2013 Google LLC
- **License Details**: Refer to [assets/fonts/EMOJI-LICENSE.txt](assets/fonts/EMOJI-LICENSE.txt) for complete details.

---

### Controller Icons
- **Path**: `assets/btn_*.png`
- **Description**: PlayStation Vita gamepad button indicators (Cross, Circle, Triangle, Square, L/R Triggers, Start, Select).
- **Notice**: Designed and pre-rendered for clean on-screen UI prompts. The shapes of the PlayStation button symbols (✕, ◯, △, □) are trademarks or registered trademarks of Sony Interactive Entertainment Inc.

---

## Trademarks Notice

- **Kick**: "Kick" and the Kick logo are trademarks or registered trademarks of Kick Streaming Pty Ltd.
- **PlayStation / PS Vita / PS TV**: "PlayStation", "PlayStation Vita", "PS Vita", and "PS TV" are registered trademarks of Sony Interactive Entertainment Inc.
- **Disclaimer**: This project is not affiliated with, endorsed by, sponsored by, or associated in any way with Kick Streaming Pty Ltd, Sony Interactive Entertainment Inc., or any of their respective subsidiaries or affiliates. All trademarks and registered trademarks belong to their respective owners.


---

## Linux Port Dependencies
- **SDL2** (zlib License) — Windowing, 2D hardware-accelerated rendering, audio output, and input.
- **libvlc / VLC plugins** (LGPL-2.1+ / GPL-2.0+) — Media playback, HLS adaptive streaming, and codec/output modules.
- **FFmpeg** (`libavformat`, `libavcodec`, `libswscale`, `libswresample`, `libavutil`) (LGPL-2.1+ / GPL-2.0+) — Video/audio demuxing and decoding.
- **Intel VA-API (`intel-media-va-driver`, `i965-va-driver`, `libva2`)** (MIT License) — Hardware-accelerated video decoding on Intel GPUs.
- **libcurl** (curl License / MIT-like) — HTTPS/HTTP API and stream requests.
- **FreeType 2** (FTL / GPL-2.0+) — Font rendering.
- **stb_image.h** (Public Domain / MIT) — PNG and JPEG image decoding.
