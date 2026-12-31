# RSDisplay

`RSDisplay` is planned to display graphics in a native window on PC and, later,
on an attached ESP display module. It is **not implemented yet**: this document
is the API specification, not a description of working behavior.

On PC the backend will be **Python + Tk** (`tkinter`), running as a separate
process driven by the native C++ module. There is no raylib dependency and no
browser-based fallback. Windows and Linux use the same backend; the user must
have Python with Tk available. On ESP32 the display hardware is not chosen yet,
so all display operations will raise a `ModuleError` until the ESP backend is
implemented.

Include with `<include> RSDisplay`. See the
[module index](../../MODULES.md) for the other built-in modules.

## Status and implementation notes

- Module target: `EspAndPc`.
- PC backend: Python + Tk in its own file inside this module folder, planned as
  `rsdisplay_backend.py` (kept separate so it is easy to edit). The C++ module
  will launch Python with that script and exchange line-based commands over
  stdin/stdout. Tk will be pumped from `process()` rather than running its own
  `mainloop()`.
- ESP backend: not implemented. Until the display hardware is known, every
  operation that needs the display raises a `ModuleError` on the device rather
  than silently doing nothing.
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
| `is_window_open()` | none | `bool` | Reports whether the window is still open. |
| `close_window()` | none | window handle | Closes the window and stops the backend process. |
| `set_window_title(title string)` | 1 | window handle | Changes the window title at runtime. |
| `get_window_title()` | none | `string` | Current window title. |
| `set_window_size(width int, height int)` | 2 | window handle | Resizes the window at runtime. |
| `get_window_width()` | none | `int` | Current window width. |
| `get_window_height()` | none | `int` | Current window height. |

## Drawing

All drawing methods return the window handle (chainable). Drawing commands
apply to the current frame; `process()` presents them.

| Method | Arguments | Description |
|---|---|---|
| `clear_window(red int, green int, blue int)` | 3 | Clears the drawing surface to the given color; does not reset the title or size. |
| `draw_pixel(x int, y int, red int, green int, blue int)` | 6 | Draws a single pixel. |
| `draw_line(x1 int, y1 int, x2 int, y2 int, red int, green int, blue int)` | 7 | Draws a line. |
| `draw_rectangle(x int, y int, width int, height int, red int, green int, blue int)` | 7 | Draws an outlined rectangle. |
| `fill_rectangle(x int, y int, width int, height int, red int, green int, blue int)` | 7 | Draws a filled rectangle. |
| `draw_text(x int, y int, text string, red int, green int, blue int, font_size int)` | 8 | Draws text. |

Coordinates are 0-based pixels with `(0, 0)` at the top-left corner. The PC
window size defines the coordinate space; how coordinates map on the ESP
display will be documented once its hardware and resolution are chosen.

## Planned usage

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

## Errors (planned)

- Calling drawing/lifecycle methods before `init_window()` raises a
  `ModuleError`.
- On PC, if Python/Tk cannot be started or `rsdisplay_backend.py` is missing,
  `init_window()` raises a `ModuleError`.
- On ESP32, every window/drawing operation raises a `ModuleError` until the
  hardware backend is implemented.
- Invalid coordinates, sizes, font sizes or color components raise a
  `ModuleError`.
