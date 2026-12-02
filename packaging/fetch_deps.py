#!/usr/bin/env python3
"""
Fetch self-contained runtime and compile-time dependencies for Kick Linux
(both x86_64/amd64 and x86/i386) from Debian Bookworm (glibc 2.36) into deps/<arch>/.

No root/sudo privileges required: downloads .deb packages and extracts with dpkg-deb.
"""

import argparse
import gzip
import lzma
import os
import re
import shutil
import subprocess
import sys
import tempfile
import urllib.request
from pathlib import Path

DEBIAN_MIRROR = os.environ.get("KICK_DEBIAN_MIRROR", "https://deb.debian.org/debian")
DEBIAN_SUITE = os.environ.get("KICK_DEBIAN_SUITE", "bookworm")

ARCH_MAP = {
    "x86_64": {"deb_arch": "amd64", "triplet": "x86_64-linux-gnu"},
    "x86": {"deb_arch": "i386", "triplet": "i386-linux-gnu"},
}

# Core host ABI libraries that MUST come from the target system (never bundled in main lib/)
HOST_SYSTEM_LIBS_RE = re.compile(
    r"^("
    r"libc\.so|"
    r"libm\.so|"
    r"libmvec\.so|"
    r"libpthread\.so|"
    r"libdl\.so|"
    r"librt\.so|"
    r"libresolv\.so|"
    r"libnss_.*\.so|"
    r"libutil\.so|"
    r"libanl\.so|"
    r"ld-linux.*\.so|"
    r"libstdc\+\+\.so|"
    r"libgcc_s\.so|"
    r"libgomp\.so|"
    r"libatomic\.so|"
    r"libGL\.so|"
    r"libGLX\.so|"
    r"libGLdispatch\.so|"
    r"libEGL\.so|"
    r"libGLESv.*\.so|"
    r"libOpenGL\.so|"
    r"libdrm.*\.so|"
    r"libgbm\.so|"
    r"libvulkan\.so|"
    r"libX11.*\.so|"
    r"libXext\.so|"
    r"libXau\.so|"
    r"libXdmcp\.so|"
    r"libXrender\.so|"
    r"libXfixes\.so|"
    r"libXcursor\.so|"
    r"libXi\.so|"
    r"libXrandr\.so|"
    r"libXss\.so|"
    r"libXxf86vm\.so|"
    r"libxcb.*\.so|"
    r"libwayland-.*\.so|"
    r"libasound\.so|"
    r"libdbus-1\.so|"
    r"libsystemd\.so|"
    r"libudev\.so|"
    r"libfontconfig\.so|"
    r"libexpat\.so|"
    r"libz\.so\.1|"
    r"libuuid\.so|"
    r"libva\.so|"
    r"libva-drm\.so|"
    r"libva-x11\.so|"
    r"libva-wayland\.so|"
    r"libgmp\.so|"
    r"libthai\.so|"
    r"libharfbuzz\.so|"
    r"libglib-2\.0\.so|"
    r"libgobject-2\.0\.so|"
    r"libgio-2\.0\.so|"
    r"libgmodule-2\.0\.so|"
    r"libpango.*\.so|"
    r"libcairo.*\.so|"
    r"libgdk.*\.so|"
    r"libgtk.*\.so|"
    r"libpixman.*\.so|"
    r"libffi\.so|"
    r"libmount\.so|"
    r"libblkid\.so|"
    r"libselinux\.so|"
    r"libpcre.*\.so|"
    r"libcap\.so|"
    r"libgpg-error\.so|"
    r"libgcrypt\.so|"
    r"liblzma\.so|"
    r"liblz4\.so"
    r")"
)

# Libraries stored in fallback-lib/ (used only if host lacks them, never overriding newer host versions)
FALLBACK_LIBS_RE = re.compile(
    r"^(libva\.so|libva-drm\.so|libva-x11\.so|libva-wayland\.so)"
)

# Curated VLC plugins required by Kick Linux (HLS/HTTPS/VOD/Clips + H.264/H.265/AAC/Opus + vmem + Pulse/ALSA + VA-API)
VLC_PLUGINS_KEEP = {
    "access": {
        "libhttps_plugin.so",
        "libhttp_plugin.so",
        "libaccess_concat_plugin.so",
        "libfilesystem_plugin.so",
        "libidummy_plugin.so",
        "libimem_plugin.so",
        "libtimecode_plugin.so",
    },
    "stream_filter": {
        "libcache_block_plugin.so",
        "libcache_read_plugin.so",
        "libinflate_plugin.so",
        "libprefetch_plugin.so",
        "librecord_plugin.so",
        "libskiptags_plugin.so",
        "libdecomp_plugin.so",
    },
    "demux": {
        "libadaptive_plugin.so",
        "libts_plugin.so",
        "libmp4_plugin.so",
        "libes_plugin.so",
        "libh26x_plugin.so",
        "librawvid_plugin.so",
        "librawaud_plugin.so",
        "libmjpeg_plugin.so",
        "libwav_plugin.so",
        "libmkv_plugin.so",
        "libavformat_plugin.so",
        "libplaylist_plugin.so",
        "libdirectory_demux_plugin.so",
    },
    "keystore": {
        "libmemory_keystore_plugin.so",
    },
    "packetizer": "*",
    "codec": {
        "libavcodec_plugin.so",
        "libfaad_plugin.so",
        "libopus_plugin.so",
        "libmpg123_plugin.so",
        "libaraw_plugin.so",
        "libvaapi_drm_plugin.so",
        "libvaapi_plugin.so",
        "librawvideo_plugin.so",
        "libspudec_plugin.so",
        "libsubsusf_plugin.so",
        "libdvbsub_plugin.so",
        "liba52_plugin.so",
        "libflac_plugin.so",
        "libvorbis_plugin.so",
        "libpng_plugin.so",
        "libjpeg_plugin.so",
    },
    "video_chroma": "*",
    "video_filter": {
        "libvaapi_filters_plugin.so",
        "libdeinterlace_plugin.so",
        "libscale_plugin.so",
        "libcanvas_plugin.so",
        "libcroppadd_plugin.so",
        "libtransform_plugin.so",
    },
    "video_output": {
        "libvmem_plugin.so",
        "libvdummy_plugin.so",
    },
    "audio_output": {
        "libpulse_plugin.so",
        "libalsa_plugin.so",
        "libadummy_plugin.so",
        "libafile_plugin.so",
    },
    "audio_mixer": "*",
    "audio_filter": {
        "libaudio_format_plugin.so",
        "libtrivial_channel_mixer_plugin.so",
        "libsimple_channel_mixer_plugin.so",
        "libdolby_surround_decoder_plugin.so",
        "libsoxr_plugin.so",
        "libsamplerate_plugin.so",
        "libugly_resampler_plugin.so",
        "libscaletempo_plugin.so",
        "libscaletempo_pitch_plugin.so",
        "libnormvol_plugin.so",
        "libgain_plugin.so",
        "libremap_plugin.so",
        "libtospdif_plugin.so",
    },
    "misc": {
        "libgnutls_plugin.so",
        "libxml_plugin.so",
        "libxdg_plugin.so",
        "libdbus_screensaver_plugin.so",
    },
    "logger": "*",
}

# Initial seed packages to fetch
SEED_DEV_PKGS = [
    "libsdl2-dev",
    "libfreetype-dev",
    "libcurl4-openssl-dev",
]

SEED_RUNTIME_PKGS = [
    "libsdl2-2.0-0",
    "libfreetype6",
    "libcurl4",
    "libvlc5",
    "libvlccore9",
    "vlc-plugin-base",
    "vlc-plugin-video-output",
    "intel-media-va-driver",
    "i965-va-driver",
    "libva2",
    "libva-drm2",
    "libva-x11-2",
    "libva-wayland2",
]


def download_file(url: str, dest: Path) -> Path:
    dest.parent.mkdir(parents=True, exist_ok=True)
    if dest.exists() and dest.stat().st_size > 0:
        return dest
    tmp = dest.with_suffix(dest.suffix + ".part")
    req = urllib.request.Request(url, headers={"User-Agent": "kick-linux-fetch-deps/1.0"})
    with urllib.request.urlopen(req, timeout=60) as resp, open(tmp, "wb") as out:
        shutil.copyfileobj(resp, out)
    tmp.replace(dest)
    return dest


def load_packages_index(cache_dir: Path, deb_arch: str) -> dict:
    """Parse Debian Packages.xz into {pkg_name: {Filename, Depends, ...}}."""
    idx_path = cache_dir / f"Packages-{DEBIAN_SUITE}-{deb_arch}.xz"
    url = f"{DEBIAN_MIRROR}/dists/{DEBIAN_SUITE}/main/binary-{deb_arch}/Packages.xz"
    print(f"  [index] {url}")
    download_file(url, idx_path)

    pkgs = {}
    with lzma.open(idx_path, "rt", encoding="utf-8", errors="replace") as f:
        cur = {}
        for line in f:
            line = line.rstrip("\n")
            if not line:
                if "Package" in cur:
                    pkgs[cur["Package"]] = cur
                cur = {}
            elif not line.startswith(" ") and ":" in line:
                k, v = line.split(":", 1)
                cur[k.strip()] = v.strip()
        if "Package" in cur:
            pkgs[cur["Package"]] = cur
    return pkgs


def load_contents_index(cache_dir: Path, deb_arch: str, triplet: str) -> dict:
    """Parse Debian Contents-<arch>.gz to map soname -> package name."""
    cnt_path = cache_dir / f"Contents-{DEBIAN_SUITE}-{deb_arch}.gz"
    url = f"{DEBIAN_MIRROR}/dists/{DEBIAN_SUITE}/main/Contents-{deb_arch}.gz"
    print(f"  [contents] {url}")
    download_file(url, cnt_path)

    soname_to_pkg = {}
    prefixes = (
        f"usr/lib/{triplet}/",
        f"lib/{triplet}/",
        f"usr/lib/{triplet}/pulseaudio/",
        f"usr/lib/{triplet}/blas/",
        f"usr/lib/{triplet}/lapack/",
    )
    with gzip.open(cnt_path, "rt", encoding="utf-8", errors="replace") as f:
        for line in f:
            if ".so" not in line:
                continue
            parts = line.rsplit(None, 1)
            if len(parts) != 2:
                continue
            filepath, pkg_list = parts
            if not filepath.startswith(prefixes):
                continue
            base = os.path.basename(filepath)
            if ".so" not in base:
                continue
            # Prefer first package that isn't a -dbg/-dev/alt variant
            candidates = [p.split("/")[-1] for p in pkg_list.split(",")]
            chosen = None
            for c in candidates:
                if not c.endswith(("-dev", "-dbg", "-dbgsym")):
                    chosen = c
                    break
            if not chosen:
                chosen = candidates[0]
            # Don't overwrite main lib with a sub-directory variant if already mapped
            if base not in soname_to_pkg or filepath.count("/") <= 3:
                soname_to_pkg[base] = chosen
    return soname_to_pkg


def read_dt_needed(elf_path: Path) -> list:
    env = os.environ.copy()
    env["LC_ALL"] = "C"
    res = subprocess.run(
        ["readelf", "-d", str(elf_path)],
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
        text=True,
        env=env,
    )
    needed = []
    for line in res.stdout.splitlines():
        m = re.search(r"\(NEEDED\)\s+.*\[([^\]]+)\]", line)
        if m:
            needed.append(m.group(1))
    return needed


def extract_deb(cache_dir: Path, pkgs: dict, pkg_name: str, extract_root: Path) -> Path:
    if pkg_name not in pkgs:
        raise RuntimeError(f"Package '{pkg_name}' not found in Debian {DEBIAN_SUITE} index")
    rel_filename = pkgs[pkg_name]["Filename"]
    deb_file = cache_dir / "debs" / os.path.basename(rel_filename)
    url = f"{DEBIAN_MIRROR}/{rel_filename}"
    download_file(url, deb_file)
    pkg_dir = extract_root / pkg_name
    if not pkg_dir.exists():
        pkg_dir.mkdir(parents=True, exist_ok=True)
        subprocess.run(["dpkg-deb", "-x", str(deb_file), str(pkg_dir)], check=True)
    return pkg_dir


def copy_lib_with_targets(src: Path, dst_dir: Path) -> None:
    """Copy a shared library (resolving symlinks to actual real file under the requested soname)."""
    dst_dir.mkdir(parents=True, exist_ok=True)
    dst = dst_dir / src.name
    if dst.exists():
        return
    # Resolve symlink chain within the extracted package tree
    target = src
    seen = set()
    while target.is_symlink():
        if target in seen:
            break
        seen.add(target)
        link_to = os.readlink(target)
        if os.path.isabs(link_to):
            # Look inside the same extracted package root
            parts = target.parts
            # Find 'usr' or 'lib' anchor
            candidate = target.parent / os.path.basename(link_to)
            target = candidate
        else:
            target = (target.parent / link_to).resolve() if (target.parent / link_to).exists() else target.parent / link_to
    if target.exists() and target.is_file():
        real_name = target.name
        real_dst = dst_dir / real_name
        if not real_dst.exists():
            shutil.copy2(target, real_dst)
        if real_name != src.name and not dst.exists():
            os.symlink(real_name, dst)
    elif src.exists():
        shutil.copy2(src, dst, follow_symlinks=True)


def find_so_in_tree(tree: Path, soname: str, triplet: str) -> Path | None:
    search_dirs = [
        tree / "usr" / "lib" / triplet,
        tree / "lib" / triplet,
        tree / "usr" / "lib" / triplet / "pulseaudio",
        tree / "usr" / "lib" / triplet / "blas",
        tree / "usr" / "lib" / triplet / "lapack",
        tree / "usr" / "lib",
    ]
    for d in search_dirs:
        cand = d / soname
        if cand.exists() or cand.is_symlink():
            return cand
    for cand in tree.rglob(soname):
        if cand.exists() or cand.is_symlink():
            return cand
    return None


def fetch_arch(root_dir: Path, arch: str, cache_dir: Path) -> None:
    info = ARCH_MAP[arch]
    deb_arch = info["deb_arch"]
    triplet = info["triplet"]
    out_dir = root_dir / "deps" / arch

    print(f"\n=== Fetching self-contained dependencies for {arch} ({deb_arch}) ===")
    pkgs = load_packages_index(cache_dir, deb_arch)
    soname_to_pkg = load_contents_index(cache_dir, deb_arch, triplet)

    if out_dir.exists():
        shutil.rmtree(out_dir)
    lib_dir = out_dir / "lib"
    fallback_dir = out_dir / "fallback-lib"
    inc_dir = out_dir / "include"
    vlc_plugins_dir = out_dir / "vlc" / "plugins"
    dri_dir = out_dir / "dri"
    for d in (lib_dir, fallback_dir, inc_dir, vlc_plugins_dir, dri_dir):
        d.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory(prefix=f"kick-deps-{arch}-") as tmpdir:
        extract_root = Path(tmpdir)
        extracted_trees = {}

        def get_pkg(pkg_name: str) -> Path:
            if pkg_name not in extracted_trees:
                print(f"  [deb] {pkg_name} ({deb_arch})")
                extracted_trees[pkg_name] = extract_deb(cache_dir, pkgs, pkg_name, extract_root)
            return extracted_trees[pkg_name]

        # 1. Extract dev headers & link symlinks (.so)
        for pkg in SEED_DEV_PKGS:
            tree = get_pkg(pkg)
            usr_inc = tree / "usr" / "include"
            if usr_inc.exists():
                for item in usr_inc.iterdir():
                    if item.name == triplet:
                        # Copy multiarch headers (e.g. curl/ or SDL2/) directly into include/
                        shutil.copytree(item, inc_dir, dirs_exist_ok=True)
                    else:
                        dst = inc_dir / item.name
                        if item.is_dir():
                            shutil.copytree(item, dst, dirs_exist_ok=True)
                        else:
                            shutil.copy2(item, dst)
            # Also copy unversioned .so link symlinks (libSDL2.so, libfreetype.so, libcurl.so)
            lib_src = tree / "usr" / "lib" / triplet
            if lib_src.exists():
                for so in lib_src.glob("*.so"):
                    if so.name in ("libSDL2.so", "libSDL2-2.0.so", "libfreetype.so", "libcurl.so"):
                        link_target = os.readlink(so) if so.is_symlink() else so.name
                        base_target = os.path.basename(link_target)
                        dst = lib_dir / so.name
                        if not dst.exists():
                            os.symlink(base_target, dst)

        # 2. Extract core runtime packages
        for pkg in SEED_RUNTIME_PKGS:
            if pkg in pkgs:
                get_pkg(pkg)
            else:
                print(f"  [warn] optional package {pkg} not found for {deb_arch}")

        # Copy primary runtime .so libraries
        primary_sonames = [
            "libSDL2-2.0.so.0",
            "libfreetype.so.6",
            "libcurl.so.4",
            "libvlc.so.5",
            "libvlccore.so.9",
        ]
        for soname in primary_sonames:
            found = None
            for tree in extracted_trees.values():
                found = find_so_in_tree(tree, soname, triplet)
                if found:
                    break
            if not found:
                raise RuntimeError(f"Primary library {soname} not found in seed packages!")
            copy_lib_with_targets(found, lib_dir)

        # Fix unversioned link symlinks to point to the actual copied SONAMEs
        link_map = {
            "libSDL2.so": "libSDL2-2.0.so.0",
            "libSDL2-2.0.so": "libSDL2-2.0.so.0",
            "libfreetype.so": "libfreetype.so.6",
            "libcurl.so": "libcurl.so.4",
        }
        for lname, target in link_map.items():
            lp = lib_dir / lname
            if lp.exists() or lp.is_symlink():
                lp.unlink()
            os.symlink(target, lp)

        # Copy fallback VA-API libraries (used only if target system lacks libva2)
        for va_soname in ("libva.so.2", "libva-drm.so.2", "libva-x11.so.2", "libva-wayland.so.2"):
            for tree in extracted_trees.values():
                found = find_so_in_tree(tree, va_soname, triplet)
                if found:
                    copy_lib_with_targets(found, fallback_dir)
                    break

        # 3. Copy curated VLC plugins
        plugin_count = 0
        for pkg in ("vlc-plugin-base", "vlc-plugin-video-output"):
            if pkg not in extracted_trees:
                continue
            src_plugins = extracted_trees[pkg] / "usr" / "lib" / triplet / "vlc" / "plugins"
            if not src_plugins.exists():
                continue
            for cat_dir in src_plugins.iterdir():
                if not cat_dir.is_dir():
                    continue
                cat = cat_dir.name
                if cat not in VLC_PLUGINS_KEEP:
                    continue
                keep = VLC_PLUGINS_KEEP[cat]
                dst_cat = vlc_plugins_dir / cat
                dst_cat.mkdir(parents=True, exist_ok=True)
                for pfile in cat_dir.glob("*.so"):
                    if keep == "*" or pfile.name in keep:
                        shutil.copy2(pfile, dst_cat / pfile.name)
                        plugin_count += 1
        print(f"  [vlc] copied {plugin_count} curated VLC plugins")

        # 4. Copy Intel VA-API drivers into dri/
        for pkg in ("intel-media-va-driver", "i965-va-driver"):
            if pkg not in extracted_trees:
                continue
            src_dri = extracted_trees[pkg] / "usr" / "lib" / triplet / "dri"
            if src_dri.exists():
                for drv in src_dri.glob("*_drv_video.so"):
                    copy_lib_with_targets(drv, dri_dir)
                    print(f"  [dri] copied {drv.name}")

        # 5. Recursively resolve ALL DT_NEEDED shared libraries across lib/, vlc/plugins/, dri/
        scanned = set()
        unresolved = set()

        while True:
            to_scan = []
            for d in (lib_dir, vlc_plugins_dir, dri_dir):
                for elf in d.rglob("*.so*"):
                    if elf.is_file() and not elf.is_symlink() and elf not in scanned:
                        to_scan.append(elf)
            if not to_scan:
                break

            for elf in to_scan:
                scanned.add(elf)
                for soname in read_dt_needed(elf):
                    if HOST_SYSTEM_LIBS_RE.match(soname):
                        continue
                    if (lib_dir / soname).exists() or (lib_dir / soname).is_symlink():
                        continue
                    if soname in unresolved:
                        continue

                    # Search already-extracted packages first
                    found = None
                    for tree in extracted_trees.values():
                        found = find_so_in_tree(tree, soname, triplet)
                        if found:
                            break
                    if not found:
                        pkg_name = soname_to_pkg.get(soname)
                        if not pkg_name:
                            # Fallback: strip minor version or search Contents prefix
                            for k, v in soname_to_pkg.items():
                                if k == soname:
                                    pkg_name = v
                                    break
                        if pkg_name and pkg_name in pkgs:
                            tree = get_pkg(pkg_name)
                            found = find_so_in_tree(tree, soname, triplet)

                    if found:
                        copy_lib_with_targets(found, lib_dir)
                    else:
                        print(f"  [warn] unresolved DT_NEEDED: {soname} (required by {elf.name})")
                        unresolved.add(soname)

        # Ensure libvlc_pulse helper library if present in vlc-plugin-base
        for pkg in ("vlc-plugin-base", "vlc-plugin-video-output"):
            if pkg not in extracted_trees:
                continue
            vlc_root = extracted_trees[pkg] / "usr" / "lib" / triplet / "vlc"
            if vlc_root.exists():
                for helper in vlc_root.glob("libvlc_*.so*"):
                    copy_lib_with_targets(helper, lib_dir)
                    # Scan helper's deps too
                    for soname in read_dt_needed(helper):
                        if HOST_SYSTEM_LIBS_RE.match(soname):
                            continue
                        if (lib_dir / soname).exists() or (lib_dir / soname).is_symlink():
                            continue
                        pkg_name = soname_to_pkg.get(soname)
                        if pkg_name and pkg_name in pkgs:
                            tree = get_pkg(pkg_name)
                            found = find_so_in_tree(tree, soname, triplet)
                            if found:
                                copy_lib_with_targets(found, lib_dir)

        # Summary
        total_bytes = sum(f.stat().st_size for f in out_dir.rglob("*") if f.is_file() and not f.is_symlink())
        lib_count = sum(1 for f in lib_dir.iterdir() if f.is_file() and not f.is_symlink())
        print(
            f"=== Done {arch}: {lib_count} libraries, {plugin_count} VLC plugins, "
            f"{total_bytes / (1024 * 1024):.1f} MiB total in {out_dir} ==="
        )
        if unresolved:
            print(f"  [WARN] Unresolved non-system libraries for {arch}: {sorted(unresolved)}")


def main() -> int:
    parser = argparse.ArgumentParser(description="Fetch self-contained Kick Linux deps")
    parser.add_argument(
        "arch",
        nargs="?",
        default="all",
        choices=["all", "x86_64", "x86"],
        help="Target architecture (default: all)",
    )
    args = parser.parse_args()

    root_dir = Path(__file__).resolve().parent.parent
    cache_dir = root_dir / "deps" / ".cache"
    cache_dir.mkdir(parents=True, exist_ok=True)

    archs = ["x86_64", "x86"] if args.arch == "all" else [args.arch]
    for a in archs:
        fetch_arch(root_dir, a, cache_dir)
    return 0


if __name__ == "__main__":
    sys.exit(main())
