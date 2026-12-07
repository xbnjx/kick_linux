#!/usr/bin/env bash
set -euo pipefail

export PATH="${HOME}/.local/bin:${PATH}"
VERSION="1.1.0"
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DIST_DIR="${ROOT_DIR}/dist"
mkdir -p "${DIST_DIR}"

write_launcher() {
    local dst="$1"
    local app_lib_expr="$2"
    local bin_expr="$3"
    cat > "${dst}" <<EOF
#!/bin/sh
APP_LIB=${app_lib_expr}
EXTRA_LIB="\${APP_LIB}/lib"
if [ -d "\${APP_LIB}/fallback-lib" ]; then
    if ! ldconfig -p 2>/dev/null | grep -q "libva\\.so\\.2"; then
        EXTRA_LIB="\${EXTRA_LIB}:\${APP_LIB}/fallback-lib"
    fi
fi
export LD_LIBRARY_PATH="\${EXTRA_LIB}\${LD_LIBRARY_PATH:+:\${LD_LIBRARY_PATH}}"
if [ -d "\${APP_LIB}/vlc/plugins" ]; then
    export VLC_PLUGIN_PATH="\${APP_LIB}/vlc/plugins"
fi
if [ -d "\${APP_LIB}/dri" ] && [ -z "\${LIBVA_DRIVERS_PATH:-}" ]; then
    export LIBVA_DRIVERS_PATH="/usr/lib/x86_64-linux-gnu/dri:/usr/lib/i386-linux-gnu/dri:/usr/lib/dri:/usr/lib64/dri:\${APP_LIB}/dri"
fi
if [ -z "\${CURL_CA_BUNDLE:-}" ] && [ ! -f "/etc/ssl/certs/ca-certificates.crt" ]; then
    for ca in /etc/pki/tls/certs/ca-bundle.crt /etc/ssl/ca-bundle.pem /etc/ssl/cert.pem; do
        if [ -f "\${ca}" ]; then
            export CURL_CA_BUNDLE="\${ca}"
            break
        fi
    done
fi
exec ${bin_expr} "\$@"
EOF
    chmod 0755 "${dst}"
}

build_arch() {
    local arch="$1" # x86_64 or x86
    local cmake_flags=""
    local deb_arch=""
    local rpm_arch=""
    local appimage_arch=""

    if [ "${arch}" = "x86_64" ]; then
        deb_arch="amd64"
        rpm_arch="x86_64"
        appimage_arch="x86_64"
    else
        cmake_flags="-DKICK_32BIT=ON"
        deb_arch="i386"
        rpm_arch="i686"
        appimage_arch="i686"
    fi

    local deps_dir="${ROOT_DIR}/deps/${arch}"
    if [ ! -d "${deps_dir}/lib" ] || [ ! -d "${deps_dir}/vlc/plugins" ]; then
        if [ -x "${ROOT_DIR}/packaging/fetch_deps.sh" ]; then
            echo "Fetching bundled dependencies for ${arch}..."
            "${ROOT_DIR}/packaging/fetch_deps.sh" "${arch}"
        fi
    fi

    local has_bundled=0
    if [ -d "${deps_dir}/lib" ] && [ -d "${deps_dir}/vlc/plugins" ]; then
        has_bundled=1
    fi

    local build_dir="${ROOT_DIR}/build-${arch}"
    local stage_dir="${ROOT_DIR}/stage-${arch}"
    rm -rf "${build_dir}" "${stage_dir}"

    cmake -S "${ROOT_DIR}" -B "${build_dir}" -DCMAKE_BUILD_TYPE=Release ${cmake_flags}
    cmake --build "${build_dir}" -j"$(nproc)"
    DESTDIR="${stage_dir}" cmake --install "${build_dir}" --prefix /usr

    # Keep a copy of the raw ELF binary for AppImage before wrapping /usr/bin/kick-linux
    local raw_bin="${build_dir}/kick-linux"

    if [ "${has_bundled}" -eq 1 ]; then
        local pkg_lib="${stage_dir}/usr/lib/kick-linux"
        mkdir -p "${pkg_lib}/lib" "${pkg_lib}/vlc"
        mv "${stage_dir}/usr/bin/kick-linux" "${pkg_lib}/kick-linux-bin"
        cp -a "${deps_dir}/lib/." "${pkg_lib}/lib/"
        # Remove compile-only unversioned symlinks from runtime bundle
        rm -f "${pkg_lib}/lib/libSDL2.so" "${pkg_lib}/lib/libSDL2-2.0.so" \
              "${pkg_lib}/lib/libfreetype.so" "${pkg_lib}/lib/libcurl.so"
        cp -a "${deps_dir}/vlc/plugins" "${pkg_lib}/vlc/"
        if [ -d "${deps_dir}/fallback-lib" ]; then
            mkdir -p "${pkg_lib}/fallback-lib"
            cp -a "${deps_dir}/fallback-lib/." "${pkg_lib}/fallback-lib/"
        fi
        if [ -d "${deps_dir}/dri" ]; then
            mkdir -p "${pkg_lib}/dri"
            cp -a "${deps_dir}/dri/." "${pkg_lib}/dri/"
        fi
        write_launcher "${stage_dir}/usr/bin/kick-linux" '"/usr/lib/kick-linux"' '"${APP_LIB}/kick-linux-bin"'
    fi

    # 1. Build .deb
    if command -v dpkg-deb >/dev/null 2>&1; then
        local deb_root="${ROOT_DIR}/deb-${arch}"
        rm -rf "${deb_root}"
        cp -a "${stage_dir}" "${deb_root}"
        mkdir -p "${deb_root}/DEBIAN"
        if [ "${has_bundled}" -eq 1 ]; then
            cat > "${deb_root}/DEBIAN/control" <<EOF
Package: kick-linux
Version: ${VERSION}
Section: video
Priority: optional
Architecture: ${deb_arch}
Depends: libc6
Maintainer: Kick Linux Contributors
Description: Lightweight native Kick streaming client for Linux (self-contained)
 Native C11/SDL2/libvlc Kick streaming client for Linux with bundled SDL2,
 FreeType, libcurl, libvlc, VLC plugins, and Intel VA-API drivers.
EOF
        else
            cat > "${deb_root}/DEBIAN/control" <<EOF
Package: kick-linux
Version: ${VERSION}
Section: video
Priority: optional
Architecture: ${deb_arch}
Depends: libsdl2-2.0-0 | libsdl2-compat, libfreetype6, libcurl4 | libcurl4t64, libvlc5 | vlc, vlc-plugin-base | vlc
Recommends: vlc-plugin-video-output
Maintainer: Kick Linux Contributors
Description: Lightweight native Kick streaming client for Linux
 Native C11/SDL2/libvlc Kick streaming client for Linux, built for ultra-low CPU and memory usage.
EOF
        fi
        dpkg-deb --root-owner-group --build "${deb_root}" "${DIST_DIR}/kick-linux_${deb_arch}.deb"
        rm -rf "${deb_root}"
    fi

    # 2. Build .rpm
    if command -v rpmbuild >/dev/null 2>&1; then
        local rpm_top="${ROOT_DIR}/rpmbuild-${arch}"
        rm -rf "${rpm_top}"
        mkdir -p "${rpm_top}"/{BUILD,RPMS,SOURCES,SPECS,SRPMS}
        if [ "${has_bundled}" -eq 1 ]; then
            cat > "${rpm_top}/SPECS/kick-linux.spec" <<EOF
Name:           kick-linux
Version:        ${VERSION}
Release:        1%{?dist}
Summary:        Lightweight native Kick streaming client for Linux (self-contained)
License:        GPL-3.0-only
URL:            https://github.com/xbnjx/kick_linux
AutoReqProv:    no
%define _build_id_links none

%description
Native C11/SDL2/libvlc Kick streaming client for Linux with bundled SDL2,
FreeType, libcurl, libvlc, VLC plugins, and Intel VA-API drivers.

%install
cp -a ${stage_dir}/* %{buildroot}/

%files
/usr/bin/kick-linux
/usr/lib/kick-linux
/usr/share/kick-linux/assets
/usr/share/doc/kick-linux/LICENSE
/usr/share/doc/kick-linux/THIRD_PARTY_NOTICES.md
/usr/share/applications/kick-linux.desktop
/usr/share/icons/hicolor/256x256/apps/kick-linux.png
EOF
        else
            cat > "${rpm_top}/SPECS/kick-linux.spec" <<EOF
Name:           kick-linux
Version:        ${VERSION}
Release:        1%{?dist}
Summary:        Lightweight native Kick streaming client for Linux
License:        GPL-3.0-only
URL:            https://github.com/xbnjx/kick_linux
Recommends:     vlc-libs, vlc-core

%description
Native C11/SDL2/libvlc Kick streaming client for Linux, built for ultra-low CPU and memory usage.

%install
cp -a ${stage_dir}/* %{buildroot}/

%files
/usr/bin/kick-linux
/usr/share/kick-linux/assets
/usr/share/doc/kick-linux/LICENSE
/usr/share/doc/kick-linux/THIRD_PARTY_NOTICES.md
/usr/share/applications/kick-linux.desktop
/usr/share/icons/hicolor/256x256/apps/kick-linux.png
EOF
        fi
        rpmbuild --define "_topdir ${rpm_top}" --target "${rpm_arch}" -bb "${rpm_top}/SPECS/kick-linux.spec"
        local built_rpm
        built_rpm="$(find "${rpm_top}/RPMS" -name "*.rpm" | head -n 1)"
        if [ -n "${built_rpm}" ]; then
            cp "${built_rpm}" "${DIST_DIR}/kick-linux-${rpm_arch}.rpm"
        fi
        rm -rf "${rpm_top}"
    fi

    # 3. Build AppImage (if appimagetool is available)
    if command -v appimagetool >/dev/null 2>&1; then
        local appdir="${ROOT_DIR}/KickLinux-${arch}.AppDir"
        rm -rf "${appdir}"
        mkdir -p "${appdir}/usr/bin" "${appdir}/usr/lib" "${appdir}/usr/share"
        cp -a "${stage_dir}/usr/share/." "${appdir}/usr/share/"
        cp -a "${raw_bin}" "${appdir}/usr/bin/kick-linux"
        chmod 0755 "${appdir}/usr/bin/kick-linux"

        if [ "${has_bundled}" -eq 1 ]; then
            mkdir -p "${appdir}/usr/lib/kick-linux/lib" "${appdir}/usr/lib/kick-linux/vlc"
            cp -a "${deps_dir}/lib/." "${appdir}/usr/lib/kick-linux/lib/"
            rm -f "${appdir}/usr/lib/kick-linux/lib/libSDL2.so" \
                  "${appdir}/usr/lib/kick-linux/lib/libSDL2-2.0.so" \
                  "${appdir}/usr/lib/kick-linux/lib/libfreetype.so" \
                  "${appdir}/usr/lib/kick-linux/lib/libcurl.so"
            cp -a "${deps_dir}/vlc/plugins" "${appdir}/usr/lib/kick-linux/vlc/"
            if [ -d "${deps_dir}/fallback-lib" ]; then
                mkdir -p "${appdir}/usr/lib/kick-linux/fallback-lib"
                cp -a "${deps_dir}/fallback-lib/." "${appdir}/usr/lib/kick-linux/fallback-lib/"
            fi
            if [ -d "${deps_dir}/dri" ]; then
                mkdir -p "${appdir}/usr/lib/kick-linux/dri"
                cp -a "${deps_dir}/dri/." "${appdir}/usr/lib/kick-linux/dri/"
            fi
            cat > "${appdir}/AppRun" <<'EOF'
#!/bin/sh
HERE="$(dirname "$(readlink -f "${0}")")"
APP_LIB="${HERE}/usr/lib/kick-linux"
EXTRA_LIB="${APP_LIB}/lib"
if [ -d "${APP_LIB}/fallback-lib" ]; then
    if ! ldconfig -p 2>/dev/null | grep -q "libva\.so\.2"; then
        EXTRA_LIB="${EXTRA_LIB}:${APP_LIB}/fallback-lib"
    fi
fi
export LD_LIBRARY_PATH="${EXTRA_LIB}${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"
if [ -d "${APP_LIB}/vlc/plugins" ]; then
    export VLC_PLUGIN_PATH="${APP_LIB}/vlc/plugins"
fi
if [ -d "${APP_LIB}/dri" ] && [ -z "${LIBVA_DRIVERS_PATH:-}" ]; then
    export LIBVA_DRIVERS_PATH="/usr/lib/x86_64-linux-gnu/dri:/usr/lib/i386-linux-gnu/dri:/usr/lib/dri:/usr/lib64/dri:${APP_LIB}/dri"
fi
if [ -z "${CURL_CA_BUNDLE:-}" ] && [ ! -f "/etc/ssl/certs/ca-certificates.crt" ]; then
    for ca in /etc/pki/tls/certs/ca-bundle.crt /etc/ssl/ca-bundle.pem /etc/ssl/cert.pem; do
        if [ -f "${ca}" ]; then
            export CURL_CA_BUNDLE="${ca}"
            break
        fi
    done
fi
exec "${HERE}/usr/bin/kick-linux" "$@"
EOF
        else
            # Fallback: bundle from host system libraries
            ldd "${raw_bin}" | awk '/=> \// {print $3}' | grep -vE '/(libc\.so|libm\.so|libpthread\.so|libdl\.so|librt\.so|libstdc\+\+\.so|libgcc_s\.so|ld-linux|libGL|libX11|libxcb|libwayland)' | while read -r lib; do
                cp -Ln "${lib}" "${appdir}/usr/lib/" 2>/dev/null || true
            done
            local vlc_lib_dir=""
            if [ "${arch}" = "x86_64" ] && [ -f "/usr/lib/x86_64-linux-gnu/libvlc.so.5" ]; then
                vlc_lib_dir="/usr/lib/x86_64-linux-gnu"
            elif [ "${arch}" = "x86" ] && [ -f "/usr/lib/i386-linux-gnu/libvlc.so.5" ]; then
                vlc_lib_dir="/usr/lib/i386-linux-gnu"
            fi
            if [ -n "${vlc_lib_dir}" ]; then
                cp -Ln "${vlc_lib_dir}/libvlc.so.5" "${appdir}/usr/lib/" 2>/dev/null || true
                cp -Ln "${vlc_lib_dir}/libvlccore.so.9" "${appdir}/usr/lib/" 2>/dev/null || true
                if [ -d "${vlc_lib_dir}/vlc/plugins" ]; then
                    mkdir -p "${appdir}/usr/lib/vlc"
                    cp -a "${vlc_lib_dir}/vlc/plugins" "${appdir}/usr/lib/vlc/"
                fi
            fi
            cat > "${appdir}/AppRun" <<'EOF'
#!/bin/sh
HERE="$(dirname "$(readlink -f "${0}")")"
export LD_LIBRARY_PATH="${HERE}/usr/lib:${LD_LIBRARY_PATH:-}"
if [ -d "${HERE}/usr/lib/vlc/plugins" ]; then
    export VLC_PLUGIN_PATH="${HERE}/usr/lib/vlc/plugins"
fi
exec "${HERE}/usr/bin/kick-linux" "$@"
EOF
        fi
        chmod 0755 "${appdir}/AppRun"
        cp "${stage_dir}/usr/share/applications/kick-linux.desktop" "${appdir}/kick-linux.desktop"
        cp "${stage_dir}/usr/share/icons/hicolor/256x256/apps/kick-linux.png" "${appdir}/kick-linux.png"
        ARCH="${appimage_arch}" APPIMAGE_EXTRACT_AND_RUN=1 appimagetool --no-appstream "${appdir}" "${DIST_DIR}/Kick_Linux-${appimage_arch}.AppImage"
        rm -rf "${appdir}"
    fi
}

ARCH_ARG="${1:-all}"
if [ "${ARCH_ARG}" = "all" ] || [ "${ARCH_ARG}" = "x86_64" ]; then
    build_arch "x86_64"
fi
if [ "${ARCH_ARG}" = "all" ] || [ "${ARCH_ARG}" = "x86" ]; then
    build_arch "x86"
fi

echo "Packages generated in ${DIST_DIR}:"
ls -lh "${DIST_DIR}"
