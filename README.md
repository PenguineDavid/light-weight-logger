# Light-Weight-Logger

Format-string driven terminal logging library for C++, C and Java.

> Licensed under the [GNU Lesser General Public License v2.1](LICENSE)
> | Source: [github.com/PenguineDavid/light-weight-logger](https://github.com/PenguineDavid/light-weight-logger)
> | Release notes: [CHANGELOG.md](CHANGELOG.md)

---

## Table of Contents

- [Overview](#overview)
- [Repository Layout](#repository-layout)
- [Design: Compile Once, Log Fast](#design-compile-once-log-fast)
- [Format Specifier Reference](#format-specifier-reference)
- [Preset Format Styles](#preset-format-styles)
- [Concepts](#concepts)
  - [Contexts](#contexts)
  - [Tasks](#tasks)
  - [Output Sinks and Colour](#output-sinks-and-colour)
- [C++ Implementation](#c-implementation)
- [C Implementation](#c-implementation-1)
- [Java Implementation](#java-implementation)
- [C# Implementation](#c-implementation-2)
- [Cross-Port Comparison](#cross-port-comparison)
- [Building the Examples](#building-the-examples)
- [License](#license)

---

## Overview

Logger is a lightweight, zero-dependency terminal logging library. Instead of a fixed set of log levels with hard-coded output, it gives you a format-string mini-language. You register named levels at runtime, attach a format string and an ANSI colour to each, and call `log` with a level name and a message.

**Key properties:**

- No third-party dependencies in any port
- Format strings are parsed once, at registration, not on every log call (see below)
- ANSI colour output via the colour constants shipped with each port
- Dynamic `%S` padding keeps level names column-aligned automatically as you register more levels
- **Contexts**: attach `[name: value]` pairs to a level, to every level (global), for one line (one-shot), for a block (scoped), or read lazily at log time
- **Tasks**: log a tree of steps and sub-steps, emitted as one multi-line log call when the whole tree has finished
- Source-location capture (`%F`, `%L`, `%f`) in every port, using the cheapest mechanism each language offers
- Output can go to the console, any stream, or a file, and colour can be switched off for files
- Date format switchable between AU (`DD/MM/YYYY`) and US (`MM/DD/YYYY`) at runtime
- Thread-safe in every port: concurrent `log` calls never interleave within a line

---

## Repository Layout

```
logger-3.0/
  README.md
  CHANGELOG.md
  LICENSE
  CPP/
    include/Logger.hpp    C++20 API (needs Logger.cpp)
    src/Logger.cpp
    main.cpp              example
  c/
    include/Logger.h      C11 API
    src/Logger.c
    main.c                example
  java/
    src/Logger.java       Java 21+, package include
    src/Colour.java
    main.java             example
```

---

## Design: Compile Once, Log Fast

This is the main structural optimization, and it applies identically across all ports.

`add_format` / `addFormat` walks the format string character by character exactly once, at registration time, and turns it into a list of tokens (an enum tag plus, for literal text, the stored string). The compiled token list is what gets stored against the level name, not the raw format string.

`log` never re-parses a format string. It iterates the pre-compiled token list and switches on the token type, filling in the few tokens that need live data (time, date, milliseconds, thread id, source location, contexts).

- Registering a level is O(length of format string), done once.
- Every subsequent `log()` call for that level is O(number of tokens), with no string scanning.
- Adding more levels does not slow down existing ones. Only `%S` padding depends on the longest registered name, and that is a running maximum.
- The clock is read at most once per line, and only if the format has a time token, so `%T`, `%D`, `%ms` and `%Z` always agree with each other.
- Source location is only resolved if the level's format contains `%F`, `%L` or `%f` (in Java this matters, because it is a stack walk; in C and C++ it is free).

---

## Format Specifier Reference

Every format string is a plain string in which any two-character sequence starting with `%` is treated as a specifier (`%ms` and `%con` are three and four characters). All other characters are emitted verbatim. Specifiers are compiled left-to-right in a single pass at registration time. An unknown specifier, a lone `%m`, or a trailing `%` is kept as literal text.

### Colour Specifiers

| Specifier | Description |
|-----------|-------------|
| `%C` | Emit the ANSI colour registered for this level. |
| `%G` | Emit ANSI grey (`\033[90m`). Typically used for metadata. |
| `%c` | Emit ANSI reset (`\033[0m`). Required to close any colour region. |

If the format does not end with `%c`, a reset is appended automatically after the last token so colour never leaks into the next line.

### Layout Specifiers

| Specifier | Description |
|-----------|-------------|
| `%S` | Trailing spaces to align with the longest registered level name. |
| `%%` | Literal percent sign. |

### Metadata Specifiers

| Specifier | Description |
|-----------|-------------|
| `%N` | Level name. |
| `%M` | The log message. |
| `%T` | Wall-clock time `HH:MM:SS`. |
| `%D` | Date `DD/MM/YYYY` (AU, default) or `MM/DD/YYYY` (US). |
| `%ms` | Milliseconds `000`-`999`. |
| `%Z` | Local time zone name or abbreviation. See the per-port notes. |
| `%t` | Current thread id. |
| `%con` | The contexts attached to this level. See [Contexts](#contexts). |

### Source Location Specifiers

| Specifier | Description |
|-----------|-------------|
| `%F` | Source file of the call site. |
| `%L` | Line number of the call site. |
| `%f` | Function or method name at the call site. |

C++ prints the path exactly as the compiler saw it (`__FILE__`), C the same, Java prints the bare file name. Missing values print `UnknownFile`, `unknown_line` and `unknown_method`.

### How `%con` handles spaces

`%con` takes one space from the literal on each side and puts it back only when there is something to separate. So `A %con B` prints `A B` with no contexts and `A [k: 1] B` with one, never a double space. With no space next to `%con` nothing is added (`%con|%M` prints `[k: 1]|msg`).

`%con` is always parsed as the contexts token, so you cannot write a reset immediately followed by the literal text `on`. Put something between them.

---

## Preset Format Styles

These strings are used by the example files. They are ordinary strings: copy, modify, or ignore them.

### Style 1: Modern Standard

```
%C[%N]%c%S %G[%D %T %Z]%c %con -> %M
```

<img width="387" height="38" alt="Screenshot 2026-06-15 193518" src="https://github.com/user-attachments/assets/996a6b31-6c6c-4399-942b-ef085458e773" />

### Style 2: Clean Pipe Minimalist

```
%C %N %c%S | %G%T %Z%c %con | %M
```

<img width="356" height="37" alt="Screenshot 2026-06-15 193549" src="https://github.com/user-attachments/assets/5d18c676-fb53-4f63-b98b-2e92ed0a1166" />

### Style 3: Cloud Engine (with source metadata)

```
%G%D %T.%ms %Z%c %C<%N>%c%S %con %M %G(%F:%L)%c
```

<img width="468" height="39" alt="Screenshot 2026-06-16 000859" src="https://github.com/user-attachments/assets/85e0da74-685a-4981-8630-b62369cfeaa6" />

(The screenshots predate `%con`. With no contexts attached the output is identical.)

More ideas:

```
// Compact: just level and message
%C[%N]%c%S %M

// ISO-style with milliseconds
%G[%D %T.%ms]%c %C%N%c%S %M

// Thread-tagged for concurrent applications
%G[%T]%c [thread:%t] %C%N%c%S %M

// Full debug dump with source location
%C%N%c%S %M %G@ %F:%L in %f%c
```

Style 1 is the best fit for tasks, because the message is the last field and the tree prints cleanly underneath it. With style 3 the `(file:line)` tail would follow the last tree line.

---

## Concepts

### Contexts

A context is a named value shown as `[name: value]` wherever the format has `%con`. There are several kinds:

| Kind | Lives until | Applies to |
|------|-------------|------------|
| Persistent | removed by name | one level |
| One-shot | the next line logged on that level | one level |
| Scoped | the scope ends (RAII, `try`-with-resources, or an explicit end call) | one level |
| Global persistent | removed by name | every level |
| Global one-shot | the next line logged on any level | every level |

Rules:

- Order on a line: global persistent, global one-shot, level persistent, level one-shot.
- A level context with the same name as a global one **overrides** it on that level, and the global one is hidden there.
- Adding a persistent or one-shot context with an existing name replaces it. Scoped contexts always append, even if the name exists.
- One-shot contexts are consumed only by a line that is actually written. A disabled level or an unregistered name consumes nothing.
- Each context has an optional colour. When set, `[name: value]` is wrapped in it and reset afterwards.
- Contexts can be attached to a name before that level is registered; they take effect once it is.

**Values.** What "value" can be differs by language, but the model is the same: plain values are captured when you add the context, and lazy values are read each time a line is logged.

| | Plain (captured at add time) | Lazy (read at log time) |
|---|---|---|
| C++ | any `operator<<` type, `std::string`, `const char*` (copied) | a pointer to a streamable type, e.g. `&queue_depth`. A null pointer renders `null` |
| C | integers, floats, `char *` (copied) via `_Generic` | `int *`, `long long *`, `unsigned *`, `double *`, or a callback via `logger_value_fn` |
| Java | any object, rendered with `String.valueOf` when added | a `Supplier<?>`, e.g. `queue::size` |

A lazy pointer must stay valid until the context is removed. Remove the context (or end the scope) before the variable is destroyed.

**Callbacks and suppliers run while the logger holds its internal lock.** They must be quick and must not call the logger.

### Tasks

A task logs a tree of steps. Nothing is printed until the root and every sub-task have ended. Then the whole tree is emitted as one log call, so lines from other threads never land in the middle of it:

```
[INFO]    [02/12/2026 22:36:02 UTC] [app: demo] -> Deploying release 2.4.1
├─ [user: david] Fetching manifest
├─ Build
│  ├─ [user: david] [target: x86_64] Compiling 214 files
│  └─ [user: david] [target: x86_64] Linking
└─ [user: david] Uploading artifacts
```

- The first line is the root's message, formatted with the root's level format. The tree follows, drawn in the level colour with grey text.
- A context added to a task appears inline on that task's lines, captured at the moment each line is logged. A sub-task inherits its parent's contexts as they are when the sub-task is created, so adding a context to the parent afterwards does not reach it.
- Ending a task twice, or using a task after it ended, does nothing.
- Ending a parent before its children is fine. The tree is emitted when the last open node ends.
- A task that is never ended is never emitted.
- The `%F`/`%L`/`%f` of a task line is the call that ended the root. In C++, ending by destructor reports a location inside the library.

### Output Sinks and Colour

- The default sink is the console (`stdout` / `std::cout` / `System.out`). Every line is written and flushed before `log` returns.
- You can redirect to a stream you own. The logger never closes a stream you pass in.
- `set_file` opens a file the logger owns and closes it when you switch sinks or destroy the logger. It returns false and keeps the previous output if the file cannot be opened (see the per-port notes for one C++ detail).
- `set_console` goes back to the console and closes any file opened by `set_file`.
- `set_colour_enabled(false)` removes every ANSI escape: level colour, `%C`/`%G`/`%c`, context colours and tree colours. Use it for files.
- Disabled levels (`set_enable`) log nothing. Logging to an unregistered name prints `[UNREGISTERED] message` with no formatting.

---

## C++ Implementation

**Standard:** C++20 | **Files:** `Logger.hpp` + `Logger.cpp` | **Namespace:** `Colour` (ANSI constants) | **Types:** `Logger`, `loggertask`, `context`

### Setup

`Logger.hpp` is no longer header-only. Add `Logger.cpp` to your build, and put the folder containing `Logger.hpp` on your include path (`-ICPP/include` below).

```cpp
#include "Logger.hpp"

int main()
{
    Logger logger;

    std::string fmt = "%C[%N]%c%S %G[%D %T %Z]%c %con -> %M";
    logger.add_format("INFO",  fmt, Colour::CYAN);
    logger.add_format("WARN",  fmt, Colour::YELLOW);
    logger.add_format("ERROR", fmt, Colour::RED);

    logger.log("INFO", "Starting up");

    logger.add_global_context("app", "demo", Colour::CYAN);
    logger.add_context("ERROR", "code", 503, Colour::RED);
    logger.log("ERROR", "Upstream failed");     // [app: demo] [code: 503]

    int depth = 0;
    {
        auto scope = logger.begin_context("WARN", "queue", &depth);  // lazy
        depth = 17;
        logger.log("WARN", "Queue is filling");                      // [queue: 17]
    }                                                                // removed here

    auto task = logger.begin_main("INFO", "Deploying");
    task.add_context("user", "david");
    task.log("Fetching manifest");
    auto build = task.begin("Build");
    build.log("Compiling");
    build.end();
    task.end();                                 // emits the tree
}
```

### Compile

```sh
# GCC / Clang (Linux, macOS), from the repository root
g++ -std=c++20 -ICPP/include -o app main.cpp CPP/src/Logger.cpp -pthread

# MSYS2 ucrt64 (Windows)
g++ -std=c++20 -ICPP/include -o app.exe main.cpp CPP/src/Logger.cpp
```

### API Reference

#### Logger

| Member | Description |
|--------|-------------|
| `void add_format(const std::string& name, const std::string& format_string, std::string_view level_colour = Colour::WHITE)` | Register or replace a level. The colour is copied, so it may come from a temporary. |
| `void set_enable(const std::string& name, bool enabled)` | Enable or disable a level. |
| `void log(const std::string& format_name, const std::string& message, std::source_location location = std::source_location::current())` | Emit a line. Do not pass `location`. |
| `void change_date_format(std::string type)` | `"au"` (default) or `"us"`. Anything else is ignored. |
| `void set_output_stream(std::ostream& stream)` | Redirect to a stream you own. |
| `bool set_file(const std::string& path, std::ios::openmode mode = std::ios::app)` | Log to a file. Returns false if it cannot be opened. |
| `void set_console()` | Back to `std::cout`, closing any file. |
| `void set_colour_enabled(bool enabled)` | Toggle all ANSI output. |
| `void flush()` | No-op, kept for compatibility. Output is already flushed per line. |

#### Contexts (all templates, `T` is any streamable value)

| Member | Description |
|--------|-------------|
| `add_context(format_name, name, value, colour = {})` | Persistent. Replaces an existing name. |
| `add_context_once(format_name, name, value, colour = {})` | One-shot for that level. |
| `context begin_context(format_name, name, value, colour = {})` | Scoped. Removed when the returned `context` is destroyed or `pop()` is called. |
| `remove_context(format_name, name)` | Remove a persistent context. |
| `add_global_context(name, value, colour = {})` | Global persistent. |
| `add_global_context_once(name, value, colour = {})` | Global one-shot. |
| `remove_global_context(name)` | Remove a global persistent context. |

`context` is move-only. `pop()` is idempotent.

#### Tasks

| Member | Description |
|--------|-------------|
| `loggertask Logger::begin_main(format_name, message)` | Start a root task. |
| `loggertask::log(message)` | Add a line. |
| `loggertask loggertask::begin(message)` | Start a sub-task. Returns an inert task if this one has ended. |
| `loggertask::add_context(name, value, colour = {})` | Attach a context (inherited by later sub-tasks). |
| `loggertask::end()` | End the task. Also called by the destructor. |

`loggertask` is move-only, and a default-constructed one is inert.

#### Colour constants

`Colour::RESET`, `BLACK`, `RED`, `GREEN`, `YELLOW`, `BLUE`, `MAGENTA`, `CYAN`, `WHITE`, `GREY`, all `constexpr std::string_view` in namespace `Colour`.

### Notes

- **Lifetime:** a `context` or `loggertask` must not outlive the `Logger` it came from.
- **`set_file` failure:** it closes the previous file first. If a file sink was active and the new open fails, output falls back to `std::cout`.
- **Platform:** time helpers use `localtime_r` (POSIX) or `localtime_s` (Windows). `%Z` comes from `std::put_time`, which gives `AEST` or `UTC` on glibc and macOS but may give a long name on Windows.
- **Locale:** `%T` uses the C library's `%X`, which is `HH:MM:SS` in the default "C" locale. If your program calls `setlocale`, it may differ.
- **Thread safety:** two mutexes. `task_mutex` guards formats, contexts, tasks and flags and is held while a line is built. `output_mutex` guards the sink and is held only while the finished line is written. Every public method may be called from any thread, including registering levels while others log.

---

## C Implementation

**Standard:** C11 (for the type-dispatching macros) | **Files:** `include/Logger.h` + `src/Logger.c` | **Linking:** `-lpthread` on POSIX

The design maps from C++ like this:

| C++ | C |
|-----|---|
| `class Logger` | opaque `Logger *`, created with `logger_create`, freed with `logger_destroy` |
| member functions | `logger_*` free functions taking the handle first |
| `class loggertask` | opaque `LoggerTask *`, `logger_task_*` |
| RAII `context` | `LoggerScope` value, ended with `logger_scope_end` |
| `std::source_location` | `__FILE__`, `__LINE__`, `__func__`, captured by macros |
| `template<T> add_context` | `LoggerValue`, built by C11 `_Generic` |
| `std::string` messages | printf-style `logger_logf` and `logger_task_logf` |

### Setup

```c
#include "Logger.h"

int main(void)
{
    Logger *lg = logger_create();

    const char *fmt = "%C[%N]%c%S %G[%D %T %Z]%c %con -> %M";
    logger_add_format(lg, "INFO",  fmt, LOGGER_COLOUR_CYAN);
    logger_add_format(lg, "ERROR", fmt, LOGGER_COLOUR_RED);

    logger_log(lg, "INFO", "Starting up");
    logger_logf(lg, "INFO", "Processed %d items in %.1f ms", 214, 3.5);

    logger_add_global_context(lg, "app", "demo", LOGGER_COLOUR_CYAN);
    logger_add_context(lg, "ERROR", "code", 503, LOGGER_COLOUR_RED);
    logger_log(lg, "ERROR", "Upstream failed");

    int depth = 0;
    LoggerScope scope = logger_begin_context(lg, "ERROR", "queue", &depth, NULL);
    depth = 17;
    logger_log(lg, "ERROR", "Queue is filling");
    logger_scope_end(&scope);                   /* before depth goes away */

    LoggerTask *task = logger_begin_main(lg, "INFO", "Deploying");
    logger_task_log(task, "Fetching manifest");
    LoggerTask *build = logger_task_begin(task, "Build");
    logger_task_log(build, "Compiling");
    logger_task_end(build);
    logger_task_end(task);                      /* emits the tree and frees it */

    logger_destroy(lg);
    return 0;
}
```

### Compile

```sh
gcc -std=c11 -Wall -Wextra -Iinclude -o app main.c src/Logger.c -lpthread

# MSVC (VS 2019 16.8+ for _Generic)
cl /std:c11 /Iinclude main.c src\Logger.c
```

The header is also C++ safe (`extern "C"`), but the `_Generic` macros are only defined for C11 and later in C. From C++ or pre-C11 code, call the `*_v` functions with an explicit `logger_value_*()`.

### API Reference

#### Lifetime

| Function | Description |
|----------|-------------|
| `Logger *logger_create(void)` | Create a logger writing to `stdout`. |
| `void logger_destroy(Logger *lg)` | Free everything, including tasks that were never ended. Closes a file opened by `logger_set_file`. `NULL` is allowed. |

#### Configuration

| Function | Description |
|----------|-------------|
| `void logger_add_format(lg, name, format_string, level_colour)` | Register or replace a level. `level_colour` may be `NULL` (white). Strings are copied. |
| `void logger_set_enable(lg, name, enabled)` | Enable or disable a level. |
| `void logger_set_output_stream(lg, FILE *stream)` | Redirect to a `FILE *` you own. A file opened by `logger_set_file` is closed first. |
| `bool logger_set_file(lg, path, append)` | Open `path` and log to it. Returns false and leaves the output unchanged on failure. |
| `void logger_set_console(lg)` | Back to `stdout`, closing any file. |
| `void logger_set_colour_enabled(lg, enabled)` | Toggle all ANSI output. |
| `void logger_change_date_format(lg, type)` | `"au"` or `"us"`. Anything else is ignored. |
| `void logger_flush(lg)` | Flush the sink. Output is already flushed per line. |

#### Logging

| Function / macro | Description |
|------------------|-------------|
| `logger_log(lg, format_name, message)` | Macro. Captures `__FILE__`, `__LINE__` and `__func__`. |
| `logger_logf(lg, format_name, fmt, ...)` | Macro. printf-style. Checked by `-Wformat` on GCC and Clang. |
| `logger_log_at(lg, format_name, message, file, line, func)` | The function behind the macro. Use it to forward your own call site. |
| `logger_logf_at(lg, format_name, file, line, func, fmt, ...)` | Same, printf-style. |

#### Contexts

The macros below pick the value constructor from the argument type with `_Generic`. `colour` may be `NULL`.

| Macro | `_v` function (explicit `LoggerValue`) |
|-------|-----------------------------------------|
| `logger_add_context(lg, level, name, value, colour)` | `logger_add_context_v` |
| `logger_add_context_once(lg, level, name, value, colour)` | `logger_add_context_once_v` |
| `LoggerScope logger_begin_context(lg, level, name, value, colour)` | `logger_begin_context_v` |
| `logger_add_global_context(lg, name, value, colour)` | `logger_add_global_context_v` |
| `logger_add_global_context_once(lg, name, value, colour)` | `logger_add_global_context_once_v` |
| `logger_task_add_context(task, name, value, colour)` | `logger_task_add_context_v` |

Plain functions: `logger_remove_context(lg, level, name)`, `logger_remove_global_context(lg, name)`, `logger_scope_end(LoggerScope *)`.

`logger_scope_end` is idempotent and safe on a zeroed or already ended scope.

`LOGGER_VALUE(x)` accepts integer types, `float`/`double`, `char *` and `const char *` (copied), and `int *`, `long long *`, `unsigned *`, `double *` (read lazily). Plain `char` is not in the list; cast it to `int`. For anything else build a value yourself:

```c
LoggerValue logger_value_i64(long long);
LoggerValue logger_value_u64(unsigned long long);
LoggerValue logger_value_f64(double);
LoggerValue logger_value_str(const char *);            /* copied */
LoggerValue logger_value_ptr_int(const int *);         /* lazy */
LoggerValue logger_value_ptr_i64(const long long *);
LoggerValue logger_value_ptr_uint(const unsigned int *);
LoggerValue logger_value_ptr_f64(const double *);
LoggerValue logger_value_fn(LoggerRenderFn fn, void *user);  /* callback at log time */
```

A `LoggerRenderFn` is `void (*)(void *user, char *buf, size_t cap)`. Write at most `cap` bytes, NUL terminated.

#### Tasks

| Function | Description |
|----------|-------------|
| `LoggerTask *logger_begin_main(lg, format_name, message)` | Start a root task. |
| `void logger_task_log(task, message)` | Add a line. |
| `void logger_task_logf(task, fmt, ...)` | printf-style variant. |
| `LoggerTask *logger_task_begin(parent, message)` | Start a sub-task. Returns `NULL` if the parent has ended. |
| `logger_task_add_context(task, name, value, colour)` | Attach a context. Inherited by later sub-tasks. |
| `logger_task_end(task)` | Macro. End the task. |

Every task function accepts `NULL` and does nothing, so a failed `logger_task_begin` needs no check.

#### Colour constants

`LOGGER_COLOUR_RESET`, `BLACK`, `RED`, `GREEN`, `YELLOW`, `BLUE`, `MAGENTA`, `CYAN`, `WHITE`, `GREY`, all string literals.

### Ownership rules

- Every string you pass in is copied. You keep ownership of your own.
- The logger owns every `LoggerTask`. After the root has ended the whole tree is freed, so **do not use any handle from that tree afterwards**, and do not end a task twice after its tree was freed.
- Tasks that are never ended are never emitted, and are freed by `logger_destroy`.
- Do not use a `LoggerScope` or task after `logger_destroy`.
- A lazy pointer must stay valid until the context is removed.

### Notes

- **Locks:** two locks, `task_lock` (state, held while a line is built) and `output_lock` (the sink, held while the line is written). On Windows these are `CRITICAL_SECTION`s, on POSIX `pthread_mutex_t`.
- **Callbacks must not call the logger.** On POSIX the mutex is not recursive, so doing so deadlocks.
- **`%Z`:** from `strftime`. Short on glibc and macOS, possibly a long name on Windows.
- **Out of memory:** allocation failure prints a message and aborts.

---

## Java Implementation

**Minimum:** Java 21 | **Files:** `Logger.java` + `Colour.java` | **Package:** `include`

### Setup

Add both files to your project (the package is `include`). No dependencies.

```java
import include.Colour;
import include.Logger;

public class Demo {
    public static void main(String[] args) {
        Logger logger = new Logger();

        String fmt = "%C[%N]%c%S %G[%D %T %Z]%c %con -> %M";
        logger.addFormat("INFO",  fmt, Colour.CYAN);
        logger.addFormat("ERROR", fmt, Colour.RED);

        logger.log("INFO", "Starting up");

        logger.addGlobalContext("app", "demo", Colour.CYAN);
        logger.addContext("ERROR", "code", 503, Colour.RED);
        logger.log("ERROR", "Upstream failed");

        java.util.concurrent.atomic.AtomicInteger depth = new java.util.concurrent.atomic.AtomicInteger();
        try (Logger.Scope scope = logger.beginContext("ERROR", "queue", depth::get)) {   // lazy
            depth.set(17);
            logger.log("ERROR", "Queue is filling");                                      // [queue: 17]
        }                                                                                 // removed here

        try (Logger.Task task = logger.beginMain("INFO", "Deploying")) {
            task.addContext("user", "david");
            task.log("Fetching manifest");
            Logger.Task build = task.begin("Build");
            build.log("Compiling");
            build.end();
        }                                                                                 // emits the tree
    }
}
```

### Compile and Run

```sh
# From the java/ directory. The files are listed explicitly, so the folder
# layout does not need to mirror the package.
javac -d out src/Colour.java src/Logger.java main.java
java -cp out main
```

If your IDE or build tool expects the folder to match the package, put both files in `src/include/`.

### API Reference

#### Logger

| Method | Description |
|--------|-------------|
| `void addFormat(String name, String formatString)` | Register with the default (white) colour. |
| `void addFormat(String name, String formatString, CharSequence levelColour)` | Register or replace a level. A null colour means white. |
| `void log(String formatName, String message)` | Emit a line. A null message is treated as empty. |
| `void setEnable(String name, boolean enabled)` | Enable or disable a level. |
| `void changeDateFormat(String type)` | `"au"` (default) or `"us"`. Anything else, including null, is ignored. |
| `void setOutputStream(PrintWriter stream)` | Redirect to a writer you own. Throws `IllegalArgumentException` if null. |
| `boolean setFile(String path, boolean append)` | Log to a file (UTF-8). Returns false and keeps the old output on failure. |
| `void setConsole()` | Back to `System.out`, closing any file. |
| `void setColourEnabled(boolean enabled)` | Toggle all ANSI output. |
| `void flush()` | Flush the sink. Output is already flushed per line. |

#### Contexts

Each of these has four overloads: `(..., Object value)`, `(..., Object value, CharSequence colour)`, and the same two with `Supplier<?>` for lazy values.

| Method | Description |
|--------|-------------|
| `addContext(formatName, name, value[, colour])` | Persistent. Replaces an existing name. |
| `addContextOnce(formatName, name, value[, colour])` | One-shot for that level. |
| `Scope beginContext(formatName, name, value[, colour])` | Scoped. Use try-with-resources. |
| `removeContext(formatName, name)` | Remove a persistent context. |
| `addGlobalContext(name, value[, colour])` | Global persistent. |
| `addGlobalContextOnce(name, value[, colour])` | Global one-shot. |
| `removeGlobalContext(name)` | Remove a global persistent context. |

`Logger.Scope` is `AutoCloseable`. `close()` and `pop()` are idempotent and `close()` throws no checked exception.

Passing a lambda or method reference selects the lazy `Supplier` overload automatically. A `Supplier` stored in an `Object` variable is also treated as lazy.

#### Tasks

| Method | Description |
|--------|-------------|
| `Logger.Task beginMain(String formatName, String message)` | Start a root task. |
| `Task.log(String message)` | Add a line. |
| `Task Task.begin(String message)` | Start a sub-task. Returns an inert task if this one has ended. |
| `Task.addContext(name, value[, colour])` | Attach a context (same four overloads). Inherited by later sub-tasks. |
| `Task.end()` | End the task. |
| `Task.close()` | Same as `end()`, so a task works in try-with-resources. |

#### Colour constants

`Colour.RESET`, `BLACK`, `RED`, `GREEN`, `YELLOW`, `BLUE`, `MAGENTA`, `CYAN`, `WHITE`, `GREY`, all `public static final String` (`"\033[...m"`).

### Notes

- **Source location:** uses `StackWalker`, filtered to the first frame outside `Logger` and its nested classes. It is lazy, and only runs when the level's format contains `%F`, `%L` or `%f`. It costs a stack walk per line for those formats, so leave them out of hot levels.
- **Time:** `java.time` throughout, with no OS branching. `%Z` uses the pattern `z` with `Locale.ROOT`, so it gives the JVM zone's abbreviation (`AEDT`, `UTC`) on every OS.
- **Console encoding:** the default console writer uses `System.out.charset()`. Task trees use box-drawing characters, so on Windows run with `-Dstdout.encoding=UTF-8` (Java 19+) or use a terminal with a UTF-8 code page.
- **Suppliers must not call the logger.** They run under the logger's lock. Java monitors are re-entrant, so it will not deadlock, but it can corrupt the line being built.
- **Garbage collected:** there is no handle lifetime to manage. Ending a task twice, or using one after the tree was emitted, is harmless.
- **Locks:** `stateLock` and `outputLock`, same split as the other ports. The default sink is created when the `Logger` is constructed or `setConsole` is called, so a later `System.setOut` is not picked up until `setConsole`.

---

## C# Implementation

The C# port (`Logger.cs` + `Colour.cs`, namespace `include`) is not part of the 3.0 source tree. It stays on the previous API: `AddFormat`, `Log`, `ChangeDateFormat` and `SetOutputStream`, with no contexts, tasks, `%con`, file output or enable toggles. Its behaviour notes from earlier releases still apply: `AddFormat` is not locked, so register all levels before starting threads.

---

## Cross-Port Comparison

| Aspect | C++ | C | Java |
|---|---|---|---|
| **Files** | `Logger.hpp` + `Logger.cpp` | `Logger.h` + `Logger.c` | `Logger.java` + `Colour.java` |
| **Standard** | C++20 | C11 | Java 21 |
| **Locks** | `task_mutex` + `output_mutex` | `task_lock` + `output_lock` | `stateLock` + `outputLock` |
| **Register while logging** | Yes | Yes | Yes |
| **Source-location mechanism** | `std::source_location` default argument | `__FILE__`/`__LINE__`/`__func__` via macros | `StackWalker`, lazy, only when the format needs it |
| **Source-location cost** | Free | Free | A stack walk per line |
| **File printed for `%F`** | Path as compiled | Path as compiled | File name only |
| **Plain context values** | Copied now | Copied now | Rendered now with `String.valueOf` |
| **Lazy context values** | Pointer to a streamable type | Typed pointer or callback | `Supplier` |
| **Scoped context** | `context` (RAII) | `LoggerScope` + `logger_scope_end` | `Logger.Scope` (try-with-resources) |
| **Task end** | `end()` or destructor | `logger_task_end` | `end()` or `close()` |
| **Never-ended task** | Emitted by its destructor | Never emitted, freed by `logger_destroy` | Ended by try-with-resources, otherwise never emitted |
| **Handle lifetime** | RAII, must not outlive the `Logger` | Manual, tree freed when the root ends | Garbage collected |
| **`%Z`** | `std::put_time`, long name on Windows | `strftime`, long name on Windows | `DateTimeFormatter`, same everywhere |
| **Callbacks under lock** | Must not call the logger | Must not call the logger (deadlocks on POSIX) | Must not call the logger |

Output is byte-identical across the three ports for the same calls, apart from the `%F` difference above.

---

## Building the Examples

Each port has an example (`main.cpp`, `main.c`, `main.java`) that prints the same scenario: the three preset styles, then global contexts, per-level contexts, and tasks.

```sh
# C++
g++ -std=c++20 -ICPP/include -o demo_cpp CPP/main.cpp CPP/src/Logger.cpp -pthread && ./demo_cpp

# C
gcc -std=c11 -Ic/include -o demo_c c/main.c c/src/Logger.c -lpthread && ./demo_c

# Java
javac -d out java/src/Colour.java java/src/Logger.java java/main.java && java -cp out main
```

---

## License

This library is distributed under the [GNU Lesser General Public License v2.1](LICENSE).

What LGPL v2.1 means in practice:

- You may use Light-Weight-Logger in a closed-source application without being required to open-source that application
- If you distribute a modified version of Light-Weight-Logger itself, those modifications must be released under LGPL v2.1
- You must provide a way for end users to re-link your application against a modified version of the library
- A copy of the licence text must accompany any distribution of the library

Copyright (C) 2026 David S

This library is free software: you can redistribute it and/or modify
it under the terms of the GNU Lesser General Public License as published by
the Free Software Foundation, either version 2.1 of the License, or
(at your option) any later version.

This library is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
GNU Lesser General Public License for more details.

You should have received a copy of the GNU Lesser General Public License
along with this library. If not, see https://www.gnu.org/licenses/old-licenses/lgpl-2.1.html#SEC1.