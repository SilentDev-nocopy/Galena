# Resiris bug log

A chronological record of defects found in Resiris.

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

## Fix summary

| ID | Date found | Bug | Current solution | Status |
|---|---|---|---|---|
| F1 | 2026-12-17 | Large programs fail during tokenization with `std::bad_alloc` on ESP32. `Tokenizer::tokenize` grew `std::vector<Token>` without a reserve; around ~1,018 tokens the doubling step requested a 98,304 B contiguous block, but the largest free block was only 81,908 B (while ~220 KB heap was still free), so allocation failed. Affected `rsconvert_test.resy`, `features.resy`, and any ~1,000+ token program. | `lib/Resiris/System/tokenizer.cpp`: reserve token capacity up front (`source.size() / 4 + 16`) so the vector avoids a large doubling reallocation mid-tokenization. | Fixed 2026-12-18; verified on ESP32 (`rsconvert_test.resy` 83× PASS / `RSConvert failures: 0` / `Resiris: OK`; `features.resy` boots without Guru Meditation). |
| F2 | 2026-12-17 | The real F1 exception was masked. `galena::run_program()` caught `std::exception` and identified it via a `dynamic_cast` chain in `exception_name()`. For a non-Resiris exception such as `std::bad_alloc`, that `dynamic_cast` crashed inside `__dynamic_cast` (`LoadProhibited`, `EXCVADDR=0`), causing a reboot instead of printing the error. | `lib/GalenaRuntime/src/galena_runtime.cpp`: catch `resiris::ResirisError` separately and name it with the existing `dynamic_cast` chain; catch other `std::exception`s separately and print `error.what()` directly (no `dynamic_cast`), so allocation/foreign failures are reported safely. | Fixed 2026-12-18; the original `std::bad_alloc` became visible during diagnosis and the safe handler is in place. |
| F3 | 2026-12-17 (known risk; fixed 2026-12-18) | Long `+` chains evaluated recursively in `Interpreter::evaluate_binary()`, one C++ call per operator. On ESP32 this can overflow the `loopTask` stack (the same crash class warned about in the README / `rsnetwork_dashboard.resy` notes). | `lib/Resiris/System/interpreter.cpp`: flatten a left-associated `+` chain, evaluate the leftmost term once, then fold remaining right-hand terms iteratively with `apply_binary()`. Non-`+` operators keep the original path. | Fixed 2026-12-18; host tests pass and `a + b + ...` string/numeric chains evaluate correctly (`abcdefghij`, `15`). ESP32 stack-stress retest still recommended for very long chains. |
| F4 | 2026-10-01 | Resiris recursion used too much native stack per call on ESP32, limiting usable recursion depth and risking `loopTask` stack overflow. `evaluate()` kept the union of expression-branch locals alive in one dispatch frame, `execute_block()` added an extra frame per call level, and parameter binding / argument-count diagnostics kept temporaries on recursive frames. | `58ba4f3`: split `evaluate()` into per-kind `noinline` helpers, inlined the block loop into call frames, and moved parameter binding/argument-count diagnostics out of line (no language/semantics change). ESP32 `-Os` measurement: simple `return descend(n-1)` 1152→816 B/call (-29%), binary `return descend(n-1)+1` 1536→1296 B/call (-16%). | Fixed 2026-10-01 (measured on ESP32; commit notes host test suite 3/3, 0 failures). |
| F5 | 2026-10-03 | An ESP-only module could be handled incorrectly on PC: target choice was not enforced at compile time, and missing hardware calls had no safe return value (a fake value would let a script take the wrong branch). | `7856b4a`: made `Module::target()` mandatory (`EspOnly`/`EspAndPc`), made the registry refuse ESP-only modules at `<include>` on host builds before emitting output, and added `program_name`/`host_build` to `RunOptions` for a clear error. | Fixed 2026-10-03. |
| F6 | 2026-10-06 | `lib/Resiris/System/tokenizer.cpp` used character-classification helpers but did not include `<cctype>`, so builds could fail depending on toolchain/header leakage. | `a60dcf9`: added the missing `<cctype>` include (and missing standard includes in `pc/main.cpp`). | Fixed 2026-10-06. |
| F7 | 2026-11-25 | Host `make test` did not skip `programs/rsnetwork_dashboard.resy`; the RSNetwork module is portable, but that dashboard program requires ESP32 Wi-Fi and is device-only. | `098f286`: added `programs/rsnetwork_dashboard.resy` to `HOST_SKIP_PROGRAMS` and refreshed the generated program list/docs. | Fixed 2026-11-25. |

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
| 15:30:16 | `esp32_load_test.resy` | INCONCLUSIVE | `Adaptive load test started; reset the ESP32 to stop.` No crash in 12 s, but the 5 s `report_status` block never prints in that capture. | The 392 KB capture contained only two unique printable runs (banner/startup); the report text was not present. Cause not confirmed from that capture alone. |
| 2026-12-18 03:23:43 | `rsconvert_test.resy` | PASS (after fix) | 83× `PASS`, `RSConvert failures: 0`, `Resiris: OK` | Re-run after reserving tokenizer capacity up front and splitting Resiris/non-Resiris exception handling. |
| 2026-12-18 03:35:57 | `features.resy` | PASS (after fix) | Boots and runs; no `Guru Meditation` / reboot in a 12 s capture. | Same fix; previously crashed during tokenization. |
| 2026-12-18 03:37:27 | `esp32_load_test.resy` | PASS | `--- ESP32 load manager ---`, `Interpreter load: 99.21099090576172%`, `Work units/frame: 1 (max 3)`, `Free memory: 252184 bytes`, `Minimum free memory: 245060 bytes`, `Uptime: 12.871438 seconds` | Re-run after the fixes; the 5 s report fires. The earlier missing report was not reproduced. |
| 2026-12-24 10:31 | `rsnetwork_dashboard.resy` (after toolchain upgrade to `espressif32` 9.0.0) | FAIL | `ResirisError: std::bad_alloc` right after `before tokenize free=278148 largest=110580` | F1 regression on the new core: `sizeof(Token)` grew to 56 B and `source.size() / 4 + 16` asked for 2,390 × 56 ≈ 133,840 B for 9,496 B of mostly string-literal source, exceeding the largest free block; the program actually needs only 453 tokens (25,368 B). |
| 2026-12-24 10:40 | `rsnetwork_dashboard.resy` (after capacity fix) | PASS | `ESP32 live dashboard`, `=== hardware report ===`, `IP: 192.168.4.1`, `Dashboard: http://192.168.4.1:8080`, continuous `uptime` ticks, no crash | Tokenizer reserve now skips string literal contents and caps capacity to the largest free heap block (`largest - 1024` / `sizeof(Token)`). |

## [1] Large programs die with `std::bad_alloc` during tokenization

**Status:** fixed (2026-12-18, verified on ESP32). **Affected:** `rsconvert_test.resy` (7,149 B, 130 lines),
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

**Fix**

- `lib/Resiris/System/tokenizer.cpp`: reserve token capacity up front
  (`source.size() / 4 + 16`) so the vector does not double into a large
  contiguous block mid-tokenization.
- `lib/GalenaRuntime/src/galena_runtime.cpp`: catch `resiris::ResirisError`
  separately and handle other `std::exception`s without `dynamic_cast`, so a
  `std::bad_alloc` (or any other non-Resiris exception) reports its message
  instead of crashing in `__dynamic_cast`.

**Verification (ESP32, 2026-12-18):** `rsconvert_test.resy` → 83× PASS, `RSConvert failures: 0`, `Resiris: OK`. `features.resy` boots/runs with no Guru Meditation. `esp32_load_test.resy` prints its 5 s load-manager report (free memory 252184 B, min 245060 B).

**Follow-up (2026-12-24, `espressif32` 9.0.0 / Arduino core 4.4.0):** the raw-source estimate over-reserved on programs with long string literals: `rsnetwork_dashboard.resy` (9,496 B, 453 tokens) reserved 2,390 × 56 B = 133,840 B with only 110,580 B contiguous free, so `reserve()` itself threw `std::bad_alloc`. `estimate_token_capacity()` now skips bytes inside string literals, and on `ARDUINO` the reserved capacity is capped to `(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) - 1024) / sizeof(Token)`. Verified on ESP32: dashboard boots and serves its AP/homepage; all 17 programs re-tested on hardware.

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
