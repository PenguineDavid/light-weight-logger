/*
 * Copyright (C) 2026 David S
 *
 * This library is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 2.1 of the License, or
 * (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this library.  If not, see <https://www.gnu.org/licenses/old-licenses/lgpl-2.1.html#SEC1>.
 */

#ifndef LOGGER_H
#define LOGGER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Architecture notes (how the C++ design maps to C)
 *
 *   class Logger              -> opaque `Logger *`, created/destroyed explicitly
 *   member functions          -> logger_* free functions taking the handle first
 *   class loggertask          -> opaque `LoggerTask *` (tree node), logger_task_*
 *   class context (RAII)      -> `LoggerScope` value, ended with logger_scope_end
 *   std::source_location      -> __FILE__ / __LINE__ / __func__ captured by macros
 *   template<T> add_context   -> LoggerValue descriptor, built by C11 _Generic
 *   std::function renderer    -> LoggerRenderFn callback + user pointer
 *   std::string messages      -> printf-style logger_logf / logger_task_logf
 *
 * Ownership rules:
 *   - Every string you pass in is copied. You keep ownership of your own.
 *   - A LoggerTask handle is owned by the logger. After logger_task_end() the
 *     handle must not be used again (the tree may already be freed).
 *   - Tasks that are never ended are never emitted, but are freed by
 *     logger_destroy().
 *   - Passing NULL as a task is allowed and does nothing, so a failed
 *     logger_task_begin() can be used without checking.
 */

/* ------------------------------------------------------------------------
 * Colours (ANSI escape sequences, usable as `const char *` colour arguments)
 * ---------------------------------------------------------------------- */
#define LOGGER_COLOUR_RESET   "\033[0m"
#define LOGGER_COLOUR_BLACK   "\033[30m"
#define LOGGER_COLOUR_RED     "\033[31m"
#define LOGGER_COLOUR_GREEN   "\033[32m"
#define LOGGER_COLOUR_YELLOW  "\033[33m"
#define LOGGER_COLOUR_BLUE    "\033[34m"
#define LOGGER_COLOUR_MAGENTA "\033[35m"
#define LOGGER_COLOUR_CYAN    "\033[36m"
#define LOGGER_COLOUR_WHITE   "\033[37m"
#define LOGGER_COLOUR_GREY    "\033[90m"

#if defined(__GNUC__) || defined(__clang__)
#define LOGGER_PRINTF(fmt_index, first_arg) __attribute__((format(printf, fmt_index, first_arg)))
#else
#define LOGGER_PRINTF(fmt_index, first_arg)
#endif

/* ------------------------------------------------------------------------
 * Types
 * ---------------------------------------------------------------------- */
typedef struct Logger Logger;
typedef struct LoggerTask LoggerTask;

/* Returned by logger_begin_context(). End it with logger_scope_end(). */
typedef struct LoggerScope
{
    Logger *logger;
    char *format_name;
    size_t id;
} LoggerScope;

/* Writes the rendered value into buf (at most cap bytes, NUL terminated). */
typedef void (*LoggerRenderFn)(void *user, char *buf, size_t cap);

typedef enum LoggerValueKind
{
    LOGGER_VALUE_I64,
    LOGGER_VALUE_U64,
    LOGGER_VALUE_F64,
    LOGGER_VALUE_STR,      /* copied when stored                              */
    LOGGER_VALUE_PTR_INT,  /* pointers are read at log time (lazy)            */
    LOGGER_VALUE_PTR_I64,
    LOGGER_VALUE_PTR_UINT,
    LOGGER_VALUE_PTR_F64,
    LOGGER_VALUE_FN        /* callback invoked at log time                    */
} LoggerValueKind;

/* A short-lived descriptor of a context value. Build it with the constructors
 * below, or let the LOGGER_VALUE() macro pick one from the argument's type. */
typedef struct LoggerValue
{
    LoggerValueKind kind;
    union
    {
        long long i64;
        unsigned long long u64;
        double f64;
        const char *str;
        const int *pint;
        const long long *pi64;
        const unsigned int *puint;
        const double *pf64;
        struct
        {
            LoggerRenderFn fn;
            void *user;
        } fn;
    } as;
} LoggerValue;

LoggerValue logger_value_i64(long long v);
LoggerValue logger_value_u64(unsigned long long v);
LoggerValue logger_value_f64(double v);
LoggerValue logger_value_str(const char *v);
LoggerValue logger_value_ptr_int(const int *p);
LoggerValue logger_value_ptr_i64(const long long *p);
LoggerValue logger_value_ptr_uint(const unsigned int *p);
LoggerValue logger_value_ptr_f64(const double *p);
LoggerValue logger_value_fn(LoggerRenderFn fn, void *user);

/* ------------------------------------------------------------------------
 * Lifetime
 * ---------------------------------------------------------------------- */
Logger *logger_create(void);
void logger_destroy(Logger *lg);

/* ------------------------------------------------------------------------
 * Configuration
 *
 * Format specifiers: %C level colour, %G grey, %c reset, %S padding,
 * %T time, %D date, %Z timezone, %ms milliseconds, %t thread id,
 * %N level name, %M message, %% percent, %F file, %L line, %f function,
 * %con contexts.
 * ---------------------------------------------------------------------- */

/* level_colour may be NULL (defaults to white). Re-registering a name
 * replaces its format. */
void logger_add_format(Logger *lg, const char *name, const char *format_string, const char *level_colour);

void logger_set_enable(Logger *lg, const char *name, bool enabled);

/* Output goes to stdout by default. The logger never closes a stream you
 * pass to logger_set_output_stream. */
void logger_set_output_stream(Logger *lg, FILE *stream);

/* Opens path and logs to it. Returns false (output unchanged) on failure. */
bool logger_set_file(Logger *lg, const char *path, bool append);

/* Closes any file opened by logger_set_file and returns to stdout. */
void logger_set_console(Logger *lg);

void logger_set_colour_enabled(Logger *lg, bool enabled);

/* "au" (DD/MM/YYYY) or "us" (MM/DD/YYYY). Anything else is ignored. */
void logger_change_date_format(Logger *lg, const char *type);

void logger_flush(Logger *lg);

/* ------------------------------------------------------------------------
 * Logging
 * ---------------------------------------------------------------------- */
void logger_log_at(Logger *lg, const char *format_name, const char *message,
                   const char *file, int line, const char *func);

void logger_logf_at(Logger *lg, const char *format_name,
                    const char *file, int line, const char *func,
                    const char *fmt, ...) LOGGER_PRINTF(6, 7);

#define logger_log(lg, format_name, message) \
    logger_log_at((lg), (format_name), (message), __FILE__, __LINE__, __func__)

#define logger_logf(lg, format_name, ...) \
    logger_logf_at((lg), (format_name), __FILE__, __LINE__, __func__, __VA_ARGS__)

/* ------------------------------------------------------------------------
 * Contexts
 *
 * The *_v functions take an explicit LoggerValue. In C11 (not C++) the
 * macros further down build the LoggerValue from the argument's type.
 * colour may be NULL for no colour override.
 * ---------------------------------------------------------------------- */

/* Bound to one level */
void logger_add_context_v(Logger *lg, const char *format_name, const char *name,
                          LoggerValue value, const char *colour);
void logger_add_context_once_v(Logger *lg, const char *format_name, const char *name,
                               LoggerValue value, const char *colour);
LoggerScope logger_begin_context_v(Logger *lg, const char *format_name, const char *name,
                                   LoggerValue value, const char *colour);
void logger_remove_context(Logger *lg, const char *format_name, const char *name);

/* Idempotent. Safe on a zeroed or already ended scope. */
void logger_scope_end(LoggerScope *scope);

/* Global: applies to every level. A level-specific context of the same name
 * overrides the global one for that level. */
void logger_add_global_context_v(Logger *lg, const char *name, LoggerValue value, const char *colour);
void logger_add_global_context_once_v(Logger *lg, const char *name, LoggerValue value, const char *colour);
void logger_remove_global_context(Logger *lg, const char *name);

/* ------------------------------------------------------------------------
 * Tasks
 * ---------------------------------------------------------------------- */
LoggerTask *logger_begin_main(Logger *lg, const char *format_name, const char *message);
void logger_task_log(LoggerTask *task, const char *message);
void logger_task_logf(LoggerTask *task, const char *fmt, ...) LOGGER_PRINTF(2, 3);
LoggerTask *logger_task_begin(LoggerTask *parent, const char *message);
void logger_task_add_context_v(LoggerTask *task, const char *name, LoggerValue value, const char *colour);

/* Ends the task. When the root and all of its children have ended, the whole
 * tree is emitted as a single log call. The handle is invalid afterwards. */
void logger_task_end_at(LoggerTask *task, const char *file, int line, const char *func);

#define logger_task_end(task) \
    logger_task_end_at((task), __FILE__, __LINE__, __func__)

/* ------------------------------------------------------------------------
 * Type-dispatching macros (C11 _Generic)
 *
 * LOGGER_VALUE(x) accepts: integer types, float/double, char * / const char *
 * (copied), and int * / long long * / unsigned * / double * (read lazily at
 * log time). For anything else, use the *_v functions with logger_value_fn().
 * ---------------------------------------------------------------------- */
#if !defined(__cplusplus) && defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L

#define LOGGER_VALUE(x) _Generic((x),                          \
    _Bool: logger_value_i64,                                   \
    signed char: logger_value_i64,                             \
    short: logger_value_i64,                                   \
    int: logger_value_i64,                                     \
    long: logger_value_i64,                                    \
    long long: logger_value_i64,                               \
    unsigned char: logger_value_u64,                           \
    unsigned short: logger_value_u64,                          \
    unsigned int: logger_value_u64,                            \
    unsigned long: logger_value_u64,                           \
    unsigned long long: logger_value_u64,                      \
    float: logger_value_f64,                                   \
    double: logger_value_f64,                                  \
    char *: logger_value_str,                                  \
    const char *: logger_value_str,                            \
    int *: logger_value_ptr_int,                               \
    const int *: logger_value_ptr_int,                         \
    long long *: logger_value_ptr_i64,                         \
    const long long *: logger_value_ptr_i64,                   \
    unsigned int *: logger_value_ptr_uint,                     \
    const unsigned int *: logger_value_ptr_uint,               \
    double *: logger_value_ptr_f64,                            \
    const double *: logger_value_ptr_f64)(x)

#define logger_add_context(lg, format_name, name, value, colour) \
    logger_add_context_v((lg), (format_name), (name), LOGGER_VALUE(value), (colour))

#define logger_add_context_once(lg, format_name, name, value, colour) \
    logger_add_context_once_v((lg), (format_name), (name), LOGGER_VALUE(value), (colour))

#define logger_begin_context(lg, format_name, name, value, colour) \
    logger_begin_context_v((lg), (format_name), (name), LOGGER_VALUE(value), (colour))

#define logger_add_global_context(lg, name, value, colour) \
    logger_add_global_context_v((lg), (name), LOGGER_VALUE(value), (colour))

#define logger_add_global_context_once(lg, name, value, colour) \
    logger_add_global_context_once_v((lg), (name), LOGGER_VALUE(value), (colour))

#define logger_task_add_context(task, name, value, colour) \
    logger_task_add_context_v((task), (name), LOGGER_VALUE(value), (colour))

#endif /* C11 */

#ifdef __cplusplus
}
#endif

#endif /* LOGGER_H */