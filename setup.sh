#!/usr/bin/env bash
# ReLink-LinuxMac: Project ReLink on Linux. Installs what the build needs, downloads the release files it uses, asks for your copy of the
# game and builds it into a folder you play from. Ubuntu/Debian, Fedora/Nobara and Arch (and their relatives).
#
#   ./setup.sh                 everything, asking as it goes
#   ./setup.sh --help          the options (the README's "Linux" section has the testing phases they belong to)
#
# Nothing of the game is downloaded: the game is built from your own .nup (or its exefs and romfs folders).
#
# (macOS, Apple Silicon: the same steps with Homebrew's packages)

# (macOS) its own bash is 3.2 and this script is bash 4's (mapfile, empty arrays under set -u): Homebrew's bash runs it
# (--print-deps needs none of it, and runs on 3.2)
if [ "$(uname -s)" = Darwin ] && [ "${BASH_VERSINFO[0]}" -lt 4 ] && [[ " $* " != *" --print-deps "* ]]; then
    BREW_BIN="$(command -v brew || true)"
    for b in /opt/homebrew/bin/brew /usr/local/bin/brew; do [ -n "$BREW_BIN" ] || { [ -x "$b" ] && BREW_BIN="$b"; }; done
    if [ -z "$BREW_BIN" ]; then
        echo "setup.sh needs Homebrew on macOS (https://brew.sh). Install it with the command on that page, then run ./setup.sh again." >&2
        exit 1
    fi
    NEW_BASH="$("$BREW_BIN" --prefix)/bin/bash"
    if [ ! -x "$NEW_BASH" ]; then
        case " $* " in *" --skip-deps "*) echo "macOS's bash is 3.2, older than setup.sh needs: brew install bash, then run it again" >&2; exit 1 ;; esac
        echo "macOS's own bash is 3.2, older than setup.sh needs: it runs on Homebrew's (brew install bash)."
        case " $* " in
            *" -y "*|*" --yes "*) ;;
            *) [ -t 0 ] || { echo "run ./setup.sh -y to install it without a question, or brew install bash" >&2; exit 1; }
               read -r -p "Install Homebrew's bash now? (y/n) [y]: " answer || answer=n
               case "${answer:-y}" in [Yy]*) ;; *) exit 1 ;; esac ;;
        esac
        "$BREW_BIN" install bash || { echo "brew install bash failed (above)" >&2; exit 1; }
    fi
    exec "$NEW_BASH" "$0" "$@"
fi
set -euo pipefail

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
STATE="${RELINK_STATE:-$REPO/.relink}"          # (the venv, the downloads, the headers, your choices: .gitignore'd)
VENV="$STATE/venv"
CONFIG="$STATE/config"
PARTS_REPO="${RELINK_PARTS_REPO:-pixl27/ProjectReLink}"
# (the release whose files go with this checkout: the launcher's version, which upstream raises with every release)
PARTS_TAG="${RELINK_PARTS_TAG-v$(grep -m1 -o '<Version>[^<]*' "$REPO/launcher/ReLink.csproj" 2>/dev/null | sed 's/<Version>//' || true)}"
[ "$PARTS_TAG" != "v" ] || PARTS_TAG=""
LANGUAGES="en-US en-GB fr fr-CA de it es es-419 pt-BR nl pl ru ja ko zh-Hans zh-Hant"   # (nx2/make_game.py LANGUAGES)

ASSUME_YES=0 SKIP_DEPS=0 NO_BUILD=0 SELFTEST=0 UPDATE=0 PRINT_DEPS=0
GAME="" OUT="" LANGUAGE="" JOBS="" DESKTOP=""

usage() {
    cat <<EOF
Usage: ./setup.sh [options]

Installs the build's packages, makes a Python environment in .relink/, downloads the release files the build uses
(the play profile and the Vulkan headers, from $PARTS_REPO ${PARTS_TAG:-latest}), checks this PC, asks for your
copy of the game and builds it.

  --nup <path>        your game: a .nup file, or a folder that holds its exefs and romfs folders (asked otherwise)
  --out <folder>      where the game is built (asked otherwise; default ~/Games/ReLink)
  --language <code>   the game's language (default en-US): $LANGUAGES
  --jobs <n>          compilers at once (default: as many as the memory allows)
  -y, --yes           ask nothing: packages installed without a question, defaults taken
  --skip-deps         install no packages (they are still checked)
  --no-build          stop once everything is installed and checked (testing phase 0)
  --selftest          build and check what can be built without the game, then stop (testing phase 1)
  --update            build the folder of your last build again, with this checkout (after a git pull)
  --desktop | --no-desktop   add (or not) a "Project ReLink" entry to your applications menu (asked otherwise)
  --print-deps        print this distribution's package list and stop
  -h, --help          this text

Environment: RELINK_PARTS_TAG / RELINK_PARTS_REPO choose the release files; RELINK_STATE moves .relink/.
EOF
}

value() { [ -n "${2:-}" ] || { echo "$1 needs a value (./setup.sh --help)" >&2; exit 2; }; }
while [ $# -gt 0 ]; do
    case "$1" in
        --nup|--game) value "$1" "${2:-}"; GAME="$2"; shift ;;
        --out) value "$1" "${2:-}"; OUT="$2"; shift ;;
        --language) value "$1" "${2:-}"; LANGUAGE="$2"; shift ;;
        --jobs) value "$1" "${2:-}"; [[ "$2" =~ ^[0-9]+$ ]] || { echo "--jobs needs a number" >&2; exit 2; }; JOBS="$2"; shift ;;
        -y|--yes) ASSUME_YES=1 ;;
        --skip-deps) SKIP_DEPS=1 ;;
        --no-build) NO_BUILD=1 ;;
        --selftest) SELFTEST=1 ;;
        --update) UPDATE=1 ;;
        --desktop) DESKTOP=1 ;;
        --no-desktop) DESKTOP=0 ;;
        --print-deps) PRINT_DEPS=1 ;;
        -h|--help) usage; exit 0 ;;
        *) echo "Unknown option: $1 (./setup.sh --help)" >&2; exit 2 ;;
    esac
    shift
done

# ---- output ----
if [ -t 1 ]; then B=$'\e[1m' G=$'\e[32m' Y=$'\e[33m' R=$'\e[31m' N=$'\e[0m'; else B="" G="" Y="" R="" N=""; fi
step() { printf '\n%s==> %s%s\n' "$B" "$*" "$N"; }
ok()   { printf '  %sok%s    %s\n' "$G" "$N" "$*"; }
warn() { printf '  %swarn%s  %s\n' "$Y" "$N" "$*"; WARNINGS=$((WARNINGS + 1)); }
die()  { printf '\n%serror:%s %s\n' "$R" "$N" "$*" >&2; exit 1; }
WARNINGS=0
interactive() { [ -t 0 ] && [ "$ASSUME_YES" = 0 ]; }
ask() {   # ask <question> <default>: the answer in REPLY (the default when nothing is typed, or when nothing can be asked)
    REPLY="$2"
    if interactive; then
        read -r -p "$1${2:+ [$2]}: " REPLY || true
        REPLY="${REPLY:-$2}"
    fi
}
yes_no() {   # yes_no <question> <y|n>
    ask "$1 (y/n)" "$2"
    case "$REPLY" in [Yy]*) return 0 ;; *) return 1 ;; esac
}

# ---- the distribution ----
FAMILY="" PRETTY="" ID="" ID_LIKE=""
PYTHON=python3   # (the Python the environment is made with)
if [ "$(uname -s)" = Darwin ]; then   # (macOS: Homebrew is its package manager, before any os-release)
    FAMILY=macos
    PRETTY_NAME="macOS $(sw_vers -productVersion) ($(uname -m))"
elif [ -r /etc/os-release ]; then . /etc/os-release; fi
PRETTY="${PRETTY_NAME:-${ID:-unknown}}"
for id in $ID $ID_LIKE; do
    case "$id" in
        arch|archarm|manjaro|endeavouros|cachyos|garuda|artix) FAMILY=arch; break ;;
        fedora|nobara|ultramarine|rhel|centos|almalinux|rocky) FAMILY=fedora; break ;;
        debian|ubuntu|linuxmint|pop|elementary|zorin|neon|kali|raspbian) FAMILY=debian; break ;;
    esac
done

# (what the build needs on each: clang and lld; the C++ library's static archive, which relink_vk.so links in; Python with
# venv; FFmpeg's development files; and at run time SDL 2 (or sdl2-compat over SDL 3) and the Vulkan loader. vulkan-tools
# for the GPU check. Your GPU's own Vulkan driver is yours to have: Mesa or NVIDIA's)
DEBIAN_PKGS=(clang lld g++ libc6-dev pkg-config python3 python3-venv git ca-certificates
             libavcodec-dev libavutil-dev libswscale-dev libswresample-dev libsdl2-2.0-0 libvulkan1 vulkan-tools)
FEDORA_PKGS=(clang lld gcc-c++ libstdc++-static glibc-devel pkgconf-pkg-config python3 git-core ca-certificates
             'pkgconfig(libavcodec)' 'pkgconfig(libavutil)' 'pkgconfig(libswscale)' 'pkgconfig(libswresample)'
             'libSDL2-2.0.so.0()(64bit)' 'libvulkan.so.1()(64bit)' vulkan-tools)
ARCH_PKGS=(clang lld gcc pkgconf python git ca-certificates ffmpeg sdl2 vulkan-icd-loader vulkan-tools)

# (macOS, Homebrew: bash 4 or newer for this script; LLVM's clang (keg-only, put first on PATH for the build: Apple's clang cannot read the release's play
# profile; Apple's ld links), FFmpeg, SDL 3 with sdl2-compat, pkg-config. Python 3.13 when python3 is not 3.10-3.13. The Vulkan
# loader and the KosmicKrisp driver when neither is installed yet (LunarG's SDK brings both into /usr/local): Homebrew's
# vulkan-loader and mesa (KosmicKrisp, with MoltenVK), and vulkan-tools for the GPU check)
MACOS_PKGS=(bash llvm pkgconf ffmpeg sdl3 sdl2-compat)   # (bash: setup.sh's own, macOS's being 3.2)
MACOS_VULKAN_PKGS=(vulkan-loader mesa vulkan-tools)

brew_prefix() { brew --prefix 2>/dev/null || { [ -d /opt/homebrew ] && echo /opt/homebrew; } || echo /usr/local; }
py_fits() { "$1" -I -c 'import sys; sys.exit(not ((3, 10) <= sys.version_info[:2] <= (3, 13)))' 2>/dev/null; }
macos_python() {   # (python3 when it is 3.10-3.13, which the build's modules have wheels for; else Homebrew's 3.13)
    if command -v python3 >/dev/null && py_fits python3; then echo python3; else echo "$(brew_prefix)/opt/python@3.13/bin/python3.13"; fi
}
vulkan_dirs() { printf '%s\n' /usr/local/share/vulkan/icd.d /usr/local/etc/vulkan/icd.d "$(brew_prefix)/share/vulkan/icd.d" \
    "$(brew_prefix)/etc/vulkan/icd.d" "$HOME/.local/share/vulkan/icd.d"; }
vulkan_loader() { local d; for d in /usr/local/lib "$(brew_prefix)/lib"; do [ -e "$d/libvulkan.1.dylib" ] && { echo "$d/libvulkan.1.dylib"; return 0; }; done; return 1; }
kosmickrisp_icd() {   # (the driver's manifest, LunarG's or Mesa's)
    local d f
    while read -r d; do
        for f in "$d"/*.json; do [ -f "$f" ] && grep -qi kosmickrisp "$f" && { echo "$f"; return 0; }; done
    done < <(vulkan_dirs)
    return 1
}

packages() {
    case "$FAMILY" in
        debian) printf '%s\n' "${DEBIAN_PKGS[@]}" ;;
        fedora) printf '%s\n' "${FEDORA_PKGS[@]}" ;;
        arch) printf '%s\n' "${ARCH_PKGS[@]}" ;;
        macos)
            printf '%s\n' "${MACOS_PKGS[@]}"
            [ "$(macos_python)" = python3 ] || echo python@3.13
            { vulkan_loader >/dev/null && kosmickrisp_icd >/dev/null; } || printf '%s\n' "${MACOS_VULKAN_PKGS[@]}" ;;
    esac
}

if [ "$PRINT_DEPS" = 1 ]; then
    [ -n "$FAMILY" ] || die "$PRETTY is not one of the families setup.sh knows (Debian/Ubuntu, Fedora, Arch)."
    packages
    exit 0
fi

as_root() {
    if [ "$(id -u)" = 0 ]; then "$@"
    elif command -v sudo >/dev/null; then sudo "$@"
    elif command -v doas >/dev/null; then doas "$@"
    else die "Installing packages needs root: run as root, or install sudo. The list: ./setup.sh --print-deps"
    fi
}

missing_packages() {   # (the ones not installed yet: nothing asked of sudo when all are there)
    local p
    case "$FAMILY" in
        debian) for p in "$@"; do [[ "$(dpkg-query -W -f='${Status}' "$p" 2>/dev/null)" == *"install ok installed"* ]] || echo "$p"; done ;;
        fedora) for p in "$@"; do rpm -q --whatprovides "$p" >/dev/null 2>&1 || echo "$p"; done ;;
        arch) pacman -T "$@" 2>/dev/null || true ;;   # (prints what no installed package provides)
        macos) for p in "$@"; do brew list --formula --versions "$p" >/dev/null 2>&1 || echo "$p"; done ;;
    esac
}

install_deps() {
    step "Packages for $PRETTY"
    [ -n "$FAMILY" ] || die "$PRETTY is not one of the families setup.sh knows (Debian/Ubuntu, Fedora, Arch). Install clang, lld, the C++ library's static archive, Python 3 with venv, FFmpeg's development files, SDL 2 and the Vulkan loader yourself, then run ./setup.sh --skip-deps"
    local list need yes=""
    mapfile -t list < <(packages)
    mapfile -t need < <(missing_packages "${list[@]}")
    if [ ${#need[@]} -eq 0 ]; then ok "all installed: ${list[*]}"; return 0; fi
    if [ -e /run/ostree-booted ]; then
        die "This is an image-based system (Silverblue, Kinoite, Bazzite...): packages are not installed with dnf here. Run setup.sh inside a Fedora toolbox (toolbox create && toolbox enter), where it installs into the container, and start the game from the toolbox too (it uses the toolbox's FFmpeg). Missing: ${need[*]}"
    fi
    echo "  to install: ${need[*]}"
    case "$FAMILY" in
        macos)   # (Homebrew, as your own user: it refuses root, and asks for nothing)
            command -v brew >/dev/null || die "Homebrew is not installed (https://brew.sh): install it, then run ./setup.sh again"
            if [ "$ASSUME_YES" = 0 ]; then   # (asked, as apt and dnf ask; with no terminal to ask on, -y says yes)
                interactive || die "not installed (no terminal to ask on: ./setup.sh -y installs them): ${need[*]}"
                yes_no "  Install them with Homebrew?" y || die "not installed: ${need[*]}"
            fi
            brew install "${need[@]}" || die "brew did not install them (above)" ;;
        debian)
            [ "$ASSUME_YES" = 0 ] || yes="-y"
            as_root apt-get update || die "apt-get update failed (above)"
            as_root env DEBIAN_FRONTEND="$([ -n "$yes" ] && echo noninteractive || echo readline)" \
                apt-get install $yes --no-install-recommends "${need[@]}" || die "apt-get did not install them (above)" ;;
        fedora)
            [ "$ASSUME_YES" = 0 ] || yes="-y"
            as_root dnf install $yes "${need[@]}" || die "dnf did not install them (above)" ;;
        arch)
            [ "$ASSUME_YES" = 0 ] || yes="--noconfirm"
            as_root pacman -S --needed $yes "${need[@]}" ||
                die "pacman did not install them. If it said a package was not found, update first (sudo pacman -Syu), then run ./setup.sh again." ;;
    esac
    mapfile -t need < <(missing_packages "${list[@]}")
    [ ${#need[@]} -eq 0 ] || die "still not installed: ${need[*]}"
    ok "installed"
}

# ---- Python ----
setup_venv() {
    step "Python environment ($VENV)"
    command -v "$PYTHON" >/dev/null || die "$PYTHON is not installed (./setup.sh --print-deps lists what is needed)"
    "$PYTHON" -I -c 'import sys; sys.exit(sys.version_info < (3, 10))' || die "Python 3.10 or newer is needed (this is $("$PYTHON" --version))"
    if [ ! -x "$VENV/bin/python" ] || ! "$VENV/bin/python" -I -c 'import sys' 2>/dev/null; then
        rm -rf "$VENV"
        "$PYTHON" -m venv "$VENV" || die "python3 -m venv failed: install your distribution's venv package (python3-venv on Debian and Ubuntu)"
    fi
    "$VENV/bin/python" -m pip install --disable-pip-version-check -q -r "$REPO/scripts/linux/requirements.txt" ||
        die "pip could not install the build's modules (scripts/linux/requirements.txt)"
    ok "$("$VENV/bin/python" -I -c 'import sys, numpy, capstone, unicorn, lz4, zstandard; print("Python %d.%d: numpy %s, capstone %s, unicorn %s, lz4, zstandard" % (sys.version_info[:2] + (numpy.__version__, capstone.__version__, unicorn.__version__)))')"
}

# ---- the release's files ----
fetch_parts() {
    step "Release files (${PARTS_TAG:-latest} of $PARTS_REPO: the play profile and the Vulkan headers, no game data)"
    CPM="$("$VENV/bin/python" -I "$REPO/scripts/linux/fetch_parts.py" --state "$STATE" --work "$REPO/work" \
        --repo "$PARTS_REPO" ${PARTS_TAG:+--tag "$PARTS_TAG"})" || die "the release files could not be downloaded (above)"
    export RX_CPM="$CPM"
    ok "headers in $RX_CPM, the play profile in $REPO/work"
}

# ---- this PC ----
# (each command's output taken whole before grep reads it: under pipefail, `cmd | grep -q` fails when grep stops early)
LIBS=""
lib_present() {
    [ -n "$LIBS" ] || LIBS="$(ldconfig -p 2>/dev/null || /sbin/ldconfig -p 2>/dev/null || true)"
    grep -q "$1" <<< "$LIBS"
}

gcc_hint() {   # (which C++ library clang took: a missing one is libstdc++-<n>-dev on Debian and Ubuntu)
    local gcc v
    v="$(clang++ -v -x c++ /dev/null -fsyntax-only 2>&1 || true)"
    gcc="$(sed -n 's:^Selected GCC installation\: .*/\([0-9][0-9]*\)$:\1:p' <<< "$v")"
    gcc="${gcc%%$'\n'*}"
    case "$FAMILY" in
        debian) echo "sudo apt install g++${gcc:+ libstdc++-$gcc-dev} (clang uses GCC ${gcc:-?}'s C++ library)" ;;
        fedora) echo "sudo dnf install gcc-c++ libstdc++-static" ;;
        arch) echo "sudo pacman -S gcc" ;;
        *) echo "install g++ and the C++ library's static archive (libstdc++.a)" ;;
    esac
}

check_pc() {
    step "Checking this PC"
    local fatal=0 t
    [ "$(uname -m)" = x86_64 ] || die "ReLink builds for x86-64 PCs (this is $(uname -m))."
    if grep -qw avx2 /proc/cpuinfo; then ok "CPU: $(awk -F': ' '/^model name/ {print $2; exit}' /proc/cpuinfo) (AVX2)"
    else warn "the CPU has no AVX2, which ReLink asks for: the build follows the CPU, untested this way"; fi
    local mem; mem=$(awk '/^MemTotal:/ {printf "%d", $2 / 1048576 + 0.5}' /proc/meminfo)
    if [ "$mem" -ge 15 ]; then ok "memory: $mem GB"; else warn "memory: $mem GB, 16 GB is recommended (a slow build: --jobs 2 if it runs out)"; fi

    t="$(mktemp -d "${TMPDIR:-/tmp}/relink-check.XXXXXX")"
    printf '#include <stdio.h>\n#include <pthread.h>\nint main(void) { return 0; }\n' > "$t/t.c"
    printf '%s\n' '#include <algorithm>' '#include <format>' '#include <string>' '#include <vector>' \
        'std::string f(int v) { std::vector<int> x{v, 1}; std::ranges::sort(x); return std::format("{}", x[0]); }' > "$t/t.cpp"
    if ! command -v clang >/dev/null || ! command -v clang++ >/dev/null; then
        warn "clang is not installed"; fatal=1
    elif ! clang -fuse-ld=lld "$t/t.c" -o "$t/t" 2> "$t/c.err"; then
        warn "clang could not build a test program with lld: $(grep -m1 error "$t/c.err" || head -1 "$t/c.err")"; fatal=1
    elif ! clang++ -std=c++20 -fPIC -shared -fuse-ld=lld -static-libstdc++ -static-libgcc "$t/t.cpp" -o "$t/t.so" 2> "$t/cpp.err"; then
        warn "clang++ could not build the renderer's kind of library (C++20, the C++ library linked in): $(grep -m1 error "$t/cpp.err" || head -1 "$t/cpp.err")"
        warn "  fix: $(gcc_hint)"; fatal=1
    else
        ok "compiler: $(clang --version | head -1), lld, C++20 and libstdc++'s static archive"
        # (the play profile is the release's, made by a recent LLVM: an older clang cannot read it, and the build goes
        # on without it, as nx2/make_game.py profile_readable does)
        if [ -f "$REPO/work/relink_pieces.prof" ]; then
            printf 'int f(int x) { return x + 1; }\n' > "$t/p.c"
            if clang -O2 -Wno-everything -fprofile-instr-use="$REPO/work/relink_pieces.prof" -c "$t/p.c" -o "$t/p.o" 2>/dev/null
            then ok "the play profile: this clang reads it"
            else warn "the play profile: this clang is older than the LLVM that made it, so the game is built without it (it plays, a little slower)"; fi
        fi
    fi
    rm -rf "$t"
    if pkg-config --exists libavcodec libavutil libswscale libswresample 2>/dev/null; then
        ok "FFmpeg $(pkg-config --modversion libavcodec) (libavcodec) development files"
    else warn "FFmpeg's development files were not found by pkg-config (libavcodec, libavutil, libswscale, libswresample)"; fatal=1; fi
    if lib_present libSDL2-2.0.so.0 || lib_present libSDL3.so.0; then ok "SDL (window, sound, controllers)"
    else warn "SDL 2 is not installed (libSDL2-2.0.so.0): the game opens its window with it"; fatal=1; fi
    if lib_present libvulkan.so.1; then ok "the Vulkan loader"
    else warn "the Vulkan loader is not installed (libvulkan.so.1)"; fatal=1; fi
    if command -v vulkaninfo >/dev/null; then
        # (each device of vulkaninfo's GPU<n>: sections as type|name|mesh; a CPU device, Mesa's llvmpipe, draws on the CPU)
        local devices gpus="" mesh="" soft=""
        devices="$(timeout 30 vulkaninfo 2>/dev/null | awk '
            /^GPU[0-9]+:/ { if (n) print t "|" nm "|" m; n = 1; t = ""; nm = ""; m = "no"; inmesh = 0; next }
            n && t == "" && /^[ \t]+deviceType[ \t]*=/ { sub(/^[^=]*=[ \t]*/, ""); t = $0; next }
            n && nm == "" && /^[ \t]+deviceName[ \t]*=/ { sub(/^[^=]*=[ \t]*/, ""); nm = $0; next }
            /^VkPhysicalDeviceMeshShaderFeaturesEXT:/ { inmesh = 1; next }
            inmesh && /^[ \t]+meshShader[ \t]*=/ { if ($0 ~ /true/) m = "yes"; inmesh = 0; next }
            END { if (n) print t "|" nm "|" m }' || true)"
        while IFS='|' read -r type name has_mesh; do
            [ -n "$name" ] || continue
            if [ "$type" = PHYSICAL_DEVICE_TYPE_CPU ]; then soft="${soft:+$soft; }$name"; continue; fi
            gpus="${gpus:+$gpus; }$name$([ "$has_mesh" = yes ] && echo "" || echo " (no mesh shaders)")"
            [ "$has_mesh" = yes ] && mesh=1
        done <<< "$devices"
        if [ -z "$gpus" ]; then
            warn "no Vulkan GPU answered${soft:+, only the CPU renderer ($soft)} (fine for building; the game needs your GPU's Vulkan driver)"
        elif [ -n "$mesh" ]; then ok "GPU: $gpus"
        else warn "GPU: $gpus: the game draws through its slower fallback for GPUs without mesh shaders (experimental)"; fi
    else warn "vulkaninfo is not installed: the GPU was not checked"; fi
    [ "$fatal" = 0 ] || die "this PC is missing what the build needs (above). ./setup.sh installs it unless --skip-deps is given; ./setup.sh --print-deps lists it."
}

# ---- this Mac ----
# (the toolchain the build takes on macOS: Homebrew's LLVM first on PATH, the SDK xcrun names in SDKROOT. nx2/build.py compiles
# against that SDK and its libc++ headers; SDKROOT also gives it to what the build compiles for itself, liba64emit)
MACOS_MIN_SDK="14.4"   # (nx2/build.py's MACOS_MIN: os_sync_wait_on_address)
version_ge() { [ "$(printf '%s\n%s\n' "$2" "$1" | sort -t. -k1,1n -k2,2n -k3,3n | head -1)" = "$2" ]; }
macos_env() {
    local llvm sdk
    llvm="$(brew --prefix llvm 2>/dev/null || true)"
    [ -x "$llvm/bin/clang" ] && export PATH="$llvm/bin:$PATH"
    sdk="$(xcrun --sdk macosx --show-sdk-path 2>/dev/null || true)"
    [ -n "$sdk" ] && export SDKROOT="$sdk"
    PYTHON="$(macos_python)"
}

check_mac() {
    step "Checking this Mac"
    local fatal=0 t sdk sdkv os mem loader icd
    [ "$(uname -m)" = arm64 ] || die "ReLink on macOS builds for Apple Silicon Macs (this is $(uname -m))."
    ok "CPU: $(sysctl -n machdep.cpu.brand_string) ($(sysctl -n hw.ncpu) cores)"
    os="$(sw_vers -productVersion)"
    version_ge "$os" 14.4 || die "macOS $os: ReLink needs macOS 14.4 or newer (System Settings > General > Software Update)"
    mem=$(( $(sysctl -n hw.memsize) / 1073741824 ))
    if [ "$mem" -ge 16 ]; then ok "memory: $mem GB"; else warn "memory: $mem GB, 16 GB is recommended (a slow build: --jobs 2 if it runs out)"; fi

    # (the SDK: Xcode's or the Command Line Tools'. Homebrew's clang otherwise takes the one it was built with, whose libc++ is not
    # this Mac's; an SDK older than 14.4 has no os_sync_wait_on_address)
    if ! sdk="$(xcrun --sdk macosx --show-sdk-path 2>/dev/null)" || [ ! -d "$sdk" ]; then
        warn "no macOS SDK: install the Command Line Tools (xcode-select --install) or Xcode, then run ./setup.sh again"; fatal=1
    else
        sdkv="$(xcrun --sdk macosx --show-sdk-version 2>/dev/null || echo 0)"
        if ! version_ge "$sdkv" "$MACOS_MIN_SDK"; then
            warn "the macOS SDK is $sdkv ($sdk): $MACOS_MIN_SDK or newer is needed"
            if [ "$(xcode-select -p 2>/dev/null)" = /Library/Developer/CommandLineTools ]; then
                warn "  fix: update the Command Line Tools (System Settings > General > Software Update), or install Xcode"
            else
                warn "  fix: update Xcode from the App Store, or choose a newer one with sudo xcode-select -s <Xcode.app>"
            fi
            fatal=1
        elif [ ! -d "$sdk/usr/include/c++/v1" ]; then
            warn "the macOS SDK at $sdk has no libc++ headers: reinstall the Command Line Tools (xcode-select --install)"; fatal=1
        else
            ok "SDK: macOS $sdkv ($([ "$(xcode-select -p 2>/dev/null)" = /Library/Developer/CommandLineTools ] && echo "Command Line Tools" || echo Xcode))"
        fi
    fi

    t="$(mktemp -d "${TMPDIR:-/tmp}/relink-check.XXXXXX")"
    printf '#include <stdio.h>\n#include <os/os_sync_wait_on_address.h>\nint main(void) { return 0; }\n' > "$t/t.c"
    printf '%s\n' '#include <algorithm>' '#include <format>' '#include <string>' '#include <unordered_map>' '#include <vector>' \
        'std::string f(int v) { std::vector<int> x{v, 1}; std::ranges::sort(x); std::unordered_map<int, int> m{{v, 1}}; return std::format("{}", x[0] + m[v]); }' > "$t/t.cpp"
    local mac=(-isysroot "${SDKROOT:-}" -mmacosx-version-min="$MACOS_MIN_SDK")
    if [ "$fatal" = 1 ]; then :
    elif [[ "$(command -v clang)" != "$(brew --prefix llvm 2>/dev/null)/bin/clang" ]]; then
        warn "Homebrew's clang is not the one on PATH ($(command -v clang || echo none)): brew install llvm"; fatal=1
    elif ! clang "${mac[@]}" "$t/t.c" -o "$t/t" 2> "$t/c.err"; then
        warn "clang could not build a test program: $(grep -m1 error "$t/c.err" || head -1 "$t/c.err")"; fatal=1
    elif ! clang++ "${mac[@]}" -stdlib++-isystem "$SDKROOT/usr/include/c++/v1" -std=c++20 -dynamiclib "$t/t.cpp" -o "$t/t.dylib" 2> "$t/cpp.err"; then
        warn "clang++ could not build the renderer's kind of library (C++20 on the system's libc++): $(grep -m1 error "$t/cpp.err" || head -1 "$t/cpp.err")"; fatal=1
    else
        ok "compiler: $(clang --version | head -1), Apple's ld, C++20 on the system's libc++"
        if [ -f "$REPO/work/relink_pieces.prof" ]; then
            printf 'int f(int x) { return x + 1; }\n' > "$t/p.c"
            if clang "${mac[@]}" -O2 -Wno-everything -fprofile-instr-use="$REPO/work/relink_pieces.prof" -c "$t/p.c" -o "$t/p.o" 2>/dev/null
            then ok "the play profile: this clang reads it"
            else warn "the play profile: this clang is older than the LLVM that made it, so the game is built without it (it plays, a little slower)"; fi
        fi
    fi
    rm -rf "$t"
    if pkg-config --exists libavcodec libavutil libswscale libswresample 2>/dev/null; then
        ok "FFmpeg $(pkg-config --modversion libavcodec) (libavcodec) development files"
    else warn "FFmpeg's development files were not found by pkg-config (brew install ffmpeg pkgconf)"; fatal=1; fi
    if [ -e "$(brew_prefix)/lib/libSDL3.0.dylib" ] || [ -e "$(brew_prefix)/lib/libSDL2-2.0.0.dylib" ]; then ok "SDL (window, sound, controllers)"
    else warn "SDL is not installed (brew install sdl3 sdl2-compat): the game opens its window with it"; fatal=1; fi
    if loader="$(vulkan_loader)"; then ok "the Vulkan loader: $loader"
    else warn "the Vulkan loader is not installed (brew install vulkan-loader, or LunarG's Vulkan SDK)"; fatal=1; fi
    if icd="$(kosmickrisp_icd)"; then ok "the KosmicKrisp Vulkan driver: $icd"
    elif version_ge "$os" 26; then warn "no KosmicKrisp Vulkan driver (brew install mesa, or LunarG's Vulkan SDK): the game starts on none"
    else warn "macOS $os: KosmicKrisp needs macOS 26 (Metal 4), and the game does not run on MoltenVK yet"; fi
    if command -v vulkaninfo >/dev/null; then
        local gpus
        gpus="$(vulkaninfo --summary 2>/dev/null | awk -F'= ' '/deviceName/ {n = $2} /driverName/ {print n " (" $2 ")"}' | paste -sd ';' - | sed 's/;/; /g' || true)"
        if [ -n "$gpus" ]; then ok "GPU: $gpus: the game draws through its fallback for GPUs without mesh shaders (experimental)"
        else warn "no Vulkan GPU answered vulkaninfo"; fi
    else warn "vulkaninfo is not installed: the GPU was not checked"; fi
    [ "$fatal" = 0 ] || die "this Mac is missing what the build needs (above). ./setup.sh installs it unless --skip-deps is given; ./setup.sh --print-deps lists it."
}

# ---- your copy of the game ----
clean_path() {   # (a path as typed or dropped on the terminal: quotes, file:// and ~ taken care of)
    local p="$1"
    p="${p#"${p%%[![:space:]]*}"}"; p="${p%"${p##*[![:space:]]}"}"
    case "$p" in \'*\') p="${p:1:${#p}-2}" ;; \"*\") p="${p:1:${#p}-2}" ;; esac
    case "$p" in file://*) p="$(python3 -I -c 'import sys, urllib.parse; print(urllib.parse.unquote(urllib.parse.urlparse(sys.argv[1]).path))' "$p")" ;; esac
    # shellcheck disable=SC2088  # (the ~ typed, matched as it is)
    case "$p" in "~") p="$HOME" ;; "~/"*) p="$HOME/${p#\~/}" ;; esac
    printf '%s' "$p"
}

game_ok() { [ -f "$1" ] || { [ -f "$1/exefs/main" ] && [ -d "$1/romfs" ]; }; }

choose_game() {
    step "Your copy of the game"
    echo "  ReLink works with one version: the Switch 2 remake with its update (program 0400486024DEC000, update v131072,"
    echo "  build e0f3ccfa), as a .nup file or as its exefs and romfs folders."
    if [ -z "$GAME" ]; then
        local found=() dirs=() d
        for d in "$(xdg-user-dir DOWNLOAD 2>/dev/null || true)" "$HOME/Downloads" "$HOME/Desktop" "$HOME/Documents" "$HOME/Games"; do
            [ -n "$d" ] && [ -d "$d" ] && dirs+=("$d")
        done
        [ "$FAMILY" != macos ] || dirs+=("$REPO")   # (macOS: a .nup put in the checkout too, as one was here)
        if [ ${#dirs[@]} -gt 0 ]; then
            mapfile -t found < <(find "${dirs[@]}" -maxdepth 3 -type f -iname '*.nup' 2>/dev/null | sort -u)
        fi
        if ! interactive && [ ${#found[@]} -ne 1 ]; then die "give your game with --nup <path> (found ${#found[@]} .nup files in Downloads, Desktop and Documents)"; fi
        local i=1
        for d in "${found[@]}"; do printf '  %d) %s (%s)\n' "$i" "$d" "$(du -h "$d" | cut -f1)"; i=$((i + 1)); done
        while :; do
            ask "  The path to your .nup, or to the folder with exefs and romfs${found:+ (or a number above)}" "${found:+1}"
            if [[ "$REPLY" =~ ^[0-9]+$ ]] && [ "$REPLY" -ge 1 ] && [ "$REPLY" -le ${#found[@]} ]; then GAME="${found[$((REPLY - 1))]}"
            else GAME="$(clean_path "$REPLY")"; fi
            if [ -n "$GAME" ] && game_ok "$GAME"; then break; fi
            if [[ "$REPLY" =~ ^[0-9]+$ ]] && [ ! -e "$GAME" ]; then echo "  ${R}No number $REPLY${N} in the list above."
            else echo "  ${R}Not found${N}: ${GAME:-nothing given} is neither a file nor a folder holding exefs/main and romfs."; fi
            interactive || exit 1
            GAME=""
        done
    fi
    GAME="$(clean_path "$GAME")"
    game_ok "$GAME" || die "$GAME is neither a .nup file nor a folder holding exefs/main and romfs"
    GAME="$(realpath "$GAME")"
    echo "  Checking its version (a minute for a .nup)..."
    local out
    out="$(cd "$REPO" && "$VENV/bin/python" -I -u nx2/make_game.py --check --game "$GAME" 2>&1)" || true
    if grep -q '^@@check ok' <<< "$out"; then ok "$(sed -n 's/^@@check ok //p' <<< "$out")"
    else die "$(sed -n 's/^@@check bad //p; s/^@@error //p' <<< "$out" | head -1 | grep . || tail -3 <<< "$out")"; fi
}

choose_out() {
    if [ -z "$OUT" ]; then
        ask "  The folder to build the game into" "$HOME/Games/ReLink"
        OUT="$(clean_path "$REPLY")"
    fi
    mkdir -p "$OUT" || die "could not make $OUT"
    OUT="$(realpath "$OUT")"
    if [ -n "$(ls -A "$OUT" 2>/dev/null)" ] && [ ! -f "$OUT/image.bin" ] && [ ! -d "$OUT/romfs" ]; then
        warn "$OUT is not empty and holds no ReLink game: the build adds its files beside what is there"
    fi
    local free; free=$(df -Pk "$OUT" | awk 'NR == 2 {printf "%d", $4 / 1048576}')
    if [ "$free" -lt 60 ] && [ ! -f "$OUT/image.bin" ]; then warn "$free GB free where $OUT is: a first build needs about 60 GB"
    else ok "$free GB free for $OUT"; fi
}

choose_language() {
    [ -n "$LANGUAGE" ] || { echo "  Languages: $LANGUAGES"; ask "  The game's language" "en-US"; LANGUAGE="$REPLY"; }
    [[ " $LANGUAGES " == *" $LANGUAGE "* ]] || die "$LANGUAGE is not one of: $LANGUAGES"
}

# (make_game.py's lines for the launcher, @@stage and the like, said for a terminal; the rest as it comes. All of it is in
# the build log as well)
show_build() {
    awk '
        /^@@stage / { sub(/^@@stage [^ ]+ /, ""); printf "\n==> %s\n", $0; fflush(); next }
        /^@@eta / { m = int(($2 + 59) / 60); if (m != last && (m % 5 == 0 || m <= 2)) { printf "    (about %d min left)\n", m; last = m; fflush() } next }
        /^@@done / { next }
        /^@@error / { sub(/^@@error /, ""); printf "\nThe build stopped: %s\n", $0; fflush(); next }
        /^@@/ { next }
        { print; fflush() }'
}

run_build() {   # run_build <make_game.py arguments...>
    local log="$OUT/relink_build.log" status
    step "Building the game into $OUT (10 to 45 minutes; the PC stays usable)"
    echo "  The whole output goes to $log"
    set +e
    (cd "$REPO" && "$VENV/bin/python" -I -u nx2/make_game.py "$@" ${JOBS:+--jobs "$JOBS"} --log "$log") 2>&1 | show_build
    status=${PIPESTATUS[0]}
    set -e
    [ "$status" = 0 ] && [ -x "$OUT/relink" ] || die "the build did not finish (exit $status). The log: $log. Report it with that file attached, your distribution and your GPU."
}

save_config() {
    mkdir -p "$STATE"
    { printf 'OUT=%q\n' "$OUT"; printf 'LANGUAGE=%q\n' "$LANGUAGE"; printf 'GAME=%q\n' "$GAME"; } > "$CONFIG"
}

desktop_entry() {
    if [ "$FAMILY" = macos ]; then   # (no applications menu entry on macOS yet)
        [ "${DESKTOP:-0}" = 0 ] || warn "--desktop: no menu entry on macOS yet"
        return 0
    fi
    local apps="${XDG_DATA_HOME:-$HOME/.local/share}/applications" file
    file="$apps/project-relink.desktop"
    if [ -z "$DESKTOP" ]; then
        if yes_no "  Add Project ReLink to your applications menu?" y; then DESKTOP=1; else DESKTOP=0; fi
    fi
    [ "$DESKTOP" = 1 ] || return 0
    case "$OUT" in *[\"\`\$\\%]*) warn "no menu entry: the folder's name has a character a menu entry cannot hold ($OUT)"; return 0 ;; esac
    mkdir -p "$apps"
    cat > "$file" <<EOF
[Desktop Entry]
Type=Application
Name=Project ReLink
Comment=The game built by Project ReLink from your own copy
Exec="$OUT/relink"
Path=$OUT
Icon=$OUT/relink.png
Terminal=false
Categories=Game;
EOF
    command -v update-desktop-database >/dev/null && update-desktop-database "$apps" >/dev/null 2>&1 || true
    ok "menu entry: $file"
    MENU_NOTE="   (or Project ReLink in your applications menu)"
}
MENU_NOTE=""

finished() {
    step "${G}Done${N}"
    if [ "$FAMILY" = macos ]; then   # (no menu entry; built on this Mac, so Gatekeeper has nothing to ask)
        cat <<EOF
  Play:      "$OUT/relink"   (from Terminal; built on this Mac, so macOS starts it without a Gatekeeper question)
  The first start prepares the shaders once, with a progress screen: a while on an 8 GB Mac, quicker on a larger one.
  In the game: F1 opens the menu (settings; fn+F1 on most Mac keyboards), F12 a screenshot.
  Its log:   in the Terminal it was started from   (attach it to a bug report, with $OUT/relink_build.log)
  Rebuild after a git pull: ./setup.sh --update
EOF
        [ "$WARNINGS" = 0 ] || echo "  ${Y}$WARNINGS warning(s) above.${N}"
        return 0
    fi
    cat <<EOF
  Play:      "$OUT/relink"$MENU_NOTE
  The first start prepares the shaders once (about 16 minutes), with a progress screen.
  In the game: Insert or F1 opens the menu (settings), F11 full screen, F12 a screenshot.
  Its log:   $OUT/relink_log.txt   (attach it to a bug report, with $OUT/relink_build.log)
  Rebuild after a git pull: ./setup.sh --update
EOF
    [ "$WARNINGS" = 0 ] || echo "  ${Y}$WARNINGS warning(s) above.${N}"
}

# ---- the run ----
if [ "$FAMILY" = macos ]; then echo "${B}ReLink-LinuxMac${N} (Project ReLink for macOS): $PRETTY"
else echo "${B}ReLink-LinuxMac${N} (Project ReLink for Linux): $PRETTY${FAMILY:+ ($FAMILY family)}"; fi
[ "$(id -u)" != 0 ] || [ "$SKIP_DEPS" = 1 ] || [ -f /.dockerenv ] || [ -f /run/.containerenv ] ||
    echo "  ${Y}Running as root: the game folder and .relink will belong to root. Run as your own user (it asks for sudo itself).${N}"
[ "$SKIP_DEPS" = 1 ] || install_deps
[ "$FAMILY" != macos ] || macos_env
setup_venv
fetch_parts
if [ "$FAMILY" = macos ]; then check_mac; else check_pc; fi

if [ "$SELFTEST" = 1 ]; then
    step "Self-test: what can be built and checked without the game (phase 1)"
    "$VENV/bin/python" -I "$REPO/scripts/linux/selftest.py" --work "$STATE/selftest" ${JOBS:+--jobs "$JOBS"}
    exit $?
fi
if [ "$NO_BUILD" = 1 ]; then
    step "${G}Ready${N}: everything is installed and checked. Without --no-build, setup.sh asks for your game and builds it."
    exit 0
fi
if [ "$UPDATE" = 1 ]; then
    # shellcheck source=/dev/null
    if [ -z "$OUT" ] && [ -f "$CONFIG" ]; then . "$CONFIG"; fi
    [ -n "$OUT" ] && [ -f "$OUT/image.bin" ] || die "no game folder to update: give it with --out <folder> (the folder of your last build)"
    OUT="$(realpath "$OUT")"
    run_build --update "$OUT"
    save_config
    finished
    exit 0
fi

choose_game
choose_out
choose_language
if interactive; then
    printf '\n  Build %s\n   into %s, in %s?\n' "$GAME" "$OUT" "$LANGUAGE"
    yes_no "  Start" y || exit 0
fi
run_build --game "$GAME" --out "$OUT" --language "$LANGUAGE"
save_config
desktop_entry
finished
