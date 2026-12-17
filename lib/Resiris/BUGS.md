# Resiris bug log

A chronological record of defects found in Resiris. When something breaks, add
a row to the table and, for a new failure mode, a short section explaining how
it arises. Keep entries in English, as in the rest of the project.

## Test environment

- Date: 2026-12-17 (Europe/Budapest, UTC+1).
- Board: ESP32 (CP2102 USB-UART) on `/dev/ttyUSB0`, 115200 baud.
- Build: PlatformIO 6.2.0, `esp32dev` environment.
- Program selection: the menu in `scripts/generate_programs.py`; a build was
  driven with `printf '<n>\n' | pio run -t upload`.
- Serial capture: a small pyserial 3.5 script reading `/dev/ttyUSB0` at 115200.
  Raw logs were kept outside the repository.
- No verdict below comes from the host runner (`make test`); every program was
  flashed to and executed on the device.

## Results, chronological

| Time (UTC+1) | Program | Verdict | Exact error / observation | How it arises |
|---|---|---|---|---|
| 15:15:45 | `features.resy` (firmware already on the board) | CRASH | `Guru Meditation Error: Core 1 panic'ed (LoadProhibited)`, `EXCVADDR=0x00000000`; backtrace `0x4019af11` → `0x400d3609` → `0x400d2342` → `0x400d5512` | Same root cause as `rsconvert_test` below; identified only after instrumentation. |
| 15:17:38 | `rsconvert_test.resy` | DIAGNOSIS | `DIAG what: std::bad_alloc` printed before the crash | The real exception is `std::bad_alloc`, not a Resiris error. |
| 15:18:42 | `rsconvert_test.resy` | DIAGNOSIS | `[heap] start: 296564`, `[heap] after modules: 295800`, `[heap] before tokenize: 295800`, then `std::bad_alloc` | Heap starts healthy; it is consumed inside `Tokenizer::tokenize`. |
| 15:19:28 | `test.resy` | PASS | `30`, `Resiris: OK` | Small program (65 bytes) tokenizes and runs; size matters, not the runtime. |
| 15:20:36 | `rsconvert_test.resy` | DIAGNOSIS | Per-line `[tok]` trace: 860 tokens @ 220656 B free by line 86, 1018 tokens @ 219992 B free by line 98 | Steady heap loss per line from token and string allocation. |
| 15:21:49 | `rsconvert_test.resy` | DIAGNOSIS | `[tok] line 98: tokens=1018 heap=219992 largest=81908` | ~220 KB free in total, but only 81,908 B contiguous. |
| 15:22:56 | `rsconvert_test.resy` | FAIL | `std::bad_alloc` → `Guru Meditation (LoadProhibited)`, 4 boots in one capture | Vector growth needs 98,304 B contiguous; only 81,908 B available. See [1]. |
| 15:23:29 | `rsnetwork_server_test.resy` | PASS | 7× `PASS`, `RSNetwork server failures: 0`, `Resiris: OK` | Portable socket/server path; no Wi-Fi scan involved. |
| 15:24:03 | `rsnetwork_test.resy` | INCONCLUSIVE | Only 6 `PASS` lines in a 5 s capture; no crash | `WiFi.scanNetworks()` at `rsnetwork_test.resy:33` takes longer than 5 s. |
| 15:24:36 | `rssignal_adc_test.resy` | FAIL | `FAIL adc near supply`, `ResirisError: line 36, column 1: line 37, column 2: division by zero`, `RSSignal ADC failures: 1` | GPIO25 (ADC) is not wired to GPIO32 (drive); the `1 / 0` at line 37 is the deliberate abort. |
| 15:25:08 | `rssignal_input_only_error.resy` | EXPECTED ERROR | `ResirisError: line 16, column 1: RSSignal.set_signal_mode: GPIO34 is input-only` | Negative test: writing to an input-only pin must be refused. Not a defect. |
| 15:25:42 | `rssignal_loopback_test.resy` | FAIL | `FAIL low after stop`, `FAIL low after second stop`, `division by zero`, `RSSignal loopback failures: 2` | GPIO4 and GPIO5 are not jumpered together, so the sense pin never follows the drive pin. |
| 15:26:16 | `rssignal_test.resy` | PASS | 21× `PASS`, `RSSignal failures: 0`, `Resiris: OK` | No external wiring needed. |
| 15:26:49 | `recursion_depth.resy` | PASS | `1 2 1 3 2 1 4 3 2 1 5 4 3 2 1 done`, `Resiris: OK` | Five recursion levels fit the task stack; rules out stack overflow. |
| 15:27:22 | `features.resy` | FAIL | `Guru Meditation (LoadProhibited)`, same backtrace as 15:15:45 | 3,517 B / 164 lines still crosses the token-vector limit. |
| 15:29:23 | `rsnetwork_test.resy` | PASS | 14× `PASS`, `route info: rsnetwork-test s***w`, `RSNetwork failures: 0`, `Resiris: OK` | With a 25 s capture the Wi-Fi scan completes; earlier result was a capture-time artifact. |
| 15:30:16 | `esp32_load_test.resy` | INCOMPLETE | `Adaptive load test started; reset the ESP32 to stop.` No crash in 12 s, but the 5 s `report_status` block never prints. | `report_timer` does not appear to fire; needs follow-up, cause not yet confirmed. |

## [1] Large programs die with `std::bad_alloc` during tokenization

**Status:** open. **Affected:** `rsconvert_test.resy` (7,149 B, 130 lines),
`features.resy` (3,517 B, 164 lines), and any program with roughly 1,000+ tokens.

**How it arises**

1. `Tokenizer::tokenize` builds a `std::vector<Token>`. A `Token` is 48 B, so a
   1,024-element vector occupies 49,152 B.
2. At around token 1,018 the vector grows to 2,048 elements, which requires one
   contiguous 98,304 B block.
3. At that moment the heap has ~220 KB free, but fragmentation limits the
   largest contiguous block to 81,908 B. `malloc` fails and `std::bad_alloc`
   is thrown.
4. `run_program` catches `std::exception`, then calls `exception_name()` in
   `lib/GalenaRuntime/src/galena_runtime.cpp:59`. Its `dynamic_cast` chain only
   knows Resiris error types; casting a `std::bad_alloc` crashes inside
   `__dynamic_cast` with `LoadProhibited` (`EXCVADDR=0`), so the true error is
   masked and the ESP32 reboots.

Decoded backtrace of the secondary crash:

```
0x4019af11: __dynamic_cast (dyncast.cc:69)
0x400d3609: galena::run_program (galena_runtime.cpp:59, inlined :155)
0x400d2342: setup() (esp32/main.cpp:31)
0x400d5512: loopTask(void*) (Arduino core main.cpp:42)
```

**What is not the cause**

- Not a stack overflow: `recursion_depth.resy` reaches five levels and finishes.
- Not the total heap size: ~220 KB was free when the allocation failed.
- Not the module registry or startup: heap was 295,800 B before tokenization.

**Ideas to investigate**

- Reserve capacity up front from the source length, or grow by a fixed chunk
  instead of doubling, so no single large contiguous block is needed.
- Reduce `Token`'s footprint (the `std::variant` dominates its 48 B).
- Make `exception_name()` handle unknown exception types without
  `dynamic_cast` on foreign RTTI, so the original message survives.

## [2] Wi-Fi test can look hung with a short serial capture

**Status:** resolved (test-environment artifact). At 15:24:03 a 5 s capture
ended after six `PASS` lines because `WiFi.scanNetworks()` in
`lib/Resiris/modules/rsnetwork.cpp:407` had not returned yet. A 25 s capture at
15:29:23 completed with 0 failures. Allow at least 20 s when running
`rsnetwork_test.resy` on hardware.

## [3] GPIO tests need physical jumpers

**Status:** expected, not a defect. `rssignal_loopback_test.resy` requires
GPIO4 ↔ GPIO5, and `rssignal_adc_test.resy` requires GPIO25 ↔ GPIO32. Without
them the corresponding `FAIL` and the intentional `1 / 0` abort at the end of
each test are correct. `rssignal_input_only_error.resy` likewise must fail on
GPIO34.

## Adding an entry

Copy this block under **Results, chronological** and, if needed, add a numbered
section below:

```
| YYYY-MM-DD HH:MM:SS | program.resy | PASS / FAIL / CRASH / DIAGNOSIS | exact error text | how it arises |
```

Include the capture time, the unmodified error string, and the mechanism rather
than a guess. Mark observations whose cause is unconfirmed as `INCOMPLETE` or
`INCONCLUSIVE` and update them when the cause is known.
