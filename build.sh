#!/usr/bin/env bash
# Build the Corne firmware locally in ZMK's Docker image.
#
#   ./build.sh            build both halves
#   ./build.sh left       build one half (left | right)
#   ./build.sh -p left    pristine (full) rebuild
#   ./build.sh --update   re-run `west update` (also automatic when west.yml changes)
#   ./build.sh --clean    delete the workspace and all build output
#
# Output: firmware/corne_left.uf2, firmware/corne_right.uf2
#
# The ZMK/Zephyr workspace lives in .zmk/ (first run downloads ~1 GB and
# takes a couple of minutes). Build dirs are kept, so later builds are
# incremental. Only one build can run at a time.

set -euo pipefail

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
WORK="$REPO/.zmk"
OUT="$REPO/firmware"

# Keep in sync with build.yaml / the CI workflow.
IMAGE="zmkfirmware/zmk-build-arm:stable"
BOARD="nice_nano_v2"
SHIELD_EXTRAS="nice_view_adapter nice_epaper"

# The only west projects this board needs. Skipping the other chip vendors'
# HALs saves over 1 GB. If a build ever reports a missing module, add it here.
MODULES=(zmk zmk-nice-oled zephyr cmsis hal_nordic lvgl nanopb zmk-studio-messages
         tinycrypt mbedtls zcbor littlefs segger picolibc)

usage() { sed -n '2,13p' "$0" | sed 's/^# \{0,1\}//'; exit "${1:-0}"; }

pristine=""
force_update=0
halves=()

# Two builds sharing .zmk/ would trip over each other's git locks.
exec 9<"$REPO"
if ! flock -n 9; then
    echo "Another build.sh is already running; wait for it to finish." >&2
    exit 1
fi

for arg in "$@"; do
    case "$arg" in
        left|right)    halves+=("$arg") ;;
        all|both)      halves+=(left right) ;;
        -p|--pristine) pristine="-p always" ;;
        -u|--update)   force_update=1 ;;
        --clean)       rm -rf "$WORK" "$OUT"; echo "Cleaned .zmk/ and firmware/"; exit 0 ;;
        -h|--help)     usage ;;
        *)             echo "Unknown argument: $arg" >&2; usage 1 ;;
    esac
done
[ ${#halves[@]} -eq 0 ] && halves=(left right)

if command -v docker >/dev/null; then
    ENGINE=docker
    USER_ARGS=(--user "$(id -u):$(id -g)")
elif command -v podman >/dev/null; then
    ENGINE=podman
    USER_ARGS=(--userns=keep-id)
else
    echo "Docker or Podman is required." >&2
    exit 1
fi

mkdir -p "$WORK/config" "$OUT"

# Run a command in the build container. Workspace at /work, repo at /zmk-config.
# HOME points into the workspace so west/cmake caches persist and are writable.
TTY_ARGS=()
[ -t 1 ] && TTY_ARGS=(-t)

CONTAINER="zmk-corne-build"

# Ctrl-C must stop the container too, or it keeps running in the background.
trap '"$ENGINE" kill "$CONTAINER" >/dev/null 2>&1 || true; exit 130' INT TERM

run() {
    "$ENGINE" run --rm --name "$CONTAINER" "${TTY_ARGS[@]}" "${USER_ARGS[@]}" \
        -e HOME=/work/.home \
        -v "$WORK:/work" \
        -v "$REPO:/zmk-config:ro" \
        -w /work \
        "$IMAGE" bash -c "$1" &
    local pid=$! start=$SECONDS
    # Downloads can be silent for a while, so show signs of life.
    while kill -0 "$pid" 2>/dev/null; do
        sleep 1 & wait $!
        (( (SECONDS - start) % 15 )) || (( SECONDS == start )) ||
            echo "    ... still working ($((SECONDS - start))s, .zmk is $(du -sh "$WORK" 2>/dev/null | cut -f1))"
    done
    wait "$pid"
}

# The workspace gets its own copy of west.yml so `west init` never writes
# into the repo. Re-run `west update` whenever the manifest changes.
manifest_hash="$( { cat "$REPO/config/west.yml"; echo "${MODULES[@]}"; } | sha256sum | cut -d' ' -f1)"
if [ ! -d "$WORK/.west" ] || [ "$force_update" = 1 ] \
   || [ "$(cat "$WORK/.manifest-hash" 2>/dev/null)" != "$manifest_hash" ]; then
    echo "==> Setting up west workspace (this takes a while the first time)"
    cp "$REPO/config/west.yml" "$WORK/config/west.yml"
    # We hold the lock, so any git lock left here is from an interrupted run.
    find "$WORK" -path '*/.git/*.lock' -delete
    run "set -e
         mkdir -p /work/.home
         [ -d .west ] || west init -l config
         west config manifest.project-filter -- '-.*$(printf ',+%s' "${MODULES[@]}")'
         west update --narrow --fetch-opt=--depth=1
         west zephyr-export"
    echo "$manifest_hash" > "$WORK/.manifest-hash"
    # Changed dependencies invalidate old build dirs.
    pristine="-p always"
fi

for half in "${halves[@]}"; do
    echo "==> Building corne_$half"
    run "west build $pristine -s zmk/app -d build_$half -b $BOARD -- \
            -DZMK_CONFIG=/zmk-config/config \
            -DSHIELD='corne_$half $SHIELD_EXTRAS' \
            -DZMK_EXTRA_MODULES=/zmk-config"
    cp "$WORK/build_$half/zephyr/zmk.uf2" "$OUT/corne_$half.uf2"
    echo "==> firmware/corne_$half.uf2"
done
