# zmk-corne

ZMK config for a wireless Corne (nice!nano v2 controllers, nice!view
adapters running nice!epaper screens). The keymap is a port of the
`crab_boom` Ferris Sweep QMK keymap (kept in `crab_boom/` for reference),
with its vim macro layer stripped down to plain shortcuts.

The firmware sends QWERTY keycodes and the OS keyboard layout is set to
**US Dvorak**. Keycode names in `config/corne.keymap` are QWERTY; what you
type is Dvorak (e.g. `LC(SEMI)` is Ctrl-S on screen).

## Repo layout

| Path                    | What it is                                         |
|-------------------------|----------------------------------------------------|
| `config/corne.keymap`   | Layers, hold-taps, combos, macros                  |
| `config/corne.conf`     | Kconfig: display, debounce                         |
| `config/west.yml`       | ZMK (pinned to v0.3.0) + `zmk-nice-oled` versions  |
| `build.yaml`            | Which halves/shields GitHub Actions builds         |
| `.github/workflows/`    | Build workflow (ZMK's reusable user-config build)  |
| `crab_boom/`            | Original QMK Sweep keymap, reference only          |

## Layout

The 34 Sweep keys sit on the inner 3×5 grid plus the middle and inner
thumbs. The outer column and outer thumbs are extras.

```
 0  1  2  3  4  5     6  7  8  9 10 11
12 13 14 15 16 17    18 19 20 21 22 23
24 25 26 27 28 29    30 31 32 33 34 35
         36 37 38    39 40 41
```

### Layers

| # | Layer    | Reached by                    | Contents |
|---|----------|-------------------------------|----------|
| 0 | BASE     | default                       | Dvorak (via OS). Hold A: FNC. Hold S/L: Ctrl, D: Alt, K: AltGr. Thumbs: Ctrl, Shift, Space/SYM, Backspace/EXT, Enter/GUI, GMOD. Lower left corner: tap for Ctrl-A (tmux prefix), hold for GUI |
| 1 | SYM      | hold Space                    | Brackets, grouping, arithmetic/comparison symbols |
| 2 | EXT      | hold Backspace                | Right-hand numpad, left-hand GUI/Ctrl/Alt/Shift, media keys |
| 3 | FNC      | hold A                        | Arrows, Home/End, word jumps, tab switching, copy/cut/paste/undo/redo, select all, open line below, Shift toggle for selecting |
| 4 | SETTINGS | hold Space + Backspace    | Bootloader (Q and P positions), Bluetooth slots 1–5 and reset-all on the number keys (see [Bluetooth](#bluetooth)) |
| 5 | GMOD     | hold right outer thumb, or Backspace + Enter | GUI+1..0 workspace switching; add Shift (F position or Shift thumb) to move windows |

### Combos (BASE only, 35 ms)

| Keys (QWERTY positions) | Sends |
|-------------------------|-------|
| C + V                   | Esc (also on FNC, i.e. Down + Up) |
| I + O                   | Delete |
| M + ,                   | Ctrl-A (tmux prefix) |
| O + P                   | Save |
| W + E                   | Tab |
| Q + W                   | tmux prefix then `[` |
| Backspace + Enter       | GMOD layer |

### Timing

| Setting                        | Value |
|--------------------------------|-------|
| Tapping term                   | 200 ms, `balanced` flavor (≈ QMK permissive hold) |
| Quick-tap                      | 125 ms; 0 for Space, Enter and Ctrl-A/GUI |
| Prior-idle (flow tap)          | 150 ms on home-row mods, 100 ms on A, none on thumbs |
| Home-row mods                  | Only hold with the opposite hand or a thumb (≈ chordal hold) |
| Retro-tap                      | Space, Backspace |
| Debounce                       | 1 ms press / 5 ms release |

All of this lives in the `behaviors` block at the top of
`config/corne.keymap`.

## Displays

Both screens come from the `mappy_view` shield in `boards/shields/mappy_view`.

- **Left:** Mappy's house.
  - The sign under the roof shows the current layer.
  - Mappy says where your typing goes: `USB` or `BT` 1 to 5, and whether that is
    `ON` (connected), `OFF` (paired, not connected) or ready to `PAIR`.
  - The doors are the five Bluetooth slots: white is connected, black is paired
    but not connected, dotted is empty. The arrow marks the selected one.
  - The cellar shows both batteries, as cheese (left half) and fish (right
    half). `--` means not connected; the letter blinks at 15% or less.
  - Mappy is asleep here: he does his running on the other half. While you
    type, the chimney smokes hearts and a cat tries to sneak past the doors.
- **Right:** a game of Mappy-Land plays while you type on either half: all
  eight worlds and the rooms inside them (17 stages), each with the original's
  floor layouts, one picked at random every time. Mappy bounces, climbs and
  swings from vines on his way to the exit, with the cats in pursuit. It
  starts in a random stage. It runs at a bit over half of the original's speed.

After the last key, the left half keeps moving for 3 seconds and the right half
for 30; then they stand still to save the battery. To change that, set
`screen_keep_moving_ms` in `status.c` (left) or `chase.c` (right).
The panel is black and white; gray is made by showing two pictures in
turn, 60 a second, with every gray pixel black in one of them. Standing still,
gray becomes a checkerboard.

The artwork is generated, and only needs regenerating to change it:

- `scripts/extract_mappy.py <Mappy tile sheet>` writes `art.h`, the left
  half's icons and font (needs Python with Pillow).
- `scripts/extract_mappy_land.py <Mappy-Land (USA) ROM>` writes `land.h`
  and `cast.h`, the stages and characters. Add a folder name to also get a picture of every
  stage (needs Pillow). The ROM is not part of this repo.

## Making changes

1. Edit `config/corne.keymap` (or `config/corne.conf`).
2. Check that every layer still has exactly 42 bindings.
3. Commit and push. GitHub Actions builds both halves on every push,
   pull request, or manual run (Actions → *Build ZMK firmware* → *Run
   workflow*).

The [ZMK keymap docs](https://zmk.dev/docs/keymaps) and
[keycode list](https://zmk.dev/docs/keymaps/list-of-keycodes) are the
references for syntax. [ZMK Keymap Editor](https://nickcoutsos.github.io/keymap-editor/)
can also edit this repo visually.

## Getting the firmware

### Build locally

With Docker installed, run `./build.sh`. It writes
`firmware/corne_left.uf2` and `firmware/corne_right.uf2`. See
`./build.sh --help` for options.

### Download from GitHub

1. Open the repo on GitHub → **Actions** → the latest successful
   *Build ZMK firmware* run.
2. Download the **firmware** artifact (a zip) at the bottom of the run page.
3. Unzip it. It contains one `.uf2` per half, named after the shield and
   board, e.g. `corne_left-nice_view_adapter-mappy_view-nice_nano_v2-zmk.uf2`
   and the matching `corne_right…` file.

## Flashing

Flash each half separately over USB. Only the half that's plugged in gets
updated.

1. Plug one half into the computer.
2. Put it into bootloader mode, either:
   - double-tap the reset button on that half, or
   - hold Space + Backspace (SETTINGS) and press the **Q** position for the
     left half or the **P** position for the right half.
3. A USB drive named `NICENANO` appears.
4. Copy the matching `.uf2` onto it (left file to the left half, right
   to the right). The drive ejects itself and the half reboots; an
   "eject didn't complete" warning from the OS is normal.
5. Repeat for the other half.

On Linux, `flash.sh` does steps 3 and 4 with the locally built firmware:

```sh
./flash.sh            # both halves, prompting for each
./flash.sh left       # one half
./flash.sh --build    # build first, then flash both
```

It can't tell the halves apart, so check that the right one is plugged in.

The left half is the central (it talks to the computer); the right half
connects to it. Always flash both halves after changing the keymap or
config so they stay in sync.

## Bluetooth

Hold SETTINGS (Space + Backspace) and press a number, in the same place as on
EXT:

- **1–5:** switch to that slot.
- **Shift + 1–5:** forget the device in that slot and pair a new one. Shift is
  the F position, as on EXT.
- **0:** forget every paired device. The two halves stay paired to each other.

If a computer connects and drops over and over, one side has forgotten the
pairing. Clear the slot, remove "Corne" from the computer's Bluetooth list,
and pair again.

### Halves won't connect to each other

Flash `settings_reset` firmware to both halves, then flash the normal
firmware back:

1. Add a build to `build.yaml`:
   ```yaml
     - board: nice_nano_v2
       shield: settings_reset
   ```
2. Push, download, and flash `settings_reset-nice_nano_v2-zmk.uf2` to
   **both** halves.
3. Flash the normal left/right firmware again, then reset both halves at
   the same time so they pair.
4. Re-pair with your computers (all BT bonds are wiped).
5. Remove the `settings_reset` entry from `build.yaml` when done.
