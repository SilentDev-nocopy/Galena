# RSBase

`RSBase` provides stateful handles for timers and for in-memory collections
(`list` and `dict`). It is available on PC and ESP32. Include it with
`<include> RSBase`. See the [module index](../../MODULES.md) for the other
built-in modules.

Values stored in collections are **scalar only**: `int`, `float`, `string`, or
`bool`. `ModuleObject` and `FunctionalObject` values cannot be stored (and the
registry rejects them as module arguments). There is no nesting: a list or dict
cannot contain another list or dict.

Mutating methods return the same handle (chainable). Reading methods return a
value. On a bad index, a missing key, or an operation on an empty list,
`RSBase` raises a `ModuleError`. Wrong argument count or type raises the
standard module signature error.

## Timers

`RSBase.await()` creates a timer handle that can schedule a named Resiris
function to run after a timeout.

| Call | Arguments | Result |
|---|---|---|
| `RSBase.await()` | none | A `ModuleObject` timer handle |
| `timer.set_timer(seconds)` | one number | Timer handle; starts or replaces the countdown |
| `timer.on_timeout("function_name")` | one string | Timer handle; sets the callback name |
| `timer.reset_timer()` | none | Timer handle; restarts the previous duration from now |
| `timer.stop_timer()` | none | Timer handle; stops the countdown |
| `timer.free_timer()` | none | Timer handle; stops and marks the timer freed |
| `timer.process()` | none | `float` seconds remaining, or `0.0` if stopped or expired |

The handle methods return the same timer state wrapped in a `ModuleObject`,
except `process()`, which returns a `float`. The timer does not advance by
itself: call `process()` regularly, normally once per `PROCESS(FPS)` frame.
When the countdown expires, `process()` returns `0.0` and schedules the
callback at most once. The interpreter invokes the named function after the
object-method call completes. Set or reset the timer to allow another timeout.

`set_timer` records the current interpreter time and starts the requested
duration. `reset_timer` uses the last configured duration. `stop_timer` makes
subsequent `process()` calls return `0.0`; resetting restarts it. `free_timer`
also stops and marks the state as freed, but the returned handle still refers
to that state. `set_timer()` or `reset_timer()` can reactivate it; the module
does not invalidate a handle after `free_timer()`.

The callback must name a Resiris function. The module does not validate the
name when `on_timeout` is called; an invalid callback name fails when the
interpreter tries to invoke it.

```resiris
<include> RSBase

c FPS float = 10.0
v timer ModuleObject = RSBase.await()

START():
	timer.set_timer(0.5)
	timer.on_timeout("timeout")

PROCESS(FPS):
	print_cmd(timer.process())

fn timeout():
	print_cmd("timer expired")
```

## Lists

`RSBase.list()` creates a new, empty, ordered list handle.

| Call | Arguments | Result |
|---|---|---|
| `RSBase.list()` | none | A `ModuleObject` list handle |
| `list.push(value)` | scalar | List handle; appends to the end |
| `list.get(i)` | `int` index | The element at `i` (0-based); does not remove it |
| `list.get_last()` | none | The last element (peek); does not remove it |
| `list.set(i, value)` | `int` index, scalar | List handle; replaces the element at `i` |
| `list.insert(i, value)` | `int` index, scalar | List handle; inserts before `i` |
| `list.remove(i)` | `int` index | List handle; removes the element at `i` |
| `list.remove_last()` | none | List handle; removes the last element |
| `list.size()` | none | `int` number of elements |
| `list.clear()` | none | List handle; removes every element |
| `list.has(value)` | scalar | `bool`; whether any element equals `value` |
| `list.index_of(value)` | scalar | `int` index of the first equal element, or `-1` |

`get` and `set` require `0 <= i < size`. `insert` accepts `0 <= i <= size`
(`i == size` appends, like `push`). `remove` requires a valid index.
`get_last` and `remove_last` raise an error on an empty list.

`get`/`get_last` read and return a value (they do not mutate). `remove` and
`remove_last` mutate and return the handle (chainable); to keep the removed
value, read it first with `get`/`get_last`.

`has` and `index_of` compare with Resiris value equality (`==`).

```resiris
<include> RSBase

v a ModuleObject = RSBase.list()
a.push(10).push(20).push(30)
a.remove(0).set(0, 99)          ## chained mutations
print_cmd(a.get(0))             ## 99
print_cmd(a.get_last())         ## 30  (peek, not removed)
a.remove_last()                 ## removes 30, returns the handle
print_cmd(a.size())             ## 1
print_cmd(a.has(99))            ## True
print_cmd(a.index_of(99))       ## 0
```

## Dicts

`RSBase.dict()` creates a new, empty dictionary handle. Keys and values are
both scalars (`int`, `float`, `string`, `bool`).

| Call | Arguments | Result |
|---|---|---|
| `RSBase.dict()` | none | A `ModuleObject` dict handle |
| `dict.set(key, value)` | scalar key, scalar value | Dict handle; inserts or replaces |
| `dict.get(key)` | scalar key | The value for `key` |
| `dict.has(key)` | scalar key | `bool`; whether `key` exists |
| `dict.remove(key)` | scalar key | Dict handle; removes `key` |
| `dict.size()` | none | `int` number of entries |
| `dict.keys()` | none | A new `ModuleObject` list handle containing the keys |
| `dict.clear()` | none | Dict handle; removes every entry |

`get` and `remove` raise an error when the key is missing.

### Key identity (strict)

A dict key is identified by the pair **(type, value)**, not by value alone.
Keys of different types are always different keys, even when their values look
similar:

- `1` (`int`) and `1.0` (`float`) are different keys.
- `true` (`bool`) is different from any number (Resiris `bool` is not numeric).
- `"1"` (`string`) is different from every non-string key.

This is intentionally stricter than Resiris `==` numeric comparison, so dict
lookup is unambiguous.

`keys()` returns a new, independent list handle filled with the keys in
insertion order. Modifying that list does not affect the dict, and it can be
walked by index:

```resiris
<include> RSBase

v d ModuleObject = RSBase.dict()
d.set("name", "galena").set(1, 100).set(true, 3.5)
d.set(1.0, "float key")          ## a different key from 1 (int)

print_cmd(d.get("name"))         ## galena
print_cmd(d.has(1.0))            ## True
print_cmd(d.size())              ## 4

v ks ModuleObject = d.keys()     ## list handle, insertion order
print_cmd(ks.size())             ## 4
print_cmd(ks.get(0))             ## name

d.remove("name")
d.clear()
```

## Notes

- Each `list()` / `dict()` / `await()` call creates a fresh, independent
  handle. Handles hold their own state (no string encoding, no file prefix).
- Collection contents are scalars only; there is no nesting and no
  `ModuleObject` / `FunctionalObject` storage.
- `function_names()` (and therefore `RSBase[FUNCTIONS]`) lists every callable
  name exposed by the module, including these collection methods.
