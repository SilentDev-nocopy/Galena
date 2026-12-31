#!/usr/bin/env python3
"""Tk backend for the RSDisplay Resiris module.

One command per line on stdin, one response per line on stdout. The native
module starts this script with Python's -u flag and drives it synchronously:
there is no mainloop(); Tk events are pumped once per frame by PROCESS.

Text arguments are escaped so that spaces, newlines and empty strings survive
the line-based protocol:
    \\       -> literal backslash
    \\s      -> space
    \\n      -> newline
    \\r      -> carriage return
    \\t      -> tab
    \\e      -> empty string (as a whole token)
"""

import sys


def encode(text):
    if text == "":
        return "\\e"
    out = []
    for ch in text:
        if ch == "\\":
            out.append("\\\\")
        elif ch == " ":
            out.append("\\s")
        elif ch == "\n":
            out.append("\\n")
        elif ch == "\r":
            out.append("\\r")
        elif ch == "\t":
            out.append("\\t")
        else:
            out.append(ch)
    return "".join(out)


def decode(token):
    if token == "\\e":
        return ""
    escapes = {"\\": "\\", "s": " ", "n": "\n", "r": "\r", "t": "\t"}
    out = []
    i = 0
    while i < len(token):
        if token[i] == "\\" and i + 1 < len(token):
            out.append(escapes.get(token[i + 1], token[i + 1]))
            i += 2
        else:
            out.append(token[i])
            i += 1
    return "".join(out)


def color(red, green, blue):
    return "#{:02x}{:02x}{:02x}".format(red, green, blue)


class Backend:
    def __init__(self):
        self.root = None
        self.canvas = None
        self.width = 0
        self.height = 0
        self.title = ""
        self.open = False

    def on_close(self):
        self.open = False

    def destroy(self):
        self.open = False
        if self.root is not None:
            try:
                self.root.destroy()
            except Exception:
                pass
            self.root = None
            self.canvas = None

    def init(self, width, height, title):
        self.destroy()
        try:
            import tkinter as tk
        except Exception as exc:
            raise RuntimeError("Python Tk (tkinter) is not available: " + str(exc))
        try:
            root = tk.Tk()
        except Exception as exc:
            raise RuntimeError("could not open a Tk window: " + str(exc))

        self.root = root
        self.width = width
        self.height = height
        self.title = title
        root.title(title)
        root.geometry("{}x{}".format(width, height))
        root.minsize(1, 1)
        self.canvas = tk.Canvas(
            root, width=width, height=height, highlightthickness=0, bg="#000000"
        )
        self.canvas.pack(fill="both", expand=True)
        root.protocol("WM_DELETE_WINDOW", self.on_close)
        self.open = True
        root.update()

    def require_canvas(self):
        if self.root is None or self.canvas is None or not self.open:
            raise RuntimeError("window is not open")
        return self.canvas

    def process(self):
        if self.root is None:
            return False
        try:
            self.root.update()
        except Exception:
            if not self.open:
                self.destroy()
                return False
            raise
        if not self.open:
            self.destroy()
        return self.open


def integer(token):
    try:
        return int(token)
    except ValueError:
        raise RuntimeError("invalid integer argument: " + token)


def dispatch(backend, line):
    parts = line.rstrip("\r\n").split(" ")
    command = parts[0]
    args = parts[1:]

    if command == "QUIT":
        backend.destroy()
        return "BYE"

    if command == "INIT":
        if len(args) != 3:
            raise RuntimeError("INIT needs 3 arguments")
        backend.init(integer(args[0]), integer(args[1]), decode(args[2]))
        return "OK"

    if command == "PROCESS":
        return "BOOL " + ("1" if backend.process() else "0")

    if command == "IS_OPEN":
        return "BOOL " + ("1" if backend.open else "0")

    if command == "CLOSE":
        backend.destroy()
        return "OK"

    if command == "SET_TITLE":
        if len(args) != 1:
            raise RuntimeError("SET_TITLE needs 1 argument")
        backend.require_canvas()
        title = decode(args[0])
        backend.root.title(title)
        backend.title = title
        return "OK"

    if command == "GET_TITLE":
        backend.require_canvas()
        return "VAL " + encode(backend.title)

    if command == "SET_SIZE":
        if len(args) != 2:
            raise RuntimeError("SET_SIZE needs 2 arguments")
        canvas = backend.require_canvas()
        width, height = integer(args[0]), integer(args[1])
        backend.root.geometry("{}x{}".format(width, height))
        canvas.configure(width=width, height=height)
        backend.width = width
        backend.height = height
        backend.root.update_idletasks()
        return "OK"

    if command == "GET_WIDTH":
        backend.require_canvas()
        return "INT " + str(backend.width)

    if command == "GET_HEIGHT":
        backend.require_canvas()
        return "INT " + str(backend.height)

    if command == "CLEAR":
        if len(args) != 3:
            raise RuntimeError("CLEAR needs 3 arguments")
        canvas = backend.require_canvas()
        fill = color(integer(args[0]), integer(args[1]), integer(args[2]))
        canvas.delete("all")
        canvas.configure(bg=fill)
        return "OK"

    if command == "PIXEL":
        if len(args) != 5:
            raise RuntimeError("PIXEL needs 5 arguments")
        canvas = backend.require_canvas()
        x, y = integer(args[0]), integer(args[1])
        fill = color(integer(args[2]), integer(args[3]), integer(args[4]))
        canvas.create_rectangle(x, y, x + 1, y + 1, fill=fill, outline=fill)
        return "OK"

    if command == "LINE":
        if len(args) != 7:
            raise RuntimeError("LINE needs 7 arguments")
        canvas = backend.require_canvas()
        x1, y1, x2, y2 = (integer(args[i]) for i in range(4))
        fill = color(integer(args[4]), integer(args[5]), integer(args[6]))
        canvas.create_line(x1, y1, x2, y2, fill=fill)
        return "OK"

    if command == "RECT":
        if len(args) != 7:
            raise RuntimeError("RECT needs 7 arguments")
        canvas = backend.require_canvas()
        x, y, w, h = (integer(args[i]) for i in range(4))
        outline = color(integer(args[4]), integer(args[5]), integer(args[6]))
        canvas.create_rectangle(x, y, x + w, y + h, outline=outline)
        return "OK"

    if command == "FILL_RECT":
        if len(args) != 7:
            raise RuntimeError("FILL_RECT needs 7 arguments")
        canvas = backend.require_canvas()
        x, y, w, h = (integer(args[i]) for i in range(4))
        fill = color(integer(args[4]), integer(args[5]), integer(args[6]))
        canvas.create_rectangle(x, y, x + w, y + h, fill=fill, outline=fill)
        return "OK"

    if command == "TEXT":
        if len(args) != 7:
            raise RuntimeError("TEXT needs 7 arguments")
        canvas = backend.require_canvas()
        x, y = integer(args[0]), integer(args[1])
        text = decode(args[2])
        fill = color(integer(args[3]), integer(args[4]), integer(args[5]))
        size = integer(args[6])
        canvas.create_text(
            x, y, text=text, anchor="nw", fill=fill, font=("TkDefaultFont", size)
        )
        return "OK"

    raise RuntimeError("unknown command: " + command)


def main():
    backend = Backend()
    while True:
        line = sys.stdin.readline()
        if line == "":
            break
        line = line.rstrip("\r\n")
        if line == "":
            continue
        try:
            response = dispatch(backend, line)
        except Exception as exc:
            response = "ERR " + encode(str(exc))
        sys.stdout.write(response + "\n")
        sys.stdout.flush()
        if response == "BYE":
            break
    backend.destroy()


if __name__ == "__main__":
    main()
