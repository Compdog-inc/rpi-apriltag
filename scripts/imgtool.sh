#!/usr/bin/env bash

#
# imgtool.sh - Build toolchain for goatvision
#
# Usage: sudo imgtool.sh [target] [options]
#
# Targets:
#   clean       Clean the build workspace
#   build       Build a reusable goatvision cache image
#   package     Build and package the goatvision image
#
# Shared options (build and package):
#   -b, --base-image <path>     Base image relative to workspace/images
#   --no-cache                  Do not use cache images
#   -o, --output-image <path>   Output image relative to workspace/output
#   -c, --configure             Run CMake configure (default is skip if cache is used)
#   -f, --frontend              Build frontend static export (default is skip if cache is used)
#   -i, --install               Install host packages regardless of if cache is used
#   -v, --verbose               Enable verbose output (default is quiet)
#
# Package options:
#   --no-trim                   Skip image trimming
#   --no-compress               Skip image compression
#   --keep-uncompressed         Keep uncompressed output after compression
#

# Setup

# Make sure script exits as soon as any command fails
set -Eeuo pipefail

SCRIPT_NAME="$(basename "$0")"
SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"

# Make sure we are running as root
if [[ "$EUID" -ne 0 ]]; then
    echo "$SCRIPT_NAME must be run as root. Please run with sudo or as root user." >&2
    exit 1
fi

REPO_ROOT="$(git -C "$SCRIPT_DIR" rev-parse --show-toplevel)"

WORKSPACE="$REPO_ROOT/build/orangepi-build"

IMAGES_DIR="$WORKSPACE/images"
OUTPUT_DIR="$WORKSPACE/output"
ROOTFS_DIR="$WORKSPACE/rootfs"

BUILD_SCRIPT="$REPO_ROOT/scripts/host/build_image.sh"
VERSION_FILE="$REPO_ROOT/version"

DEFAULT_OUTPUT_IMAGE=""

BASE_IMAGE=""
OUTPUT_IMAGE=""
VERBOSE=0

# Helpers

die() {
    echo "Error: $*" >&2
    exit 1
}

vinfo() {
    if [[ "$VERBOSE" == "1" ]]; then
        echo "[imgtool] $*"
    fi
}

info() {
    echo "[imgtool] $*"
}

usage() {
    cat <<EOF
Usage: sudo $SCRIPT_NAME <target> [options]

Targets:
  clean                       Clean the build workspace
  build                       Build a reusable cache image
  package                     Build and package the goatvision image

Shared options (build and package):
  -b, --base-image <path>     Base image relative to images directory
      --no-cache              Do not use cache images
  -o, --output-image <path>   Output image relative to output directory
  -c, --configure             Run CMake configure (default is skip if cache is used)
  -f, --frontend              Build frontend static export (default is skip if cache is used)
  -i, --install               Install host packages regardless of if cache is used
  -v, --verbose               Enable verbose output (default is quiet)

Package options:
  --no-trim               Skip image trimming
  --no-compress           Skip image compression
  --keep-uncompressed     Keep uncompressed output after compression

General options:
  -h, --help                  Show this help message

Examples:
  sudo $SCRIPT_NAME clean
  sudo $SCRIPT_NAME build
  sudo $SCRIPT_NAME build --no-cache
  sudo $SCRIPT_NAME build -b goatvision.cache.img
  sudo $SCRIPT_NAME build -o custom-cache.img
  sudo $SCRIPT_NAME package
  sudo $SCRIPT_NAME package --no-trim
  sudo $SCRIPT_NAME package --no-compress
  sudo $SCRIPT_NAME package --keep-uncompressed
  sudo $SCRIPT_NAME package -b goatvision.cache.img -o custom.img
EOF
}

require_argument() {
    local option="$1"
    local value="${2:-}"

    [[ -n "$value" ]] || die "Option '$option' requires an argument."
}

validate_build_script() {
    [[ -f "$BUILD_SCRIPT" ]] || die "Build script not found: $BUILD_SCRIPT"

    chmod +x "$BUILD_SCRIPT"
}

resolve_image_path() {
    local directory="$1"
    local path="$2"

    if [[ "$path" = /* ]]; then
        echo "$path"
    else
        echo "$directory/$path"
    fi
}

is_cache_image() {
    [[ "$1" == *.cache.img ]]
}

load_version() {
    [[ -f "$VERSION_FILE" ]] || die "Version file not found: $VERSION_FILE"

    local version

    version="$(<"$VERSION_FILE")"
    version="${version//$'\r'/}"
    version="${version//$'\n'/}"

    [[ -n "$version" ]] || die "Version file is empty: $VERSION_FILE"

    DEFAULT_OUTPUT_IMAGE="goatvision-${version}-linuxarm64_orangepizero2w.img"

    vinfo "Goatvision version: $version"
}

find_base_image() {
    local use_cache="$1"

    local cache_images=()
    local regular_images=()
    local image

    [[ -d "$IMAGES_DIR" ]] || die "Images directory not found: $IMAGES_DIR"

    shopt -s nullglob

    for image in "$IMAGES_DIR"/*.img; do
        if is_cache_image "$image"; then
            cache_images+=("$image")
        else
            regular_images+=("$image")
        fi
    done

    shopt -u nullglob

    if [[ "$use_cache" == "1" && ${#cache_images[@]} -gt 0 ]]; then
        echo "${cache_images[0]}"
    elif [[ ${#regular_images[@]} -gt 0 ]]; then
        echo "${regular_images[0]}"
    else
        die "No suitable base images found in $IMAGES_DIR"
    fi
}

select_base_image() {
    local use_cache="$1"

    if [[ -n "$BASE_IMAGE" ]]; then
        BASE_IMAGE="$(resolve_image_path "$IMAGES_DIR" "$BASE_IMAGE")"
    else
        BASE_IMAGE="$(find_base_image "$use_cache")"
    fi

    [[ -f "$BASE_IMAGE" ]] || die "Base image not found: $BASE_IMAGE"
}

format_duration() {
    local seconds="$1"
    local hours=$((seconds / 3600))
    local minutes=$(((seconds % 3600) / 60))
    local remaining=$((seconds % 60))

    local result=""

    if (( hours > 0 )); then
        result+="${hours} hour$([[ "$hours" -ne 1 ]] && echo "s"), "
    fi

    if (( minutes > 0 )); then
        result+="${minutes} minute$([[ "$minutes" -ne 1 ]] && echo "s"), "
    fi

    result+="${remaining} second$([[ "$remaining" -ne 1 ]] && echo "s")"

    echo "$result"
}

start_timer() {
    TARGET_START_TIME=$SECONDS
}

print_runtime() {
    local target="$1"
    local elapsed=$((SECONDS - TARGET_START_TIME))

    info "Target '$target' completed in $(format_duration "$elapsed")"
}

# Build script environment configuration

reset_build_environment() {
    # Prevent inherited environment variables from changing pipeline behavior

    unset QUIET
    unset BUILD_ONLY
    unset BUILD_FROM_CACHE
    unset SKIP_CMAKE_CONFIGURE
    unset SKIP_PACKAGE_INSTALL
    unset SKIP_FRONTEND_BUILD
    unset SKIP_IMAGE_COPY
    unset SKIP_IMAGE_SETUP
    unset SKIP_IMAGE_TRIM
    unset SKIP_IMAGE_COMPRESS
    unset REMOVE_OUTPUT_IMAGE
}

configure_base_image_environment() {
    local always_install="$1"

    # Both build and package reuse the configured environment when
    # the selected base image is a cache image

    if is_cache_image "$BASE_IMAGE"; then
        export BUILD_FROM_CACHE=1
        if [[ "$always_install" == "0" ]]; then
            export SKIP_PACKAGE_INSTALL=1
        else
            vinfo "Forcing package installation"
        fi
        vinfo "Using build cache image"
    else
        vinfo "Using regular base image"
    fi

    if [[ "$VERBOSE" == "1" ]]; then
        vinfo "Verbose output enabled"
    else
        export QUIET=1
    fi
}

configure_image_copy() {
    # Only skip image copying when input and output are the same

    if [[ "$BASE_IMAGE" == "$OUTPUT_IMAGE" ]]; then
        export SKIP_IMAGE_COPY=1
        vinfo "Skipping image copy (base and output images are identical)"
    fi
}

configure_skip_cmake_configure() {
    local configure="$1"
    
    # Skip CMake configure by default when building from cache
    # --configure explicitly enables CMake configure

    if is_cache_image "$BASE_IMAGE" && [[ "$configure" == "0" ]]; then
        export SKIP_CMAKE_CONFIGURE=1
        vinfo "Skipping CMake configure"
    else
        vinfo "Running CMake configure"
    fi
}

configure_frontend_build() {
    local frontend="$1"

    # Skip frontend build by default when building from cache
    # --frontend explicitly enables frontend build

    if is_cache_image "$BASE_IMAGE" && [[ "$frontend" == "0" ]]; then
        export SKIP_FRONTEND_BUILD=1
        vinfo "Skipping frontend build"
    else
        vinfo "Building frontend"
    fi
}

run_build_script() {
    (
        cd "$REPO_ROOT/scripts/host"
        "$BUILD_SCRIPT"
    )
}

# Targets

clean() {
    start_timer

    info "Cleaning image build directory"

    # Remove rootfs and output directories
    if [[ -d "$ROOTFS_DIR" ]]; then
        rm -rf -- "$ROOTFS_DIR"
        vinfo "Removed $ROOTFS_DIR"
    fi

    if [[ -d "$OUTPUT_DIR" ]]; then
        rm -rf -- "$OUTPUT_DIR"
        vinfo "Removed $OUTPUT_DIR"
    fi

    # Remove cache images
    if [[ -d "$IMAGES_DIR" ]]; then
        local cache_images=()

        shopt -s nullglob
        cache_images=("$IMAGES_DIR"/*.cache.img)
        shopt -u nullglob

        if [[ ${#cache_images[@]} -gt 0 ]]; then
            rm -f -- "${cache_images[@]}"
            info "Removed ${#cache_images[@]} cache image(s)"
        else
            vinfo "No cache images to remove"
        fi
    fi

    print_runtime "clean"
}

build() {
    local use_cache="$1"
    local configure="$2"
    local frontend="$3"
    local always_install="$4"

    start_timer

    validate_build_script
    select_base_image "$use_cache"

    # Determines output image based on if base image is a cache image or not
    # If the base image is a cache image, the output defaults to the same cache image
    # Otherwise, the output defaults to a new cache image with the same name as the base image but with a .cache.img extension

    if [[ -n "$OUTPUT_IMAGE" ]]; then
        OUTPUT_IMAGE="$(resolve_image_path "$OUTPUT_DIR" "$OUTPUT_IMAGE")"
    elif is_cache_image "$BASE_IMAGE"; then
        OUTPUT_IMAGE="$BASE_IMAGE"
    else
        OUTPUT_IMAGE="${BASE_IMAGE%.img}.cache.img"
    fi

    info "Building image"
    vinfo "Base image:   $BASE_IMAGE"
    vinfo "Output image: $OUTPUT_IMAGE"

    reset_build_environment

    export BASE_IMAGE
    export OUTPUT_IMAGE

    # Don't finalize or clean up the image
    export BUILD_ONLY=1

    # Don't package the image
    export SKIP_IMAGE_TRIM=1
    export SKIP_IMAGE_COMPRESS=1

    configure_base_image_environment "$always_install"
    configure_image_copy
    configure_skip_cmake_configure "$configure"
    configure_frontend_build "$frontend"

    run_build_script

    vinfo "Output image: $OUTPUT_IMAGE"
    print_runtime "build"
}

package() {
    local use_cache="$1"
    local configure="$2"
    local frontend="$3"
    local no_trim="$4"
    local no_compress="$5"
    local keep_uncompressed="$6"
    local always_install="$7"

    start_timer

    validate_build_script
    select_base_image "$use_cache"

    # Determine output image
    if [[ -n "$OUTPUT_IMAGE" ]]; then
        OUTPUT_IMAGE="$(resolve_image_path "$OUTPUT_DIR" "$OUTPUT_IMAGE")"
    else
        OUTPUT_IMAGE="$(resolve_image_path "$OUTPUT_DIR" "$DEFAULT_OUTPUT_IMAGE")"
    fi

    mkdir -p "$OUTPUT_DIR"

    info "Packaging image"
    vinfo "Base image:   $BASE_IMAGE"
    vinfo "Output image: $OUTPUT_IMAGE"

    reset_build_environment

    export BASE_IMAGE
    export OUTPUT_IMAGE
    
    # Don't set BUILD_ONLY in order to package the image

    configure_base_image_environment "$always_install"
    configure_image_copy
    configure_skip_cmake_configure "$configure"
    configure_frontend_build "$frontend"

    # Trimming
    if [[ "$no_trim" == "1" ]]; then
        export SKIP_IMAGE_TRIM=1
        vinfo "Image trimming disabled"
    fi

    # Compression
    if [[ "$no_compress" == "1" ]]; then
        export SKIP_IMAGE_COMPRESS=1
        vinfo "Image compression disabled"
    fi

    # Remove uncompressed output by default
    if [[ "$keep_uncompressed" == "1" ]]; then
        export REMOVE_OUTPUT_IMAGE=0
        vinfo "Keeping uncompressed output image"
    else
        export REMOVE_OUTPUT_IMAGE=1
    fi

    run_build_script

    out_path="$OUTPUT_IMAGE"
    if [[ "$no_compress" != "1" ]]; then
        out_path="${out_path}.xz"
    fi

    repo_prefix="${REPO_ROOT%/}/"
    if [[ "$out_path" == "$repo_prefix"* ]]; then
        rel_path="${out_path#"$repo_prefix"}"
    else
        rel_path="$out_path"
    fi

    info "Image saved to '$rel_path'"

    print_runtime "package"
}

# Argument parsing

TARGET="${1:-}"

if [[ -z "$TARGET" ]]; then
    usage
    exit 1
fi

if [[ "$TARGET" == "-h" || "$TARGET" == "--help" ]]; then
    usage
    exit 0
fi

shift

case "$TARGET" in
    clean)
        VERBOSE=0

        while [[ $# -gt 0 ]]; do
            case "$1" in
                -v|--verbose)
                    VERBOSE=1
                    shift
                    ;;

                -h|--help)
                    usage
                    exit 0
                    ;;

                *)
                    die "Unknown clean option: $1"
                    ;;
            esac
        done

        clean
        ;;

    build|package)
        VERBOSE=0
        NO_CACHE=0
        CONFIGURE=0
        NO_TRIM=0
        NO_COMPRESS=0
        KEEP_UNCOMPRESSED=0
        FRONTEND=0
        INSTALL=0

        while [[ $# -gt 0 ]]; do
            case "$1" in

                -v|--verbose)
                    VERBOSE=1
                    shift
                    ;;

                -f|--frontend)
                    FRONTEND=1
                    shift
                    ;;

                -i|--install)
                    INSTALL=1
                    shift
                    ;;

                -b|--base-image)
                    require_argument "$1" "${2:-}"
                    BASE_IMAGE="$2"
                    shift 2
                    ;;

                --no-cache)
                    NO_CACHE=1
                    shift
                    ;;

                -o|--output-image)
                    require_argument "$1" "${2:-}"
                    OUTPUT_IMAGE="$2"
                    shift 2
                    ;;

                -c|--configure)
                    CONFIGURE=1
                    shift
                    ;;

                --no-trim)
                    [[ "$TARGET" == "package" ]] ||
                        die "'--no-trim' is only available for package."

                    NO_TRIM=1
                    shift
                    ;;

                --no-compress)
                    [[ "$TARGET" == "package" ]] ||
                        die "'--no-compress' is only available for package."

                    NO_COMPRESS=1
                    shift
                    ;;

                --keep-uncompressed)
                    [[ "$TARGET" == "package" ]] ||
                        die "'--keep-uncompressed' is only available for package."

                    KEEP_UNCOMPRESSED=1
                    shift
                    ;;

                -h|--help)
                    usage
                    exit 0
                    ;;

                *)
                    die "Unknown $TARGET option: $1"
                    ;;
            esac
        done

        if [[ "$TARGET" == "build" ]]; then
            build "$((1 - NO_CACHE))" "$CONFIGURE" "$FRONTEND" "$INSTALL"
        else
            load_version
            package "$((1 - NO_CACHE))" "$CONFIGURE" "$FRONTEND" "$NO_TRIM" "$NO_COMPRESS" "$KEEP_UNCOMPRESSED" "$INSTALL"
        fi
        ;;

    # Invalid target

    *)
        die "Unknown target: $TARGET. Use '$SCRIPT_NAME --help' for usage."
        ;;

esac
