# RSDisplay

`RSDisplay` draws graphics in a native window on PC and is intended to draw on
an attached ESP display module later. The **PC backend is implemented** using
**Python + Tk** (`tkinter`) in a separate process. There is no raylib dependency
and no browser-based fallback. Windows and Linux use the same backend; Python
with Tk must be installed on the machine. On ESP32 the display hardware is not
chosen yet, so all display methods raise a `ModuleError` until the device
backend is implemented.

Include with `<include> RSDisplay`. See the
[module index](../../MODULES.md) for the other built-in modules.

## Implementation notes

- Module target: `EspAndPc`.
- PC backend: [`rsdisplay_backend.py`](rsdisplay_backend.py) in this folder,
  kept as a separate file so it is easy to edit. The C++ module starts Python
  with `-u` and exchanges line-based commands over stdin/stdout. Tk runs no
  `mainloop()` of its own; `process()` pumps Tk events once per frame.
- Finding the backend script (in order): the `RSDISPLAY_BACKEND` environment
  variable, `lib/Resiris/modules/RSDisplay/rsdisplay_backend.py` relative to
  the working directory, then the same path relative to the executable.
- Python interpreter: `RSDISPLAY_PYTHON` if set (used exclusively); otherwise
  `py -3`, `python`, `python3` on Windows and `python3`, `python` elsewhere.
- ESP backend: not implemented. Until the display hardware is known, every
  window/drawing method raises a `ModuleError` on the device rather than
  silently doing nothing. `RSDisplay.create_window()` still returns a handle.
- All arguments and return values are scalars (`int`, `bool`, `string`), as
  required by the Resiris module registry. Colors are three `int` components
  in the 0..255 range.
- Mutating methods return the same handle (chainable); reading methods return
  values. Wrong arity or type raises the standard module signature error; bad
  state, missing Python/Tk or unconfigured ESP hardware raises `ModuleError`.

## Constructor

| Call | Arguments | Result |
|---|---|---|
| `RSDisplay.create_window()` | none | A new `ModuleObject` window handle |

`create_window()` only creates the state object; it does not open the window.

## Window lifecycle and properties

| Method | Arguments | Result | Description |
|---|---|---|---|
| `init_window(width int, height int, title string)` | 3 | window handle | Opens the PC window; selects/initializes the ESP display when the backend exists. |
| `process()` | none | `bool` | Pumps Tk events and presents one frame; `true` while the window is open, `false` once closed. Call from `PROCESS(FPS)`. |
| `is_window_open()` | none | `bool` | `false` before `init_window()` and after `close_window()` or user close; `true` while the window is open. |
| `close_window()` | none | window handle | Closes the window and stops the backend process. |
| `set_window_title(title string)` | 1 | window handle | Changes the window title at runtime. |
| `get_window_title()` | none | `string` | Current window title. |
| `set_window_size(width int, height int)` | 2 | window handle | Resizes the window at runtime. |
| `get_window_width()` | none | `int` | Current configured window width. |
| `get_window_height()` | none | `int` | Current configured window height. |

## Drawing

All drawing methods return the window handle (chainable). Drawing commands
apply to the current frame; `process()` presents them.

| Method | Arguments | Description |
|---|---|---|
| `clear_window(red int, green int, blue int)` | 3 | Clears the drawing surface to the given color; does not reset the title or size. |
| `draw_pixel(x int, y int, red int, green int, blue int)` | 5 | Draws a single pixel. |
| `draw_line(x1 int, y1 int, x2 int, y2 int, red int, green int, blue int)` | 7 | Draws a line. |
| `draw_rectangle(x int, y int, width int, height int, red int, green int, blue int)` | 7 | Draws an outlined rectangle. |
| `fill_rectangle(x int, y int, width int, height int, red int, green int, blue int)` | 7 | Draws a filled rectangle. |
| `draw_text(x int, y int, text string, red int, green int, blue int, font_size int)` | 7 | Draws text with the given Tk font size. |

Coordinates are 0-based pixels with `(0, 0)` at the top-left corner, and must
be non-negative. Window width/height, rectangle width/height and `font_size`
must be at least 1; color components must be 0..255. The PC window size defines
the coordinate space; how coordinates map on the ESP display will be documented
once its hardware and resolution are chosen.

## Usage

```resiris
<include> RSDisplay

c FPS float = 30.0
v display ModuleObject = RSDisplay.create_window()

START():
	display.init_window(320, 240, "Galena Display")

PROCESS(FPS):
	display.clear_window(0, 0, 0)
	display.draw_text(10, 10, "hello", 255, 255, 255, 16)
	display.fill_rectangle(20, 40, 80, 30, 0, 128, 255)
	v open bool = display.process()
```

## Errors

- Calling drawing/lifecycle methods (other than `is_window_open()`) before
  `init_window()`, or after the window was closed, raises a `ModuleError`.
- On PC, if Python/Tk cannot be started or `rsdisplay_backend.py` is missing,
  `init_window()` raises a `ModuleError`.
- On ESP32, every window/drawing method raises a `ModuleError` until the
  hardware backend is implemented.
- Invalid coordinates, sizes, font sizes or color components raise a
  `ModuleError`.
