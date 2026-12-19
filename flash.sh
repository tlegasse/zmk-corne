#!/usr/bin/env bash
# Flash the locally built Corne firmware onto the halves over USB.
#
#   ./flash.sh            flash both halves, one after the other
#   ./flash.sh left       flash one half (left | right)
#   ./flash.sh -b [left]  run ./build.sh first
#
# Plug in one half and double-tap its reset button. The script waits for the
# NICENANO drive, mounts it if needed, and copies firmware/corne_<half>.uf2.
# The two halves look identical over USB, so make sure the right one is in.

set -euo pipefail

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
LABEL="NICENANO"
WAIT_DRIVE=120   # seconds to wait for the drive to appear
WAIT_REBOOT=30   # seconds to wait for the board to reboot after copying

usage() { sed -n '2,10p' "$0" | sed 's/^# \{0,1\}//'; exit "${1:-0}"; }
die() { echo "Error: $*" >&2; exit 1; }

build=0
halves=()
for arg in "$@"; do
    case "$arg" in
        left|right) halves+=("$arg") ;;
        all|both)   halves+=(left right) ;;
        -b|--build) build=1 ;;
        -h|--help)  usage ;;
        *)          echo "Unknown argument: $arg" >&2; usage 1 ;;
    esac
done
[ ${#halves[@]} -eq 0 ] && halves=(left right)

command -v udisksctl >/dev/null || die "udisksctl (udisks2) is required."
[ "$build" = 1 ] && "$REPO/build.sh" "${halves[@]}"

for half in "${halves[@]}"; do
    [ -s "$REPO/firmware/corne_$half.uf2" ] ||
        die "firmware/corne_$half.uf2 not found; run ./build.sh $half first."
done

find_drive() { lsblk -rno PATH,LABEL | awk -v l="$LABEL" '$2 == l { print $1 }'; }
mountpoint_of() { findmnt -rno TARGET --source "$1" 2>/dev/null | head -n1; }

flash() {
    local half="$1" uf2="$REPO/firmware/corne_$1.uf2" dev="" mnt="" i copied=1

    echo "==> Plug in the ${half^^} half and double-tap its reset button."
    # With several halves to do, make sure the right one is connected.
    if [ ${#halves[@]} -gt 1 ]; then
        read -rp "    Press Enter when the ${half^^} half is connected... "
    fi

    for ((i = 0; i < WAIT_DRIVE; i++)); do
        dev="$(find_drive)"
        [ -n "$dev" ] && break
        sleep 1
    done
    [ -n "$dev" ] || die "no $LABEL drive appeared within ${WAIT_DRIVE}s."
    [ "$(wc -l <<<"$dev")" -eq 1 ] || die "more than one $LABEL drive found; connect only one half."

    # The desktop may mount it for us; give it a moment, then do it ourselves.
    for ((i = 0; i < 5; i++)); do
        mnt="$(mountpoint_of "$dev")" || true
        [ -n "$mnt" ] && break
        [ "$i" -ge 2 ] && { udisksctl mount -b "$dev" >/dev/null || true; }
        sleep 1
    done
    [ -n "$mnt" ] || die "could not mount $dev."
    grep -qi 'nice!nano' "$mnt/INFO_UF2.TXT" 2>/dev/null ||
        die "$mnt doesn't look like a nice!nano bootloader; not writing to it."

    echo "    Copying corne_$half.uf2 to $mnt"
    # The board reboots as soon as it has the last block, which can make the
    # copy report an I/O error even though the flash worked.
    { cp "$uf2" "$mnt/" && sync -f "$mnt"; } 2>/dev/null || copied=0

    for ((i = 0; i < WAIT_REBOOT; i++)); do
        if [ -z "$(find_drive)" ]; then
            if [ "$copied" = 1 ]; then
                echo "==> Flashed the $half half; it has rebooted."
            else
                echo "==> The $half half rebooted, but the copy reported an error."
                echo "    This is often harmless. If the half misbehaves, flash it again."
            fi
            return
        fi
        sleep 1
    done
    die "the $half half didn't reboot after the copy; it may not be flashed."
}

for half in "${halves[@]}"; do flash "$half"; done
