#!/bin/sh
set -eu

# ArthaGFX installer for x86-64 Linux.
#
# Installs the ArthaGFX Artha modules, native C shim static library/header,
# pkg-config metadata, and the `artha-gfx` CLI build helper so `import artha.gfx.*`
# can be used from any directory on an Artha-installed system.
#
# Usage:
#   ./install.sh [options]
#
# Options:
#   --prefix=<dir>       Install prefix for ArthaGFX (default: $HOME/.local/share/artha-gfx)
#   --artha-home=<dir>   Existing Artha install prefix (default: $HOME/.local/share/artha)
#   --bin-dir=<dir>      Directory for the `artha-gfx` CLI helper (default: $HOME/.local/bin)
#   --uninstall          Remove an existing ArthaGFX installation
#   -h, --help           Show this help message
#
# Environment variables:
#   ARTHA_GFX_HOME       Same as --prefix
#   ARTHA_HOME           Same as --artha-home
#   ARTHA_BIN_DIR        Same as --bin-dir
#   CC                   C compiler (default: clang, falls back to cc)

SCRIPT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
ARTHA_GFX_HOME="${ARTHA_GFX_HOME:-$HOME/.local/share/artha-gfx}"
ARTHA_HOME="${ARTHA_HOME:-$HOME/.local/share/artha}"
ARTHA_BIN_DIR="${ARTHA_BIN_DIR:-$HOME/.local/bin}"
UNINSTALL=0

for arg in "$@"; do
    case "$arg" in
        --prefix=*) ARTHA_GFX_HOME="${arg#--prefix=}" ;;
        --artha-home=*) ARTHA_HOME="${arg#--artha-home=}" ;;
        --bin-dir=*) ARTHA_BIN_DIR="${arg#--bin-dir=}" ;;
        --uninstall) UNINSTALL=1 ;;
        -h|--help)
            sed -n '4,26p' "$0" | sed 's/^# \{0,1\}//'
            exit 0
            ;;
        *)
            printf '%s\n' "error: unknown option '$arg' (use --help for usage)" >&2
            exit 2
            ;;
    esac
done

info() { printf '%s\n' "==> $*"; }
warn() { printf '%s\n' "warning: $*" >&2; }
die()  { printf '%s\n' "error: $*" >&2; exit 1; }

if [ "$UNINSTALL" -eq 1 ]; then
    info "Uninstalling ArthaGFX..."
    rm -rf "$ARTHA_GFX_HOME"
    rm -f "$ARTHA_BIN_DIR/artha-gfx"
    if [ -d "$ARTHA_HOME/stdlib/artha/gfx" ]; then
        rm -rf "$ARTHA_HOME/stdlib/artha/gfx"
        info "Removed $ARTHA_HOME/stdlib/artha/gfx"
    fi
    info "ArthaGFX uninstalled."
    exit 0
fi

# --- Check environment & tools ---
os="$(uname -s)"
if [ "$os" != "Linux" ]; then
    warn "ArthaGFX is currently tested on x86-64 Linux (detected: $os)."
fi

if [ -n "${CC:-}" ]; then
    SHIM_CC="$CC"
elif command -v clang >/dev/null 2>&1; then
    SHIM_CC="clang"
elif command -v gcc >/dev/null 2>&1; then
    SHIM_CC="gcc"
elif command -v cc >/dev/null 2>&1; then
    SHIM_CC="cc"
else
    die "no C compiler found (install clang or gcc)."
fi

command -v ar >/dev/null 2>&1 || die "missing 'ar' (install binutils)."

if ! command -v arthac >/dev/null 2>&1; then
    warn "'arthac' not found on PATH. Install Artha first so 'artha-gfx build' can compile."
fi

if command -v pkg-config >/dev/null 2>&1; then
    if ! pkg-config --exists glfw3 2>/dev/null; then
        warn "GLFW3 development files not found via pkg-config."
        printf '  Arch Linux:    sudo pacman -S glfw\n' >&2
        printf '  Ubuntu/Debian: sudo apt install libglfw3-dev\n' >&2
        printf '  Fedora:        sudo dnf install glfw-devel\n' >&2
    fi
    if ! pkg-config --exists gl 2>/dev/null; then
        warn "OpenGL development files (libGL) not found via pkg-config."
        printf '  Arch Linux:    sudo pacman -S libglvnd mesa\n' >&2
        printf '  Ubuntu/Debian: sudo apt install libgl-dev\n' >&2
        printf '  Fedora:        sudo dnf install libglvnd-devel\n' >&2
    fi
else
    warn "'pkg-config' not found; skipping GLFW/OpenGL header check."
fi

if [ ! -d "$SCRIPT_DIR/src/artha/gfx" ] || [ ! -f "$SCRIPT_DIR/native/artha_gfx_shim.c" ]; then
    die "run ./install.sh from the ArthaGFX repository root."
fi

# --- Build static shim library ---
BUILD_DIR="$SCRIPT_DIR/builds"
mkdir -p "$BUILD_DIR"

info "Building native OpenGL/GLFW shim with $SHIM_CC..."
"$SHIM_CC" -O2 -Wall -Wextra -Werror -std=c11 -fPIC \
    -I"$SCRIPT_DIR/native" \
    -c "$SCRIPT_DIR/native/artha_gfx_shim.c" \
    -o "$BUILD_DIR/artha_gfx_shim.o"
rm -f "$BUILD_DIR/libartha_gfx_shim.a"
ar rcs "$BUILD_DIR/libartha_gfx_shim.a" "$BUILD_DIR/artha_gfx_shim.o"

# --- Install modules, library, header, pkg-config, env.sh ---
info "Installing ArthaGFX to $ARTHA_GFX_HOME..."
mkdir -p "$ARTHA_GFX_HOME/stdlib/artha"
mkdir -p "$ARTHA_GFX_HOME/lib/pkgconfig"
mkdir -p "$ARTHA_GFX_HOME/include"
mkdir -p "$ARTHA_BIN_DIR"

rm -rf "$ARTHA_GFX_HOME/stdlib/artha/gfx"
cp -R "$SCRIPT_DIR/src/artha/gfx" "$ARTHA_GFX_HOME/stdlib/artha/gfx"

cp "$BUILD_DIR/libartha_gfx_shim.a" "$ARTHA_GFX_HOME/lib/libartha_gfx_shim.a"
cp "$BUILD_DIR/artha_gfx_shim.o" "$ARTHA_GFX_HOME/lib/artha_gfx_shim.o"
cp "$SCRIPT_DIR/native/artha_gfx_shim.h" "$ARTHA_GFX_HOME/include/artha_gfx_shim.h"

# Also register inside ARTHA_HOME/stdlib if an Artha stdlib directory exists
if [ -d "$ARTHA_HOME/stdlib/artha" ]; then
    rm -rf "$ARTHA_HOME/stdlib/artha/gfx"
    cp -R "$SCRIPT_DIR/src/artha/gfx" "$ARTHA_HOME/stdlib/artha/gfx"
    info "Registered modules in $ARTHA_HOME/stdlib/artha/gfx"
fi

cat > "$ARTHA_GFX_HOME/lib/pkgconfig/artha-gfx.pc" <<EOF
prefix=$ARTHA_GFX_HOME
libdir=\${prefix}/lib
includedir=\${prefix}/include

Name: artha-gfx
Description: ArthaGFX native OpenGL/GLFW shim library
Version: 0.3.0
Libs: -L\${libdir} -lartha_gfx_shim -lglfw -lGL -lm -ldl -lpthread
Cflags: -I\${includedir}
EOF

cat > "$ARTHA_GFX_HOME/env.sh" <<EOF
# Source this file if you invoke arthac directly instead of \`artha-gfx build\`:
#   . "$ARTHA_GFX_HOME/env.sh"
export ARTHA_GFX_HOME="$ARTHA_GFX_HOME"
export ARTHA_STDLIB="$ARTHA_GFX_HOME/stdlib"
EOF

# --- Install global `artha-gfx` CLI helper ---
cat > "$ARTHA_BIN_DIR/artha-gfx" <<EOF
#!/bin/sh
set -eu

ARTHA_GFX_HOME="\${ARTHA_GFX_HOME:-$ARTHA_GFX_HOME}"
STDLIB_DIR="\$ARTHA_GFX_HOME/stdlib"
LIB_FILE="\$ARTHA_GFX_HOME/lib/libartha_gfx_shim.a"
CC_BIN="\${CC:-clang}"
if ! command -v "\$CC_BIN" >/dev/null 2>&1; then
    CC_BIN="cc"
fi

LINKER_FLAG=""
if command -v mold >/dev/null 2>&1; then
    LINKER_FLAG="-fuse-ld=mold"
elif command -v ld.lld >/dev/null 2>&1; then
    LINKER_FLAG="-fuse-ld=lld"
fi

usage() {
    cat <<USAGE
artha-gfx — ArthaGFX build & environment helper

Usage:
  artha-gfx build <file.artha> [-o <out>] [--opt=dev|lean|o2|o3] [--target-cpu=<cpu>] [--verify-ir]
  artha-gfx run   <file.artha> [--opt=...] [-- <program args...>]
  artha-gfx stdlib    Print ArthaGFX module root (ARTHA_STDLIB)
  artha-gfx lib       Print path to libartha_gfx_shim.a
  artha-gfx flags     Print linker flags for custom build scripts
  artha-gfx help      Show this message
USAGE
}

cmd="\${1:-help}"
shift 2>/dev/null || true

case "\$cmd" in
    stdlib)
        printf '%s\n' "\$STDLIB_DIR"
        ;;
    lib)
        printf '%s\n' "\$LIB_FILE"
        ;;
    flags)
        printf '%s\n' "\$LIB_FILE -lglfw -lGL -lm -ldl -lpthread"
        ;;
    build|run)
        if [ "\$#" -lt 1 ]; then
            usage >&2
            exit 2
        fi
        SRC=""
        OUT=""
        OPT="o2"
        TARGET_CPU=""
        VERIFY_IR=""
        RUN_ARGS=""
        SEEN_SEP=0
        while [ "\$#" -gt 0 ]; do
            if [ "\$SEEN_SEP" -eq 1 ]; then
                RUN_ARGS="\$RUN_ARGS \$1"
                shift
                continue
            fi
            case "\$1" in
                --) SEEN_SEP=1 ;;
                -o)
                    shift
                    OUT="\${1:-}"
                    ;;
                --opt=*) OPT="\${1#--opt=}" ;;
                --target-cpu=*) TARGET_CPU="--target-cpu=\${1#--target-cpu=}" ;;
                --verify-ir) VERIFY_IR="--verify-ir" ;;
                -*)
                    printf '%s\n' "error: unknown flag '\$1'" >&2
                    exit 2
                    ;;
                *)
                    if [ -z "\$SRC" ]; then
                        SRC="\$1"
                    else
                        printf '%s\n' "error: unexpected argument '\$1'" >&2
                        exit 2
                    fi
                    ;;
            esac
            shift
        done
        if [ -z "\$SRC" ] || [ ! -f "\$SRC" ]; then
            printf '%s\n' "error: source file not found: '\$SRC'" >&2
            exit 1
        fi
        if [ -z "\$OUT" ]; then
            base="\$(basename -- "\$SRC")"
            OUT="\${base%.artha}"
            if [ "\$OUT" = "\$base" ]; then
                OUT="\${base}.out"
            fi
        fi
        OBJ="\${OUT}.o"
        command -v arthac >/dev/null 2>&1 || { printf '%s\n' "error: 'arthac' not found on PATH" >&2; exit 1; }
        # shellcheck disable=SC2086
        ARTHA_STDLIB="\$STDLIB_DIR" arthac "\$SRC" --opt="\$OPT" \$TARGET_CPU \$VERIFY_IR --emit-obj -o "\$OBJ"
        # shellcheck disable=SC2086
        "\$CC_BIN" \$LINKER_FLAG "\$OBJ" "\$LIB_FILE" -lglfw -lGL -lm -ldl -lpthread -o "\$OUT"
        rm -f "\$OBJ"
        if [ "\$cmd" = "run" ]; then
            case "\$OUT" in
                /*) EXEC_BIN="\$OUT" ;;
                *)  EXEC_BIN="./\$OUT" ;;
            esac
            # shellcheck disable=SC2086
            exec "\$EXEC_BIN" \$RUN_ARGS
        fi
        ;;
    help|-h|--help)
        usage
        ;;
    *)
        printf '%s\n' "error: unknown command '\$cmd'" >&2
        usage >&2
        exit 2
        ;;
esac
EOF
chmod +x "$ARTHA_BIN_DIR/artha-gfx"

info "Installed CLI helper: $ARTHA_BIN_DIR/artha-gfx"
case ":$PATH:" in
    *":$ARTHA_BIN_DIR:"*) ;;
    *) warn "'$ARTHA_BIN_DIR' is not on your PATH. Add: export PATH=\"$ARTHA_BIN_DIR:\$PATH\"" ;;
esac

cat <<DONE

ArthaGFX is installed!
  Modules:   $ARTHA_GFX_HOME/stdlib/artha/gfx
  Library:   $ARTHA_GFX_HOME/lib/libartha_gfx_shim.a
  Header:    $ARTHA_GFX_HOME/include/artha_gfx_shim.h
  Helper:    $ARTHA_BIN_DIR/artha-gfx

Quick start from any directory:
  artha-gfx build main.artha -o app
  ./app

Or invoke arthac directly:
  . "$ARTHA_GFX_HOME/env.sh"
  arthac main.artha --opt=o2 --emit-obj -o main.o
  $SHIM_CC main.o \$(artha-gfx flags) -o app
DONE
