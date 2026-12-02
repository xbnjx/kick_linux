# Kick Linux

Cliente nativo y ligero de **Kick.com** para **Linux (`x86_64` y `x86` de 32 bits)**, diseñado en C11 para ofrecer un consumo mínimo de CPU y RAM.

## Características

- **Bajo consumo de recursos**: Escrito en C11 con renderizado SDL2 acelerado por hardware, FreeType2 con caché LRU de glifos, `libcurl` y decodificación de video mediante `libvlc.so.5` (`dlopen`) compatible con **Intel** (Celeron, Pentium, Core), **AMD** y **NVIDIA**, usando **VA-API**, **VDPAU** o decodificación por **CPU** como respaldo automático.
- **Interfaz con ratón y tactil**: Navegación directa por clics, arrastre táctil/ratón sobre el contenido, rueda del ratón y barras de scroll arrastrables en canales en vivo, seguidos, VODs y clips.
- **Inicio de sesión persistente**: Vinculación mediante código QR o navegador (`xdg-open`). La sesión, el historial y los ajustes se guardan en `~/.config/kick-linux/`.
- **VODs y Clips**: Soporte completo para directos, VODs (con barra de tiempo precisa) y pestaña opcional de Clips activable desde **Ajustes** (recomendada para equipos con decodificación estable).
- **Selector de idioma multilingüe (16 idiomas)**: Interfaz en **inglés (`English`) por defecto**, con selector en **Settings / Ajustes** ordenado alfabéticamente y mostrado en el idioma nativo de cada opción para identificarlo fácilmente: `العربية` (Árabe), `Bahasa Indonesia` (Indonesio), `বাংলা` (Bengalí), `Deutsch` (Alemán), `English` (Inglés), `Español`, `Français` (Francés), `हिन्दी` (Hindi), `Italiano`, `日本語` (Japonés), `한국어` (Coreano), `Português` (Portugués), `Русский` (Ruso), `简体中文` (Chino simplificado), `繁體中文` (Chino mandarín / tradicional) y `اردو` (Urdú).
- **Empaquetado multiplataforma Linux**: Scripts listos para generar `.deb`, `.rpm` y `AppImage` para 64 bits (`x86_64`) y 32 bits (`x86`/`i386`/`i686`).

---

## Estructura del proyecto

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

---

## Dependencias

### 1. Dependencias de ejecución (para usuarios finales)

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

### 2. Dependencias de compilación y desarrollo (programación)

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

#### Compilación básica (con `deps/` incluido)

```bash
sudo apt update
sudo apt install build-essential cmake python3
```

Si compilas sin usar `deps/` (enlazando contra librerías del sistema), instala además:

```bash
sudo apt install pkg-config libsdl2-dev libfreetype-dev libcurl4-openssl-dev
```

#### Compilación cruzada para 32 bits (`x86` / `i386`) en un host `x86_64`

Con `deps/x86/` presente solo necesitas el soporte multilib de GCC:

```bash
sudo apt update
sudo apt install gcc-multilib g++-multilib
```

#### Herramientas opcionales para generar paquetes

- **`.deb`**: `dpkg-deb` (incluido en `dpkg` en Debian/Ubuntu)
- **`.rpm`**: `rpm` (`sudo apt install rpm`)
- **`AppImage`**: `appimagetool` en `$PATH` o `~/.local/bin/appimagetool`

---

## Tutorial de instalación

### Opción A: Paquete `.deb` (Ubuntu, Debian, Linux Mint, Pop!_OS)

```bash
# 64 bits
sudo apt install ./dist/kick-linux_1.0.0_amd64.deb

# 32 bits
sudo apt install ./dist/kick-linux_1.0.0_i386.deb
```

### Opción B: Paquete `.rpm` (Fedora, RHEL, openSUSE)

```bash
# 64 bits
sudo dnf install ./dist/kick-linux-1.0.0-1.x86_64.rpm

# 32 bits
sudo dnf install ./dist/kick-linux-1.0.0-1.i686.rpm
```

### Opción C: `AppImage` universal (cualquier distribución Linux)

```bash
# 64 bits
chmod +x ./dist/Kick_Linux-1.0.0-x86_64.AppImage
./dist/Kick_Linux-1.0.0-x86_64.AppImage

# 32 bits
chmod +x ./dist/Kick_Linux-1.0.0-i686.AppImage
./dist/Kick_Linux-1.0.0-i686.AppImage
```

---

## Compilación desde código fuente

### Compilar binario local (64 bits)

```bash
cmake -S . -B build-x86_64 -DCMAKE_BUILD_TYPE=Release
cmake --build build-x86_64 -j"$(nproc)"
./build-x86_64/kick-linux
```

### Compilar binario de 32 bits (`-DKICK_32BIT=ON`)

```bash
cmake -S . -B build-x86 -DCMAKE_BUILD_TYPE=Release -DKICK_32BIT=ON
cmake --build build-x86 -j"$(nproc)"
./build-x86/kick-linux
```

### Descargar / actualizar dependencias locales en `deps/` (sin `sudo`)

El script `packaging/fetch_deps.sh` descarga y extrae todas las librerías de compilación y ejecución (64 y 32 bits) dentro de `deps/x86_64/` y `deps/x86/` para que tanto `cmake` como `build_packages.sh` funcionen de forma completamente autocontenida:

```bash
./packaging/fetch_deps.sh all      # 64 bits (x86_64) y 32 bits (x86)
./packaging/fetch_deps.sh x86_64   # Solo 64 bits
./packaging/fetch_deps.sh x86      # Solo 32 bits
```

### Generar paquetes (`.deb`, `.rpm`, `AppImage`)

```bash
./packaging/build_packages.sh all      # Compila y empaqueta x86_64 y x86 en dist/
./packaging/build_packages.sh x86_64   # Solo 64 bits
./packaging/build_packages.sh x86      # Solo 32 bits
```

---

## Solución de problemas

### Paquete `.deb` (Ubuntu, Debian, Linux Mint, Pop!_OS)

#### Error `Dependencias insatisfechas: vlc-plugin-base / vlc-plugin-video-output / libvlc5 pero no es instalable`

Este error aparece en `apt` (como `Dependencias insatisfechas` / `Unable to satisfy dependencies ... [no choices]`) cuando los paquetes de VLC no están disponibles en los repositorios activos o tienen otro nombre en la distribución:

1. **En Ubuntu / Linux Mint**, `libvlc5`, `vlc-plugin-base` y `vlc-plugin-video-output` están en el repositorio **`universe`**. Habilítalo y actualiza los índices:
   ```bash
   sudo add-apt-repository universe
   sudo apt update
   sudo apt install ./dist/kick-linux_1.0.0_amd64.deb
   ```
   *(Para 32 bits usa `./dist/kick-linux_1.0.0_i386.deb`.)*
2. Si `apt` quedó con una instalación previa rota, repárala antes de reintentar:
   ```bash
   sudo apt --fix-broken install
   ```
3. **Nota**: A partir de esta versión, `vlc-plugin-base` y `vlc-plugin-video-output` están declarados como `Recommends` en el `.deb` (en lugar de `Depends` estricto) y se acepta `libvlc5 | vlc` y `libsdl2-2.0-0 | libsdl2-compat`, de modo que `apt` los instala automáticamente cuando existen pero no bloquea la instalación si tu distribución usa otro empaquetado de plugins.

#### Error de hashes (`Hash Sum mismatch`) al instalar el `.deb` con `apt`

Si al ejecutar `sudo apt install ./kick-linux_1.0.0_amd64.deb` (o `i386`) `apt` muestra errores al obtener archivos por hashes al descargar `libvlc5`, `vlc-plugin-base` o `vlc-plugin-video-output`, suele deberse a una caché de `apt` desactualizada o a un mirror con índices viejos. Límpiala y vuelve a intentar:

```bash
sudo rm -rf /var/lib/apt/lists/*
sudo apt clean
sudo apt update
sudo apt install ./kick-linux_1.0.0_amd64.deb
```

Si el mirror sigue fallando, cambia de servidor de descargas en **Software y actualizaciones** o usa directamente `Kick_Linux-1.0.0-x86_64.AppImage`, que ya incluye `SDL2`, `FreeType`, `libcurl`, `libvlc` y sus plugins.

#### Aviso de `_apt` (`Permiso denegado`) al instalar un `.deb` local

El mensaje `el archivo ... no pudo accederlo el usuario '_apt' - pkgAcquire::Run (13: Permiso denegado)` es normal cuando el `.deb` está dentro de `/home/...` y no afecta a la instalación.

---

### Paquete `.rpm` (Fedora, RHEL, openSUSE)

#### Error `nothing provides vlc-libs` / `vlc-core` / `SDL2`

1. **En Fedora / RHEL / Rocky / AlmaLinux**: `vlc-libs` y `vlc-core` no están en los repositorios oficiales por defecto, sino en **RPM Fusion (free)**. Si `dnf` indica que faltan o el video no se reproduce tras instalar:
   ```bash
   sudo dnf install https://mirrors.rpmfusion.org/free/fedora/rpmfusion-free-release-$(rpm -E %fedora).noarch.rpm
   sudo dnf install vlc-libs vlc-core
   sudo dnf install ./dist/kick-linux-1.0.0-1.x86_64.rpm
   ```
2. **En openSUSE**: los paquetes de VLC y SDL2 usan otros nombres (`libvlc5`, `vlc-noX`, `libSDL2-2_0-0`). El `.rpm` actual usa dependencias automáticas de librerías compartidas (`.so`) y `Recommends` para `vlc-libs` y `vlc-core`, por lo que puedes instalar el soporte de video con:
   ```bash
   sudo zypper install libvlc5 vlc-noX
   sudo zypper install ./dist/kick-linux-1.0.0-1.x86_64.rpm
   ```

---

### `AppImage` (todas las distribuciones)

#### Error `AppImages require FUSE to run` / `error loading libfuse.so.2`

Las distribuciones modernas (Ubuntu 22.04+, Debian 12+, Fedora) no traen `libfuse2` preinstalado. Puedes elegir cualquiera de estas dos soluciones:

- **Opción 1 (sin instalar nada)**: extraer y ejecutar directamente:
  ```bash
  ./dist/Kick_Linux-1.0.0-x86_64.AppImage --appimage-extract-and-run
  ```
- **Opción 2**: instalar FUSE 2:
  ```bash
  # Ubuntu / Debian (24.04+ usa libfuse2t64; versiones anteriores usan libfuse2)
  sudo apt install libfuse2t64 || sudo apt install libfuse2

  # Fedora
  sudo dnf install fuse-libs
  ```

#### Error `Permiso denegado` al abrir el `AppImage`

Asegúrate de darle permiso de ejecución:

```bash
chmod +x ./dist/Kick_Linux-1.0.0-x86_64.AppImage
```

#### El video no se reproduce en el `AppImage` (o error de `GLIBC_2.xx not found`)

- **En `AppImage` de 32 bits (`i686`)**: si fue compilado sin `libvlc5:i386` en el host, dependerá de `libvlc.so.5` del sistema. Instala `libvlc5:i386` y `vlc-plugin-base:i386` (en Debian/Ubuntu) o `vlc-libs.i686` (en Fedora).
- **Error de versión de `GLIBC`**: si ejecutas un `AppImage` compilado en una distribución mucho más reciente sobre un sistema antiguo, compila el binario o genera el paquete localmente siguiendo la sección [Compilación desde código fuente](#compilación-desde-código-fuente).

---

## Licencia

Distribuido bajo licencia **GPL-3.0-only**. Consulta [LICENSE](LICENSE) y [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
