# Building on Linux

How this fork (dbwinger/crossplay) gets built, tested and flashed to the Seeed
reTerminal Sticky from a Linux desktop. Worked out on Pop!_OS 22.04 (glibc
2.35) in December 2026. The rest of the repo's docs assume Mario's Mac and his
`firmware-next` / `wt/` workspace; none of that is needed here.

## One-time install

```bash
sudo apt install git python3-venv python3-pip libsdl2-dev librsvg2-bin
```

- `libsdl2-dev` is for the desktop simulator. The runtime library alone is not
  enough: the build needs `sdl2-config` and the headers.
- `librsvg2-bin` (`rsvg-convert`) is only for regenerating shelf icons.

PlatformIO, in a virtualenv of its own:

```bash
python3 -m venv ~/.venvs/pio
~/.venvs/pio/bin/pip install platformio
echo 'export PATH="$HOME/.venvs/pio/bin:$PATH"' >> ~/.bashrc
```

`uv`, which the Sticky's platform (pioarduino) uses to build its own Python
environment, and which the repo's helper scripts call as `uv run`:

```bash
curl -LsSf https://astral.sh/uv/install.sh | sh
```

USB access to the Sticky without `sudo` every time it reconnects (log out and
back in afterwards):

```bash
sudo usermod -aG dialout $USER
```

Until then, `sudo setfacl -m u:$USER:rw /dev/ttyACM0` works for one
connection: Linux recreates the port, and drops the permission, every time
the Sticky restarts or is plugged in, flashing included.

## Get the code

```bash
git clone --recurse-submodules https://github.com/dbwinger/crossplay.git ~/dev/crossplay
cd ~/dev/crossplay
git switch personal   # what the devices run; keep this checkout on it
```

New apps are cut from `personal` into a worktree of their own, never worked
on here (see "Branches in this checkout" at the end of `AGENTS.md`):

```bash
git worktree add .claude/worktrees/<name> -b feature/<name> personal
```

`freeink-sdk` is a submodule. A clone without `--recurse-submodules` needs
`git submodule update --init` before anything builds.

## Build and flash the Sticky

```bash
pio run -e sticky                                      # build only
pio run -e sticky -t upload --upload-port /dev/ttyACM0 # build and flash
```

The first build downloads the ESP32-S3 toolchain (about 1 GB) and takes several
minutes; later ones take a minute or two. A good flash ends with four
`Hash of data verified.` lines and `[SUCCESS]`. "Permission denied" on
`/dev/ttyACM0` is the USB access above.

Do not have `PLATFORMIO_BUILD_FLAGS` set when building `sticky` (see below).

## The desktop simulator

glibc before 2.38 lacks `strlcpy`/`strlcat`, which the simulator build needs,
so on 22.04 simulator builds force-include `tools_local/linux/linux_compat.h`:

```bash
export PLATFORMIO_BUILD_FLAGS="-include $PWD/tools_local/linux/linux_compat.h"
pio run -e simulator_x4_pro
./scripts_local/sim.sh          # opens the X4 Pro simulator window
unset PLATFORMIO_BUILD_FLAGS    # before any sticky build
```

The variable applies to every PlatformIO environment, which is why it must not
be set for `sticky`. Controls: mouse = touch, arrows = buttons, Return =
confirm, Esc = back. The simulator's SD card is `fs_/` in the repo (`fs_agent/`
for scripted runs); put decks in `fs_/learn/`.

Headless screenshots for checking a screen:

```bash
./scripts_local/sim-shot.sh '1800:TAP:110,722;4000:QUIT' '3000:./qa-artifacts/apps.bmp'
```

A `MESA: error: Failed to query drm device` line is harmless.

If a scripted run hangs right after `Starting CrossPlay version` and never
opens Home, SDL's accelerated renderer is waiting on the X display: it sits in
`poll`, using no CPU, and ignores SIGTERM. Use the software renderer:

```bash
export SDL_RENDER_DRIVER=software
```

`SDL_VIDEODRIVER=offscreen` is not a way round it: Ubuntu's SDL is built
without that driver, so the simulator runs with no renderer and saves no
screenshots.

## Tests

No device or PlatformIO needed, only `g++`:

```bash
host-tests/learn/run.sh   # LEARN's rules: grading, mastery, rounds
host-tests/ui/run.sh      # every app's screens, LEARN's included
```

## Regenerating assets (rarely)

- **Shelf icons:** `tools_local/toybox/gen_toybox_icons.sh`. Read the warning
  at the top of `tools_local/toybox/icons.txt` first: regenerate to a scratch
  file and splice in only the new icon.
- **LEARN's card fonts:** `tools_local/toybox/gen_card_fonts.sh`, run with a
  Python that has `fonttools` and `freetype-py`
  (`uv run --with fonttools --with freetype-py bash tools_local/toybox/gen_card_fonts.sh`).

## Where LEARN is documented

- `docs/apps/learn.md`: how the app works and its files on the SD card.
- `docs/superpowers/specs/`: the v2 and v3 designs. `docs/superpowers/plans/`:
  how stage 1 was built.
- Stage 2 (a Bluetooth keyboard in LEARN) is built:
  `docs/superpowers/plans/2026-12-05-learn-v3-stage2-keyboard.md`, and for other
  apps `docs/apps/hw-keyboard.md`.

## Inside a Claude Code sandbox

A sandboxed session sees a read-only `~/.platformio` and `~/.cache`, and no
`/dev/ttyACM0`. If PlatformIO is installed as above and the project lives in a
normal folder, the only thing that still needs approval outside the sandbox
is flashing (the upload touches `/dev`).
