# Kick Linux

**[Español](#español) | [English](#english)**

---

<a id="español"></a>
## Español

Cliente nativo y ligero de **Kick.com** para **Linux (`x86_64` y `x86` de 32 bits)**, diseñado en C11 para ofrecer un consumo mínimo de CPU y RAM.

### Características

- **Bajo consumo de recursos**: Escrito en C11 con renderizado SDL2 acelerado por hardware, FreeType2 con caché LRU de glifos, `libcurl` y decodificación de video mediante `libvlc.so.5` (`dlopen`) compatible con **Intel** (Celeron, Pentium, Core), **AMD** y **NVIDIA**, usando **VA-API**, **VDPAU** o decodificación por **CPU** como respaldo automático.
- **Interfaz con ratón y táctil**: Navegación directa por clics, arrastre táctil/ratón sobre el contenido, rueda del ratón y barras de scroll arrastrables en canales en vivo, seguidos, VODs y clips.
- **Inicio de sesión persistente**: Vinculación mediante código QR o navegador (`xdg-open`). La sesión, el historial y los ajustes se guardan en `~/.config/kick-linux/`.
- **VODs y Clips**: Soporte completo para directos, VODs (con barra de tiempo precisa) y pestaña opcional de Clips activable desde **Ajustes** (recomendada para equipos con decodificación estable).
- **Selector de idioma multilingüe (16 idiomas)**: Interfaz en **inglés (`English`) por defecto**, con selector en **Settings / Ajustes** ordenado alfabéticamente y mostrado en el idioma nativo de cada opción para identificarlo fácilmente: `العربية` (Árabe), `Bahasa Indonesia` (Indonesio), `বাংলা` (Bengalí), `Deutsch` (Alemán), `English` (Inglés), `Español`, `Français` (Francés), `हिन्दी` (Hindi), `Italiano`, `日本語` (Japonés), `한국어` (Coreano), `Português` (Portugués), `Русский` (Ruso), `简体中文` (Chino simplificado), `繁體中文` (Chino mandarín / tradicional) y `اردو` (Urdú). Utiliza fuentes de respaldo del sistema (como Noto Sans CJK / Devanagari / Bengali, detectadas automáticamente también mediante `fc-match`) cuando están disponibles.
- **Empaquetado multiplataforma Linux**: Scripts listos para generar `.deb`, `.rpm` y `AppImage` para 64 bits (`x86_64`) y 32 bits (`x86`/`i386`/`i686`).

### Estructura del proyecto

```text
kick_linux/
├── assets/
│   ├── fonts/          # Tipografías (font.ttf, emoji.ttf) y sus licencias
│   └── icons/          # Icono de la aplicación (kick-linux.png) e iconos UI
├── deps/
│   ├── x86_64/         # Dependencias autocontenidas 64 bits (SDL2, FreeType, curl, libvlc, plugins VLC, VA-API Intel)
│   └── x86/            # Dependencias autocontenidas 32 bits (i386)
├── external/
│   ├── jansson/        # Parser JSON (embebido)
│   └── webp/           # Decodificador WebP (embebido)
├── packaging/
│   ├── build_packages.sh
│   └── kick-linux.desktop
├── src/
│   ├── kick/           # Cliente REST API y autenticación de Kick
│   ├── media/          # Parser HLS, stream remoto y decoder Linux (libvlc)
│   ├── net/            # Capa HTTP con libcurl
│   ├── platform/linux/ # Shims de plataforma, ventana SDL2, entrada y rutas
│   └── ui/             # Pantallas, caché de miniaturas, QR y traducciones
├── CMakeLists.txt
├── LICENSE
├── README.md
└── THIRD_PARTY_NOTICES.md
```

### Dependencias

#### 1. Dependencias de ejecución (para usuarios finales)

Los paquetes generados (`.deb`, `.rpm` y `AppImage` de 64 y 32 bits) **ya incluyen todas sus dependencias autocontenidas** (`SDL2`, `FreeType`, `libcurl`, `libvlc`, plugins de VLC y drivers `VA-API` de Intel `iHD`/`i965`) dentro de `/usr/lib/kick-linux/` (o dentro del `AppImage`), por lo que **no hace falta instalar `vlc` ni librerías adicionales** en el equipo destino.

Si compilas sin la carpeta `deps/` (modo librerías del sistema), entonces sí necesitarás `libvlc` y sus plugins básicos:

- **Ubuntu / Debian / Linux Mint**:
  ```bash
  sudo apt update
  sudo apt install libsdl2-2.0-0 libfreetype6 libcurl4 libvlc5 vlc-plugin-base vlc-plugin-video-output
  ```
  *(Para aceleración por hardware en GPUs Intel, añade `intel-media-va-driver` o `i965-va-driver`.)*
- **Fedora / RHEL**:
  ```bash
  sudo dnf install SDL2 freetype libcurl vlc-libs vlc-core
  ```
- **Arch Linux / Manjaro**:
  ```bash
  sudo pacman -S sdl2 freetype2 curl vlc
  ```

> **Nota sobre AppImage, `.deb` y `.rpm`**: Todos los formatos de 64 bits (`x86_64`) y 32 bits (`i386` / `i686`) incluyen el mismo bundle autocontenido generado a partir de `deps/`. En el `.deb` solo se declara `Depends: libc6` y en el `.rpm` se desactiva `AutoReqProv` para evitar conflictos de dependencias entre distribuciones.

#### 2. Dependencias de compilación y desarrollo (programación)

Librerías y herramientas necesarias para compilar desde el código fuente en C11:

- **Estándar**: `C11` (`-std=gnu11`), `CMake >= 3.16`, `GCC` o `Clang`.
- **Headers y librerías incluidos en `deps/`** (si `deps/x86_64/` o `deps/x86/` están presentes, `CMakeLists.txt` los usa automáticamente sin necesidad de instalar paquetes `-dev`):
  - `SDL2`
  - `FreeType 2`
  - `libcurl`
  - `libvlc`, plugins VLC y drivers VA-API Intel (`iHD`, `i965`) para empaquetado autocontenido.
- **Librerías del sistema**: `libdl`, `libpthread`, `libm`.
- **Librerías embebidas en `external/`** (no requieren instalación externa):
  - `jansson` (JSON)
  - `libwebp` (miniaturas WebP)
  - `stb_image.h` (decodificación PNG/JPEG)
  - `qrcodegen` (generación de QR de inicio de sesión)

##### Compilación básica (con `deps/` incluido)

```bash
sudo apt update
sudo apt install build-essential cmake python3
```

Si compilas sin usar `deps/` (enlazando contra librerías del sistema), instala además:

```bash
sudo apt install pkg-config libsdl2-dev libfreetype-dev libcurl4-openssl-dev
```

##### Compilación cruzada para 32 bits (`x86` / `i386`) en un host `x86_64`

Con `deps/x86/` presente solo necesitas el soporte multilib de GCC:

```bash
sudo apt update
sudo apt install gcc-multilib g++-multilib
```

##### Herramientas opcionales para generar paquetes

- **`.deb`**: `dpkg-deb` (incluido en `dpkg` en Debian/Ubuntu)
- **`.rpm`**: `rpm` (`sudo apt install rpm`)
- **`AppImage`**: `appimagetool` en `$PATH` o `~/.local/bin/appimagetool`

### Tutorial de instalación

#### Opción A: Paquete `.deb` (Ubuntu, Debian, Linux Mint, Pop!_OS)

```bash
# 64 bits
sudo apt install ./dist/kick-linux_1.1.0_amd64.deb

# 32 bits
sudo apt install ./dist/kick-linux_1.1.0_i386.deb
```

#### Opción B: Paquete `.rpm` (Fedora, RHEL, openSUSE)

```bash
# 64 bits
sudo dnf install ./dist/kick-linux-1.1.0-1.x86_64.rpm

# 32 bits
sudo dnf install ./dist/kick-linux-1.1.0-1.i686.rpm
```

#### Opción C: `AppImage` universal (cualquier distribución Linux)

```bash
# 64 bits
chmod +x ./dist/Kick_Linux-1.1.0-x86_64.AppImage
./dist/Kick_Linux-1.1.0-x86_64.AppImage

# 32 bits
chmod +x ./dist/Kick_Linux-1.1.0-i686.AppImage
./dist/Kick_Linux-1.1.0-i686.AppImage
```

### Compilación desde código fuente

#### Compilar binario local (64 bits)

```bash
cmake -S . -B build-x86_64 -DCMAKE_BUILD_TYPE=Release
cmake --build build-x86_64 -j"$(nproc)"
./build-x86_64/kick-linux
```

#### Compilar binario de 32 bits (`-DKICK_32BIT=ON`)

```bash
cmake -S . -B build-x86 -DCMAKE_BUILD_TYPE=Release -DKICK_32BIT=ON
cmake --build build-x86 -j"$(nproc)"
./build-x86/kick-linux
```

#### Descargar / actualizar dependencias locales en `deps/` (sin `sudo`)

El script `packaging/fetch_deps.sh` descarga y extrae todas las librerías de compilación y ejecución (64 y 32 bits) dentro de `deps/x86_64/` y `deps/x86/` para que tanto `cmake` como `build_packages.sh` funcionen de forma completamente autocontenida:

```bash
./packaging/fetch_deps.sh all      # 64 bits (x86_64) y 32 bits (x86)
./packaging/fetch_deps.sh x86_64   # Solo 64 bits
./packaging/fetch_deps.sh x86      # Solo 32 bits
```

#### Generar paquetes (`.deb`, `.rpm`, `AppImage`)

```bash
./packaging/build_packages.sh all      # Compila y empaqueta x86_64 y x86 en dist/
./packaging/build_packages.sh x86_64   # Solo 64 bits
./packaging/build_packages.sh x86      # Solo 32 bits
```

### Solución de problemas

#### Paquete `.deb` (Ubuntu, Debian, Linux Mint, Pop!_OS)

- **Error `Dependencias insatisfechas: vlc-plugin-base / vlc-plugin-video-output / libvlc5`**:
  En Ubuntu / Linux Mint, habilita el repositorio `universe`, actualiza índices y vuelve a instalar:
  ```bash
  sudo add-apt-repository universe
  sudo apt update
  sudo apt install ./dist/kick-linux_1.1.0_amd64.deb
  ```
  *(Para 32 bits usa `./dist/kick-linux_1.1.0_i386.deb`.)*
  Si `apt` quedó con una instalación rota: `sudo apt --fix-broken install`.
- **Error de hashes (`Hash Sum mismatch`)**:
  ```bash
  sudo rm -rf /var/lib/apt/lists/*
  sudo apt clean
  sudo apt update
  sudo apt install ./dist/kick-linux_1.1.0_amd64.deb
  ```
  Como alternativa, usa `Kick_Linux-1.1.0-x86_64.AppImage`.
- **Aviso de `_apt` (`Permiso denegado`) al instalar un `.deb` local**: es normal cuando el `.deb` está dentro de `/home/...` y no afecta a la instalación.

#### Paquete `.rpm` (Fedora, RHEL, openSUSE)

- **Fedora / RHEL / Rocky / AlmaLinux** (`nothing provides vlc-libs` / `vlc-core`):
  ```bash
  sudo dnf install https://mirrors.rpmfusion.org/free/fedora/rpmfusion-free-release-$(rpm -E %fedora).noarch.rpm
  sudo dnf install vlc-libs vlc-core
  sudo dnf install ./dist/kick-linux-1.1.0-1.x86_64.rpm
  ```
- **openSUSE**:
  ```bash
  sudo zypper install libvlc5 vlc-noX
  sudo zypper install ./dist/kick-linux-1.1.0-1.x86_64.rpm
  ```

#### `AppImage` (todas las distribuciones)

- **Error `AppImages require FUSE to run` / `error loading libfuse.so.2`**:
  - Sin instalar nada: `./dist/Kick_Linux-1.1.0-x86_64.AppImage --appimage-extract-and-run`
  - O instalando FUSE 2: `sudo apt install libfuse2t64 || sudo apt install libfuse2` (Ubuntu/Debian) o `sudo dnf install fuse-libs` (Fedora).
- **Error `Permiso denegado`**: `chmod +x ./dist/Kick_Linux-1.1.0-x86_64.AppImage`.

### Licencia

Distribuido bajo licencia **GPL-3.0-only**. Consulta [LICENSE](LICENSE) y [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

---

<a id="english"></a>
## English

Lightweight native **Kick.com** client for **Linux (`x86_64` and 32-bit `x86`)**, written in C11 for minimal CPU and RAM usage.

### Features

- **Low resource footprint**: Written in C11 with hardware-accelerated SDL2 rendering, FreeType2 with an LRU glyph cache, `libcurl`, and video decoding via `libvlc.so.5` (`dlopen`) supporting **Intel** (Celeron, Pentium, Core), **AMD**, and **NVIDIA** GPUs using **VA-API**, **VDPAU**, or **CPU** fallback automatically.
- **Mouse and touch UI**: Direct click navigation, touch/mouse drag scrolling, mouse wheel support, and draggable scrollbars across live channels, followed channels, VODs, and clips.
- **Persistent login**: Link your account via QR code or browser (`xdg-open`). Session tokens, watch history, and settings are stored in `~/.config/kick-linux/`.
- **VODs and Clips**: Full support for livestreams, VODs (with accurate seek bar), and an optional Clips tab toggleable from **Settings** (recommended for machines with stable video decoding).
- **Multilingual language selector (16 languages)**: **English by default**, with an alphabetically ordered selector in **Settings** displaying each option in its own native language for easy identification: `العربية` (Arabic), `Bahasa Indonesia` (Indonesian), `বাংলা` (Bengali), `Deutsch` (German), `English`, `Español` (Spanish), `Français` (French), `हिन्दी` (Hindi), `Italiano` (Italian), `日本語` (Japanese), `한국어` (Korean), `Português` (Portuguese), `Русский` (Russian), `简体中文` (Simplified Chinese), `繁體中文` (Traditional / Mandarin Chinese), and `اردو` (Urdu). Uses system fallback fonts (such as Noto Sans CJK / Devanagari / Bengali, also auto-detected via `fc-match`) when available.
- **Cross-distro Linux packaging**: Ready-to-use scripts to generate `.deb`, `.rpm`, and `AppImage` packages for both 64-bit (`x86_64`) and 32-bit (`x86`/`i386`/`i686`).

### Project Structure

```text
kick_linux/
├── assets/
│   ├── fonts/          # Fonts (font.ttf, emoji.ttf) and licenses
│   └── icons/          # Application icon (kick-linux.png) and UI icons
├── deps/
│   ├── x86_64/         # Self-contained 64-bit dependencies (SDL2, FreeType, curl, libvlc, VLC plugins, Intel VA-API)
│   └── x86/            # Self-contained 32-bit (i386) dependencies
├── external/
│   ├── jansson/        # JSON parser (bundled)
│   └── webp/           # WebP decoder (bundled)
├── packaging/
│   ├── build_packages.sh
│   └── kick-linux.desktop
├── src/
│   ├── kick/           # Kick REST API client and auth
│   ├── media/          # HLS parser, remote stream, and Linux decoder (libvlc)
│   ├── net/            # HTTP layer using libcurl
│   ├── platform/linux/ # Platform shims, SDL2 window, input, and paths
│   └── ui/             # Screens, thumbnail cache, QR code, and translations
├── CMakeLists.txt
├── LICENSE
├── README.md
└── THIRD_PARTY_NOTICES.md
```

### Dependencies

#### 1. Runtime dependencies (end users)

The generated packages (`.deb`, `.rpm`, and `AppImage` for 64-bit and 32-bit) **already bundle all runtime dependencies** (`SDL2`, `FreeType`, `libcurl`, `libvlc`, VLC plugins, and Intel `VA-API` `iHD`/`i965` drivers) inside `/usr/lib/kick-linux/` (or inside the `AppImage`), so **no external `vlc` or library installation is required** on the target machine.

If you build without the `deps/` directory (system libraries mode), install `libvlc` and its base plugins:

- **Ubuntu / Debian / Linux Mint**:
  ```bash
  sudo apt update
  sudo apt install libsdl2-2.0-0 libfreetype6 libcurl4 libvlc5 vlc-plugin-base vlc-plugin-video-output
  ```
  *(For Intel hardware acceleration, also install `intel-media-va-driver` or `i965-va-driver`.)*
- **Fedora / RHEL**:
  ```bash
  sudo dnf install SDL2 freetype libcurl vlc-libs vlc-core
  ```
- **Arch Linux / Manjaro**:
  ```bash
  sudo pacman -S sdl2 freetype2 curl vlc
  ```

> **Note on AppImage, `.deb`, and `.rpm`**: All 64-bit (`x86_64`) and 32-bit (`i386` / `i686`) formats include the same self-contained bundle built from `deps/`. The `.deb` only declares `Depends: libc6` and the `.rpm` disables `AutoReqProv` to avoid cross-distro dependency conflicts.

#### 2. Build dependencies (development)

- **Standard**: `C11` (`-std=gnu11`), `CMake >= 3.16`, `GCC` or `Clang`.
- **Headers and libraries included in `deps/`** (when `deps/x86_64/` or `deps/x86/` exist, `CMakeLists.txt` uses them automatically without requiring `-dev` packages):
  - `SDL2`, `FreeType 2`, `libcurl`, `libvlc`, VLC plugins, and Intel VA-API drivers.
- **System libraries**: `libdl`, `libpthread`, `libm`.
- **Bundled in `external/`**: `jansson`, `libwebp`, `stb_image.h`, `qrcodegen`.

##### Basic build setup (with `deps/`)

```bash
sudo apt update
sudo apt install build-essential cmake python3
```

If building without `deps/` (linking system libraries):

```bash
sudo apt install pkg-config libsdl2-dev libfreetype-dev libcurl4-openssl-dev
```

##### Cross-compiling 32-bit (`x86` / `i386`) on an `x86_64` host

With `deps/x86/` present, you only need GCC multilib support:

```bash
sudo apt update
sudo apt install gcc-multilib g++-multilib
```

##### Optional packaging tools

- **`.deb`**: `dpkg-deb` (included in `dpkg` on Debian/Ubuntu)
- **`.rpm`**: `rpm` (`sudo apt install rpm`)
- **`AppImage`**: `appimagetool` in `$PATH` or `~/.local/bin/appimagetool`

### Installation Guide

#### Option A: `.deb` package (Ubuntu, Debian, Linux Mint, Pop!_OS)

```bash
# 64-bit
sudo apt install ./dist/kick-linux_1.1.0_amd64.deb

# 32-bit
sudo apt install ./dist/kick-linux_1.1.0_i386.deb
```

#### Option B: `.rpm` package (Fedora, RHEL, openSUSE)

```bash
# 64-bit
sudo dnf install ./dist/kick-linux-1.1.0-1.x86_64.rpm

# 32-bit
sudo dnf install ./dist/kick-linux-1.1.0-1.i686.rpm
```

#### Option C: Universal `AppImage` (any Linux distribution)

```bash
# 64-bit
chmod +x ./dist/Kick_Linux-1.1.0-x86_64.AppImage
./dist/Kick_Linux-1.1.0-x86_64.AppImage

# 32-bit
chmod +x ./dist/Kick_Linux-1.1.0-i686.AppImage
./dist/Kick_Linux-1.1.0-i686.AppImage
```

### Building from Source

#### Build local 64-bit binary

```bash
cmake -S . -B build-x86_64 -DCMAKE_BUILD_TYPE=Release
cmake --build build-x86_64 -j"$(nproc)"
./build-x86_64/kick-linux
```

#### Build 32-bit binary (`-DKICK_32BIT=ON`)

```bash
cmake -S . -B build-x86 -DCMAKE_BUILD_TYPE=Release -DKICK_32BIT=ON
cmake --build build-x86 -j"$(nproc)"
./build-x86/kick-linux
```

#### Fetch / update local dependencies in `deps/` (no `sudo` needed)

```bash
./packaging/fetch_deps.sh all      # 64-bit (x86_64) and 32-bit (x86)
./packaging/fetch_deps.sh x86_64   # 64-bit only
./packaging/fetch_deps.sh x86      # 32-bit only
```

#### Generate packages (`.deb`, `.rpm`, `AppImage`)

```bash
./packaging/build_packages.sh all      # Build and package x86_64 and x86 in dist/
./packaging/build_packages.sh x86_64   # 64-bit only
./packaging/build_packages.sh x86      # 32-bit only
```

### Troubleshooting

#### `.deb` package (Ubuntu, Debian, Linux Mint, Pop!_OS)

- **Unmet dependencies (`vlc-plugin-base` / `vlc-plugin-video-output` / `libvlc5`)**:
  Enable the `universe` repository on Ubuntu / Linux Mint, update indexes, and retry:
  ```bash
  sudo add-apt-repository universe
  sudo apt update
  sudo apt install ./dist/kick-linux_1.1.0_amd64.deb
  ```
  *(For 32-bit use `./dist/kick-linux_1.1.0_i386.deb`.)*
  If `apt` was left in a broken state, run `sudo apt --fix-broken install`.
- **Hash Sum mismatch**:
  ```bash
  sudo rm -rf /var/lib/apt/lists/*
  sudo apt clean
  sudo apt update
  sudo apt install ./dist/kick-linux_1.1.0_amd64.deb
  ```
  Alternatively, use `Kick_Linux-1.1.0-x86_64.AppImage`.
- **`_apt` permission warning on local `.deb`**: harmless when installing from `/home/...`.

#### `.rpm` package (Fedora, RHEL, openSUSE)

- **Fedora / RHEL / Rocky / AlmaLinux** (`nothing provides vlc-libs` / `vlc-core`):
  ```bash
  sudo dnf install https://mirrors.rpmfusion.org/free/fedora/rpmfusion-free-release-$(rpm -E %fedora).noarch.rpm
  sudo dnf install vlc-libs vlc-core
  sudo dnf install ./dist/kick-linux-1.1.0-1.x86_64.rpm
  ```
- **openSUSE**:
  ```bash
  sudo zypper install libvlc5 vlc-noX
  sudo zypper install ./dist/kick-linux-1.1.0-1.x86_64.rpm
  ```

#### `AppImage` (all distributions)

- **`AppImages require FUSE to run` / `error loading libfuse.so.2`**:
  - Run without installing FUSE: `./dist/Kick_Linux-1.1.0-x86_64.AppImage --appimage-extract-and-run`
  - Or install FUSE 2: `sudo apt install libfuse2t64 || sudo apt install libfuse2` (Ubuntu/Debian) or `sudo dnf install fuse-libs` (Fedora).
- **Permission denied**: `chmod +x ./dist/Kick_Linux-1.1.0-x86_64.AppImage`.

### License

Distributed under the **GPL-3.0-only** license. See [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
