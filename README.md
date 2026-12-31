# Galena

> A standalone programmable computing environment built around the Resiris
> programming language.

Galena is an attempt to build a complete computing environment from the ground
up, with the hardware, system software, runtime and programming language
designed together. User programs never touch the ESP32 hardware directly.

## Where the project stands

The work so far is the language and its runtime. The tokenizer, parser and
interpreter run on the ESP32, along with six built-in modules. The rest of the
plan does not exist yet.

| Piece | State |
|---|---|
| Resiris tokenizer, parser, interpreter | implemented, runs on the device |
| `RSMath` module - 29 math functions, `PI`, `E` | implemented |
| `RSBase` module - timers and collections (list, dict) | implemented |
| `RSDisplay` module - native window and drawing (PC via Python + Tk; ESP32 pending) | implemented on PC |
| `RSSystem` module - 15 machine-fact functions, 4 portable | implemented |
| `RSConvert` module - 68 text, number and encoding conversions | implemented |
| `RSSignal` module - 6 GPIO functions and 26 pin constants | implemented, ESP32 only |
| `RSNetwork` module - Wi-Fi (ESP32) and HTML server (both targets) | implemented |
| Build-time embedding of `programs/*.resy` | implemented |
| Galena System - UI, display, input, storage | not started |
| Custom hardware | not started |

Programs are interpreted from source on the ESP32 at boot.

## Building and running

```bash
pio run -t upload      # build and flash
pio device monitor     # 115200 baud
```

Before each build, `scripts/generate_programs.py` regenerates
`lib/GalenaRuntime/src/generated_programs.hpp` from `programs/*.resy` and asks which
program the
build should run. Whichever answer you give, the script rewrites the single
`const char* source = ...;` line in `esp32/main.cpp`.

Two things follow from that. The build has to run from an interactive terminal,
since the script exits with an error on EOF. And
`lib/GalenaRuntime/src/generated_programs.hpp` together with that one line of
`esp32/main.cpp` are build artifacts, so seeing them
modified in `git status` usually means a build picked a different program rather
than that the source changed.

Pass `--no-select` to regenerate the header without touching `main.cpp`.

`scripts/generate_modules.py` runs in the same pre-build step and never prompts:
it turns `lib/Resiris/modules/*.hpp` into
`lib/GalenaRuntime/src/generated_modules.hpp`, which is the whole module list.

### ESP32 toolchain version

The firmware is built and verified against `platform = espressif32` 9.0.0 with
`framework-arduinoespressif32` 4.40000.0 (Arduino core 4.0.0) and
`toolchain-xtensa-esp-elf` 15.2.0. Three changes go with that upgrade:

- `board_build.partitions = huge_app.csv` gives the app a 3 MB partition on the
  4 MB ESP32. The default `esp32dev` table allows only 1.25 MB, which the newer
  core's Wi-Fi/IDF libraries plus the embedded programs exceed (~1.42 MB).
- `rssystem.cpp` includes `<esp_chip_info.h>` explicitly, because Arduino core
  3.x and newer no longer pull it in through `<Arduino.h>`; `rsnetwork.cpp` uses
  `WiFiServer::accept()`, the current name for the deprecated `available()`.
- `lib/Resiris/System/tokenizer.cpp` estimates token capacity while skipping
  string literal contents and caps `reserve()` to the largest free heap block.
  On the new core a `Token` is 56 B, so sizing `reserve()` from raw source
  length made `rsnetwork_dashboard.resy` (long embedded HTML/JS strings) ask
  for ~134 KB up front and fail with `std::bad_alloc` even though only ~25 KB
  of tokens were needed.

Pinning `platform = espressif32@6.x` in `platformio.ini` restores the older
Arduino core 2.x, which fits the default 1.25 MB partition table.

### Running on a PC

The same interpreter runs on a desktop, so a program can be developed and
debugged without hardware:

```bash
make                          # build build/galena
make run FILE=programs/features.resy   # run any .resy file
make embedded                 # run exactly what the current device build runs
make test                     # run every PC-capable programs/*.resy
./build/galena --help         # all CLI options
```

To run it by name from any directory, `install.sh` builds the binary and links
it into `~/.local/bin/galena` (override the prefix with `--prefix <dir>`):

```bash
./install.sh                   # make + symlink ~/.local/bin/galena
galena programs/features.resy  # works from any working directory
./uninstall.sh                 # removes the symlink (--purge also deletes build/)
```

The link points directly at `build/galena`, so rebuilding updates the `galena`
command automatically with no copied binary to go stale. `uninstall.sh` only
removes the symlink; it leaves `build/` unless `--purge` is passed.

The PC binary (`build/galena`) takes one `.resy` file (other extensions or a
missing file are rejected with `ResirisError`) or `--embedded`, plus:

| Option | What it does |
|---|---|
| `--frames N` | Runs N `PROCESS()` frames (default 6, matching the ESP32). |
| `--forever`, `-f` | Runs `PROCESS()` forever at `FPS`; **Ctrl+C stops cleanly**. |
| `--main <path>` | Where to read the selected program for `--embedded` (default `esp32/main.cpp`). |
| `--dump-tokens` | Prints the token stream before running (Resiris CLI frontend format). |
| `--dump-ast` | Prints the parsed AST before running (Resiris CLI frontend format). |
| `--version`, `--help` | Version / usage. |

Both targets share one pipeline, `galena::run_program` in
`lib/GalenaRuntime/src/galena_runtime.cpp`, and compile the same `lib/Resiris`
sources. The only
difference between them is the installed text sink: stdout on a host, the serial
port on the device. `make embedded` reads the `const char* source = ...;` line
out of `esp32/main.cpp`, so it cannot drift from the firmware. The number of
`PROCESS()` lifecycle frames defaults to 6 on both, and `--frames N` overrides
it.

Exit codes are 0 for success (including a clean Ctrl+C stop), 1 when the program
raised or the file is invalid, 2 for a usage error.

`--frames` exists because the ESP32 build hard-codes six frames: a program with
no `PROCESS` block behaves the same at any count, but a timer-driven one needs
more frames to see its callbacks fire. Raise it when iterating on a program
whose timers you want to watch repeatedly.

`make test` skips programs that include an `EspOnly` module, because those can
only run on the device, and programs listed in `HOST_SKIP_PROGRAMS` that need a
graphical display or special setup (such as `programs/rsdisplay_test.resy`).
Add an ESP-only module to `ESP_ONLY_MODULES` in the `Makefile`; add a
host-only-test program to `HOST_SKIP_PROGRAMS`.

### ESP32 hardware tests

The hardware tests are ordinary Resiris programs in `programs/`, so they use the
same build menu as every other program:

```bash
pio run -t upload        # choose one of the test programs from the menu
pio device monitor       # 115200 baud, watch the PASS/FAIL lines
```

Each test prints one `PASS` or `FAIL` line per check and ends with a failure
count. A failing check stops the program with an error, so a run that ends with
`Resiris: OK` and `failures: 0` passed completely.

| Program | Needs wiring | What it checks |
|---|---|---|
| `programs/rsconvert_test.resy` | none, also runs on a PC | the portable `RSConvert` functions |
| `programs/rsnetwork_test.resy` | none, ESP32 only | Wi-Fi constants, route mode, route info, both handlers |
| `programs/rsnetwork_server_test.resy` | none, also runs on a PC | the portable `RSNetwork` HTML server API |
| `programs/rsnetwork_webpage.resy` | none, ESP32 only | a basic HTML page that adds 5 to a number |
| `programs/rsnetwork_dashboard.resy` | none, ESP32 only | a live dashboard of `RSSystem` values over HTTP |
| `programs/rssignal_test.resy` | none | GPIO constants, mode switching, output calls, ADC range |
| `programs/rssignal_loopback_test.resy` | GPIO4 ↔ GPIO5 | real output-to-input digital loopback |
| `programs/rssignal_adc_test.resy` | GPIO25 ↔ GPIO32 | digital output driving an ADC input |
| `programs/rssignal_input_only_error.resy` | none | GPIO34 must be refused as an output |

The negative test is supposed to stop with an error; its header shows the exact
message to expect. The loopback tests need the listed jumper wire, because there
is no way to verify a real pad without one.

### ESP32 web demo

`programs/rsnetwork_webpage.resy` is a small end-to-end example. It starts an
access point named `galena-demo` (password `galena123`) and serves a page on
port 8080. Build it with that program selected, flash, open the serial monitor
for the printed IP address, then connect to the network and visit:

```
http://<printed-ip>:8080/
```

The page sends the entered number to `/call/add?value=<n>`; the program reads
it with `request_int_data()` and replies with `str(value) + " + 5 = ..."`.
The HTML and `/rsclient.js` are embedded as strings in the `.resy` file, since
the module serves strings and does not read files from the device.

`programs/rsnetwork_dashboard.resy` is the same idea taken further: it starts an
access point named `galena-dash` (password `galena123`) and serves a page that
polls `/call/status` once a second. The response contains uptime, CPU load and
speed, heap total/free/minimum, PSRAM, flash reservation, chip revision and the
registered module list; the client script writes those values into the page.
CPU load is drawn as a CSS ring gauge. A button adds bit/kB/MB next to each byte
value and minutes next to uptime once
a minute has passed. Both programs build response strings with `+=`,
because a long chain of `+`
operators can overflow the ESP32 `loopTask` stack.

## The language

Resiris is the language designed for this environment: small, and aimed at
event-driven and periodic device automation. Its syntax is Python-like, with
declaration keywords from C and lifecycle blocks from GDScript.

```resiris
c FPS float = 10.0

v x int = 10

fn bump(n):
	return n + 1

START():
	print_cmd(bump(x))

PROCESS(FPS):
	print_cmd("tick")
```

The constraint that shapes everything else: there is no loop construct and no
array type. Repetition comes from `PROCESS(FPS)`, which re-enters its block on
each frame without growing the interpreter's stack, or from recursion, which
reaches about five or six levels on an ESP32. That makes Resiris well suited to
describing what a device does, and unable to express iteration, so anything that
has to walk a collection, sort, search or parse belongs in a module.

- [lib/Resiris/README.md](lib/Resiris/README.md) - the language itself: what it
  is good at, what it cannot do, and the decisions that make it behave
  differently from C or Python.
- [lib/Resiris/HOW_TO_USE.md](lib/Resiris/HOW_TO_USE.md) - the full reference,
  covering every type and statement, scoping, and the error model.
- [lib/Resiris/MODULES.md](lib/Resiris/MODULES.md) - index of the built-in
  modules, each with its own API reference under `lib/Resiris/modules/`.
- [lib/Resiris/WRITING_MODULES.md](lib/Resiris/WRITING_MODULES.md) - writing a
  module in C++.

The language is also maintained separately at
<https://github.com/SilentDev-nocopy/Resiris.git>.

### Programs in this repository

| File | Purpose |
|---|---|
| `programs/features.resy` | language self-test: types, operators, `mat`, closures, lifecycle, and 27 of the 29 `RSMath` functions |
| `programs/test.resy` | minimal smoke test |
| `programs/rssystem.resy` | the portable part of `RSSystem`, so it runs on both targets |
| `programs/recursion_depth.resy` | recursion-depth regression test guarding the per-frame stack cost |
| `programs/rsconvert_test.resy` | portable `RSConvert` self-test |
| `programs/rssignal_test.resy` | `RSSignal` API and state test for the ESP32 |
| `programs/rsnetwork_test.resy` | `RSNetwork` Wi-Fi and handler test for the ESP32 |
| `programs/rsnetwork_server_test.resy` | portable `RSNetwork` HTML server self-test |
| `programs/rsnetwork_webpage.resy` | ESP32 access point serving a basic web page |
| `programs/rsnetwork_dashboard.resy` | ESP32 access point serving a live RSSystem dashboard |
| `programs/rssignal_loopback_test.resy` | GPIO4 ↔ GPIO5 digital loopback test |
| `programs/rssignal_adc_test.resy` | GPIO25 → GPIO32 ADC loopback test |
| `programs/rssignal_input_only_error.resy` | expected-error test: GPIO34 cannot be an output |
| `programs/esp32_load_test.resy` | sustained interpreter CPU load with periodic CPU and heap readings |
| `programs/accelerating_blink.resy` | GPIO25 LED blinking that gets 20% faster after each toggle, down to a 50 ms interval |

## Architecture

The intended stack, from user program down to hardware:

```text
┌─────────────────────────────────────┐
│              GALENA                 │
│                                     │
│  ┌───────────────────────────────┐  │
│  │       Resiris Programs        │  │
│  ├───────────────────────────────┤  │
│  │         Galena Runtime        │  │
│  ├───────────────────────────────┤  │
│  │         Galena System         │  │
│  ├───────────────────────────────┤  │
│  │           Firmware            │  │
│  ├───────────────────────────────┤  │
│  │            Hardware           │  │
│  └───────────────────────────────┘  │
│                                     │
└─────────────────────────────────────┘
```

The top two layers are real. The runtime is an AST interpreter, and the Galena System layer has not been started.
There is no designed firmware layer yet either; `esp32/main.cpp` is an Arduino
sketch that boots the interpreter and runs one embedded program, which is
scaffolding rather than the intended system. Hardware is a generic
ESP32-DevKitC for now.

The long-term flow is write, compile, transfer, run: compiled programs would be
transferred over USB or Wi-Fi, stored on the device and selected at runtime.
None of those steps exist yet.

## Repository layout

```text
Galena/
├── README.md
├── LICENSE
├── platformio.ini          # esp32dev / Arduino, C++17, src_dir = esp32
├── Makefile                # the PC build
├── esp32/
│   └── main.cpp            # the device entry point
├── pc/
│   └── main.cpp            # the host entry point
├── scripts/
│   ├── generate_programs.py # embeds programs/*.resy into a C++ header
│   └── generate_modules.py  # turns modules/*.hpp into the module list
├── programs/               # the .resy programs that can be built and run
└── lib/
    ├── GalenaRuntime/      # the run pipeline both targets share
    │   └── src/
    │       ├── galena_runtime.{hpp,cpp}
    │       ├── generated_programs.hpp  # generated, do not edit
    │       └── generated_modules.hpp   # generated, do not edit
    └── Resiris/
        ├── README.md
        ├── HOW_TO_USE.md
        ├── MODULES.md
        ├── WRITING_MODULES.md
        ├── System/         # the language: interpreter, parser, tokenizer,
        │                   # values, modules. Each .hpp sits beside its .cpp
        └── modules/        # one .hpp + .cpp per native module
```

`esp32/` and `pc/` are the two build targets, and each holds only its own entry
point. Everything they share sits in `lib/` as a library, which PlatformIO
compiles into the firmware on its own. `platformio.ini` sets `src_dir = esp32`,
so there is no `src/` directory at all.

Inside `lib/Resiris` the split is deliberate. `System/` is the language and
knows nothing about any particular module; `modules/` holds product features.
There is no third level to remember and no header separated from the `.cpp` that
implements it. A module is **two files in `modules/` and nothing more**:
`scripts/generate_modules.py` runs before every build and writes the folder into
`generated_modules.hpp`, so **no module is ever registered by hand**. Adding one
means creating `modules/<name>.hpp` and `modules/<name>.cpp` and building.

## Roadmap

```text
1. Language     → Resiris, interpreter, runtime   ← current
2. System       → UI, input, display, storage
3. Applications → calculator, programs, games
4. Hardware     → ESP32-based Galena device
```

The hardware target is an ESP32-WROOM-32 with a 128×64 OLED display, a custom
keyboard, storage, a custom PCB and a custom enclosure. Treat those as
directions rather than committed specifications.

Still open: Its file extension, the
architecture of the Galena System, and the final hardware.

## License

MIT, see [LICENSE](LICENSE).
