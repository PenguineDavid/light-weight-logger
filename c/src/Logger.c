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

#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#if defined(_MSC_VER) && !defined(_CRT_SECURE_NO_WARNINGS)
#define _CRT_SECURE_NO_WARNINGS
#endif

#include "Logger.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ========================================================================
 * Platform layer: mutex, thread id, clock
 * ====================================================================== */
#if defined(_WIN32)

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

typedef CRITICAL_SECTION LgMutex;

static void lg_mutex_init(LgMutex *m)    { InitializeCriticalSection(m); }
static void lg_mutex_destroy(LgMutex *m) { DeleteCriticalSection(m); }
static void lg_mutex_lock(LgMutex *m)    { EnterCriticalSection(m); }
static void lg_mutex_unlock(LgMutex *m)  { LeaveCriticalSection(m); }

static unsigned long lg_thread_id(void)  { return (unsigned long)GetCurrentThreadId(); }

static void lg_localtime(const time_t *t, struct tm *out) { localtime_s(out, t); }

static void lg_now(time_t *secs, int *ms)
{
    struct timespec ts;
    timespec_get(&ts, TIME_UTC);
    *secs = ts.tv_sec;
    *ms = (int)(ts.tv_nsec / 1000000);
}

#else

#include <pthread.h>

typedef pthread_mutex_t LgMutex;

static void lg_mutex_init(LgMutex *m)    { pthread_mutex_init(m, NULL); }
static void lg_mutex_destroy(LgMutex *m) { pthread_mutex_destroy(m); }
static void lg_mutex_lock(LgMutex *m)    { pthread_mutex_lock(m); }
static void lg_mutex_unlock(LgMutex *m)  { pthread_mutex_unlock(m); }

static unsigned long lg_thread_id(void)  { return (unsigned long)(uintptr_t)pthread_self(); }

static void lg_localtime(const time_t *t, struct tm *out) { localtime_r(t, out); }

static void lg_now(time_t *secs, int *ms)
{
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    *secs = ts.tv_sec;
    *ms = (int)(ts.tv_nsec / 1000000);
}

#endif

/* ========================================================================
 * Small utilities: allocation, growable arrays, string builder
 * ====================================================================== */
static void *lg_realloc(void *p, size_t n)
{
    void *r = realloc(p, n);

    if (r == NULL && n != 0)
    {
        fputs("Logger: out of memory\n", stderr);
        abort();
    }

    return r;
}

static char *lg_strndup(const char *s, size_t n)
{
    char *r = (char *)lg_realloc(NULL, n + 1);

    if (n > 0)
    {
        memcpy(r, s, n);
    }

    r[n] = '\0';
    return r;
}

/* NULL is treated as the empty string. */
static char *lg_strdup(const char *s)
{
    return lg_strndup(s ? s : "", s ? strlen(s) : 0);
}

/* Makes room for one more element in a (ptr, count, cap) array. */
#define LG_ENSURE(arr, count, cap)                                              \
    do                                                                          \
    {                                                                           \
        if ((count) >= (cap))                                                   \
        {                                                                       \
            (cap) = (cap) ? (cap) * 2 : 4;                                      \
            (arr) = lg_realloc((arr), (cap) * sizeof(*(arr)));                  \
        }                                                                       \
    } while (0)

typedef struct StrBuf
{
    char *data;
    size_t len;
    size_t cap;
} StrBuf;

static void sb_init(StrBuf *sb)
{
    sb->data = NULL;
    sb->len = 0;
    sb->cap = 0;
}

static void sb_free(StrBuf *sb)
{
    free(sb->data);
    sb_init(sb);
}

static const char *sb_cstr(const StrBuf *sb)
{
    return sb->data ? sb->data : "";
}

static void sb_reserve(StrBuf *sb, size_t extra)
{
    size_t need = sb->len + extra + 1;

    if (need <= sb->cap)
    {
        return;
    }

    size_t cap = sb->cap ? sb->cap : 64;

    while (cap < need)
    {
        cap *= 2;
    }

    sb->data = (char *)lg_realloc(sb->data, cap);
    sb->cap = cap;
}

static void sb_append_n(StrBuf *sb, const char *s, size_t n)
{
    if (n == 0)
    {
        return;
    }

    sb_reserve(sb, n);
    memcpy(sb->data + sb->len, s, n);
    sb->len += n;
    sb->data[sb->len] = '\0';
}

static void sb_append(StrBuf *sb, const char *s)
{
    if (s != NULL)
    {
        sb_append_n(sb, s, strlen(s));
    }
}

static void sb_putc(StrBuf *sb, char c)
{
    sb_append_n(sb, &c, 1);
}

static void sb_vappendf(StrBuf *sb, const char *fmt, va_list ap)
{
    char stack[256];
    va_list copy;

    va_copy(copy, ap);
    int n = vsnprintf(stack, sizeof stack, fmt, copy);
    va_end(copy);

    if (n < 0)
    {
        return;
    }

    if ((size_t)n < sizeof stack)
    {
        sb_append_n(sb, stack, (size_t)n);
        return;
    }

    sb_reserve(sb, (size_t)n);
    vsnprintf(sb->data + sb->len, (size_t)n + 1, fmt, ap);
    sb->len += (size_t)n;
}

static void sb_appendf(StrBuf *sb, const char *fmt, ...) LOGGER_PRINTF(2, 3);

static void sb_appendf(StrBuf *sb, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    sb_vappendf(sb, fmt, ap);
    va_end(ap);
}

/* ========================================================================
 * LoggerValue constructors and rendering
 * ====================================================================== */
LoggerValue logger_value_i64(long long v)
{
    LoggerValue r = {LOGGER_VALUE_I64, {0}};
    r.as.i64 = v;
    return r;
}

LoggerValue logger_value_u64(unsigned long long v)
{
    LoggerValue r = {LOGGER_VALUE_U64, {0}};
    r.as.u64 = v;
    return r;
}

LoggerValue logger_value_f64(double v)
{
    LoggerValue r = {LOGGER_VALUE_F64, {0}};
    r.as.f64 = v;
    return r;
}

LoggerValue logger_value_str(const char *v)
{
    LoggerValue r = {LOGGER_VALUE_STR, {0}};
    r.as.str = v;
    return r;
}

LoggerValue logger_value_ptr_int(const int *p)
{
    LoggerValue r = {LOGGER_VALUE_PTR_INT, {0}};
    r.as.pint = p;
    return r;
}

LoggerValue logger_value_ptr_i64(const long long *p)
{
    LoggerValue r = {LOGGER_VALUE_PTR_I64, {0}};
    r.as.pi64 = p;
    return r;
}

LoggerValue logger_value_ptr_uint(const unsigned int *p)
{
    LoggerValue r = {LOGGER_VALUE_PTR_UINT, {0}};
    r.as.puint = p;
    return r;
}

LoggerValue logger_value_ptr_f64(const double *p)
{
    LoggerValue r = {LOGGER_VALUE_PTR_F64, {0}};
    r.as.pf64 = p;
    return r;
}

LoggerValue logger_value_fn(LoggerRenderFn fn, void *user)
{
    LoggerValue r = {LOGGER_VALUE_FN, {0}};
    r.as.fn.fn = fn;
    r.as.fn.user = user;
    return r;
}

/* Strings are the only kind that needs an owned copy. */
static LoggerValue value_own(LoggerValue v)
{
    if (v.kind == LOGGER_VALUE_STR)
    {
        v.as.str = lg_strdup(v.as.str);
    }

    return v;
}

static void value_release(LoggerValue *v)
{
    if (v->kind == LOGGER_VALUE_STR)
    {
        free((char *)v->as.str);
        v->as.str = NULL;
    }
}

static void value_render(const LoggerValue *v, StrBuf *out)
{
    switch (v->kind)
    {
        case LOGGER_VALUE_I64:
            sb_appendf(out, "%lld", v->as.i64);
            break;

        case LOGGER_VALUE_U64:
            sb_appendf(out, "%llu", v->as.u64);
            break;

        case LOGGER_VALUE_F64:
            sb_appendf(out, "%g", v->as.f64);
            break;

        case LOGGER_VALUE_STR:
            sb_append(out, v->as.str);
            break;

        case LOGGER_VALUE_PTR_INT:
            if (v->as.pint == NULL) { sb_append(out, "null"); }
            else { sb_appendf(out, "%d", *v->as.pint); }
            break;

        case LOGGER_VALUE_PTR_I64:
            if (v->as.pi64 == NULL) { sb_append(out, "null"); }
            else { sb_appendf(out, "%lld", *v->as.pi64); }
            break;

        case LOGGER_VALUE_PTR_UINT:
            if (v->as.puint == NULL) { sb_append(out, "null"); }
            else { sb_appendf(out, "%u", *v->as.puint); }
            break;

        case LOGGER_VALUE_PTR_F64:
            if (v->as.pf64 == NULL) { sb_append(out, "null"); }
            else { sb_appendf(out, "%g", *v->as.pf64); }
            break;

        case LOGGER_VALUE_FN:
        {
            char buf[256];
            buf[0] = '\0';

            if (v->as.fn.fn != NULL)
            {
                v->as.fn.fn(v->as.fn.user, buf, sizeof buf);
            }

            buf[sizeof buf - 1] = '\0';
            sb_append(out, buf);
            break;
        }
    }
}

/* ========================================================================
 * Context lists
 * ====================================================================== */
typedef struct ContextEntry
{
    char *name;
    LoggerValue value; /* a STR value owns its string */
    char *colour;      /* NULL = no colour override   */
    size_t id;         /* unique id for scoped removal */
} ContextEntry;

typedef struct ContextList
{
    ContextEntry *items;
    size_t count;
    size_t cap;
} ContextList;

static void entry_free(ContextEntry *e)
{
    free(e->name);
    free(e->colour);
    value_release(&e->value);
}

static ContextEntry *list_find(ContextList *l, const char *name)
{
    for (size_t i = 0; i < l->count; ++i)
    {
        if (strcmp(l->items[i].name, name) == 0)
        {
            return &l->items[i];
        }
    }

    return NULL;
}

static bool list_has(const ContextList *l, const char *name)
{
    for (size_t i = 0; i < l->count; ++i)
    {
        if (strcmp(l->items[i].name, name) == 0)
        {
            return true;
        }
    }

    return false;
}

static char *colour_copy(const char *colour)
{
    return (colour != NULL && colour[0] != '\0') ? lg_strdup(colour) : NULL;
}

/* Always appends, even if the name already exists. */
static void list_push(ContextList *l, const char *name, LoggerValue v, const char *colour, size_t id)
{
    LG_ENSURE(l->items, l->count, l->cap);

    ContextEntry *e = &l->items[l->count++];
    e->name = lg_strdup(name);
    e->value = value_own(v);
    e->colour = colour_copy(colour);
    e->id = id;
}

/* Replaces the value of an existing name, otherwise appends. */
static void list_upsert(ContextList *l, const char *name, LoggerValue v, const char *colour, size_t id)
{
    ContextEntry *e = list_find(l, name);

    if (e == NULL)
    {
        list_push(l, name, v, colour, id);
        return;
    }

    value_release(&e->value);
    e->value = value_own(v);
    free(e->colour);
    e->colour = colour_copy(colour);
    e->id = id;
}

static void list_remove_where(ContextList *l, const char *name, size_t id, bool by_id)
{
    size_t out = 0;

    for (size_t i = 0; i < l->count; ++i)
    {
        bool match = by_id ? (l->items[i].id == id) : (strcmp(l->items[i].name, name) == 0);

        if (match)
        {
            entry_free(&l->items[i]);
        }
        else
        {
            l->items[out++] = l->items[i];
        }
    }

    l->count = out;
}

static void list_clear(ContextList *l)
{
    for (size_t i = 0; i < l->count; ++i)
    {
        entry_free(&l->items[i]);
    }

    l->count = 0;
}

static void list_free(ContextList *l)
{
    list_clear(l);
    free(l->items);
    l->items = NULL;
    l->cap = 0;
}

static void list_copy(ContextList *dst, const ContextList *src)
{
    for (size_t i = 0; i < src->count; ++i)
    {
        const ContextEntry *e = &src->items[i];
        list_push(dst, e->name, e->value, e->colour, e->id);
    }
}

/* ========================================================================
 * Format tokens
 * ====================================================================== */
typedef enum TokenType
{
    TOK_LITERAL,
    TOK_COLOUR,
    TOK_GREY,
    TOK_RESET,
    TOK_PADDING,
    TOK_TIME,
    TOK_DATE,
    TOK_TIMEZONE,
    TOK_MILLISECONDS,
    TOK_THREAD_ID,
    TOK_LEVEL_NAME,
    TOK_MESSAGE,
    TOK_PERCENT,
    TOK_SOURCE_FILE,
    TOK_SOURCE_LINE,
    TOK_SOURCE_FUNCTION,
    TOK_CONTEXTS
} TokenType;

typedef struct Token
{
    TokenType type;
    char *text;  /* literal text, NULL for every other token */
    bool lead;   /* TOK_CONTEXTS: emit a leading space       */
    bool trail;  /* TOK_CONTEXTS: emit a trailing space      */
} Token;

typedef struct TokenList
{
    Token *items;
    size_t count;
    size_t cap;
} TokenList;

static void toklist_push(TokenList *l, TokenType type, const char *text)
{
    LG_ENSURE(l->items, l->count, l->cap);

    Token *t = &l->items[l->count++];
    t->type = type;
    t->text = text ? lg_strdup(text) : NULL;
    t->lead = false;
    t->trail = false;
}

static void tokens_free(Token *items, size_t count)
{
    for (size_t i = 0; i < count; ++i)
    {
        free(items[i].text);
    }

    free(items);
}

static void flush_literal(TokenList *list, StrBuf *lit)
{
    if (lit->len > 0)
    {
        toklist_push(list, TOK_LITERAL, sb_cstr(lit));
        lit->len = 0;
        lit->data[0] = '\0';
    }
}

/* Walks the format string and builds the token list (same grammar as the
 * C++ version, including the %con space stealing post-pass). */
static TokenList compile_format(const char *fs)
{
    TokenList list = {NULL, 0, 0};
    StrBuf lit;
    size_t len = strlen(fs);

    sb_init(&lit);

    for (size_t i = 0; i < len; ++i)
    {
        if (fs[i] == '%' && i + 1 < len)
        {
            flush_literal(&list, &lit);

            switch (fs[i + 1])
            {
                case 'C': toklist_push(&list, TOK_COLOUR, NULL);          i++; break;
                case 'G': toklist_push(&list, TOK_GREY, NULL);            i++; break;

                case 'c':
                    /* %con must be checked before plain %c */
                    if (i + 3 < len && fs[i + 2] == 'o' && fs[i + 3] == 'n')
                    {
                        toklist_push(&list, TOK_CONTEXTS, NULL);
                        i += 3;
                    }
                    else
                    {
                        toklist_push(&list, TOK_RESET, NULL);
                        i++;
                    }
                    break;

                case 'S': toklist_push(&list, TOK_PADDING, NULL);         i++; break;
                case 'T': toklist_push(&list, TOK_TIME, NULL);            i++; break;
                case 'D': toklist_push(&list, TOK_DATE, NULL);            i++; break;
                case 'Z': toklist_push(&list, TOK_TIMEZONE, NULL);        i++; break;
                case 't': toklist_push(&list, TOK_THREAD_ID, NULL);       i++; break;
                case 'N': toklist_push(&list, TOK_LEVEL_NAME, NULL);      i++; break;
                case 'M': toklist_push(&list, TOK_MESSAGE, NULL);         i++; break;
                case '%': toklist_push(&list, TOK_PERCENT, NULL);         i++; break;
                case 'F': toklist_push(&list, TOK_SOURCE_FILE, NULL);     i++; break;
                case 'L': toklist_push(&list, TOK_SOURCE_LINE, NULL);     i++; break;
                case 'f': toklist_push(&list, TOK_SOURCE_FUNCTION, NULL); i++; break;

                case 'm':
                    if (i + 2 < len && fs[i + 2] == 's')
                    {
                        toklist_push(&list, TOK_MILLISECONDS, NULL);
                        i += 2;
                    }
                    else
                    {
                        sb_putc(&lit, '%'); /* a lone %m is literal text */
                    }
                    break;

                default:
                    sb_putc(&lit, fs[i]); /* unknown specifier, keep raw */
                    break;
            }
        }
        else
        {
            sb_putc(&lit, fs[i]);
        }
    }

    flush_literal(&list, &lit);
    sb_free(&lit);

    /* %con steals one space from the literal on either side and re-emits it
     * only when at least one context is present. */
    for (size_t i = 0; i < list.count; ++i)
    {
        Token *t = &list.items[i];

        if (t->type != TOK_CONTEXTS)
        {
            continue;
        }

        if (i > 0 && list.items[i - 1].type == TOK_LITERAL)
        {
            Token *prev = &list.items[i - 1];
            size_t n = strlen(prev->text);

            if (n > 0 && prev->text[n - 1] == ' ')
            {
                prev->text[n - 1] = '\0';
                t->lead = true;
            }
        }

        if (i + 1 < list.count && list.items[i + 1].type == TOK_LITERAL)
        {
            Token *next = &list.items[i + 1];

            if (next->text[0] == ' ')
            {
                memmove(next->text, next->text + 1, strlen(next->text));
                t->trail = true;
            }
        }
    }

    return list;
}

/* ========================================================================
 * Logger and task structures
 * ====================================================================== */
typedef struct Format
{
    char *name;
    bool registered; /* false for slots created only by context calls */
    bool enabled;
    char *colour;
    Token *tokens;
    size_t ntokens;
    ContextList persistent;
    ContextList oneshot;
} Format;

typedef struct CtxSnapshot
{
    char *name;
    char *value;
    char *colour;
} CtxSnapshot;

typedef struct TaskEntry
{
    bool is_child;
    char *message;
    LoggerTask *child;
    CtxSnapshot *snaps;
    size_t nsnaps;
} TaskEntry;

struct LoggerTask
{
    Logger *logger;
    char *format_name;
    char *message;
    LoggerTask *parent;
    TaskEntry *entries;
    size_t nentries;
    size_t centries;
    size_t active_children;
    bool ended;
    bool rendered;
    ContextList contexts;
    LoggerTask *next_root; /* intrusive list of live roots owned by Logger */
};

struct Logger
{
    FILE *output;       /* current sink                                  */
    FILE *owned_file;   /* non-NULL while logger_set_file's file is open */
    LgMutex output_lock; /* guards writes to the sink                    */
    LgMutex task_lock;   /* guards everything else                       */

    bool colour_enabled;
    bool us_date;
    size_t max_name_length;

    Format *formats;
    size_t nformats;
    size_t cformats;

    ContextList global_persistent;
    ContextList global_oneshot;
    size_t next_context_id;

    LoggerTask *roots;
};

/* ========================================================================
 * Format lookup
 * ====================================================================== */
static Format *format_find(Logger *lg, const char *name)
{
    for (size_t i = 0; i < lg->nformats; ++i)
    {
        if (strcmp(lg->formats[i].name, name) == 0)
        {
            return &lg->formats[i];
        }
    }

    return NULL;
}

static Format *format_get(Logger *lg, const char *name)
{
    Format *f = format_find(lg, name);

    if (f != NULL)
    {
        return f;
    }

    LG_ENSURE(lg->formats, lg->nformats, lg->cformats);

    f = &lg->formats[lg->nformats++];
    memset(f, 0, sizeof *f);
    f->name = lg_strdup(name);
    f->enabled = true;
    return f;
}

static void format_free(Format *f)
{
    free(f->name);
    free(f->colour);
    tokens_free(f->tokens, f->ntokens);
    list_free(&f->persistent);
    list_free(&f->oneshot);
}

/* ========================================================================
 * Lifetime
 * ====================================================================== */
static void task_free_tree(LoggerTask *node);

Logger *logger_create(void)
{
    Logger *lg = (Logger *)lg_realloc(NULL, sizeof *lg);
    memset(lg, 0, sizeof *lg);

    lg->output = stdout;
    lg->colour_enabled = true;
    lg->next_context_id = 1;

    lg_mutex_init(&lg->output_lock);
    lg_mutex_init(&lg->task_lock);
    return lg;
}

void logger_destroy(Logger *lg)
{
    if (lg == NULL)
    {
        return;
    }

    /* Free tasks that were never ended. */
    LoggerTask *root = lg->roots;

    while (root != NULL)
    {
        LoggerTask *next = root->next_root;
        task_free_tree(root);
        root = next;
    }

    for (size_t i = 0; i < lg->nformats; ++i)
    {
        format_free(&lg->formats[i]);
    }

    free(lg->formats);
    list_free(&lg->global_persistent);
    list_free(&lg->global_oneshot);

    if (lg->owned_file != NULL)
    {
        fclose(lg->owned_file);
    }

    lg_mutex_destroy(&lg->output_lock);
    lg_mutex_destroy(&lg->task_lock);
    free(lg);
}

/* ========================================================================
 * Configuration
 * ====================================================================== */
void logger_add_format(Logger *lg, const char *name, const char *format_string, const char *level_colour)
{
    if (lg == NULL || name == NULL || format_string == NULL)
    {
        return;
    }

    TokenList compiled = compile_format(format_string);

    lg_mutex_lock(&lg->task_lock);

    Format *f = format_get(lg, name);

    tokens_free(f->tokens, f->ntokens);
    f->tokens = compiled.items;
    f->ntokens = compiled.count;

    free(f->colour);
    f->colour = lg_strdup(level_colour ? level_colour : LOGGER_COLOUR_WHITE);
    f->registered = true;

    size_t n = strlen(name);

    if (n > lg->max_name_length)
    {
        lg->max_name_length = n;
    }

    lg_mutex_unlock(&lg->task_lock);
}

void logger_set_enable(Logger *lg, const char *name, bool enabled)
{
    if (lg == NULL || name == NULL)
    {
        return;
    }

    lg_mutex_lock(&lg->task_lock);
    format_get(lg, name)->enabled = enabled;
    lg_mutex_unlock(&lg->task_lock);
}

void logger_set_output_stream(Logger *lg, FILE *stream)
{
    if (lg == NULL || stream == NULL)
    {
        return;
    }

    lg_mutex_lock(&lg->output_lock);

    if (lg->owned_file != NULL && lg->owned_file != stream)
    {
        fclose(lg->owned_file);
        lg->owned_file = NULL;
    }

    lg->output = stream;
    lg_mutex_unlock(&lg->output_lock);
}

bool logger_set_file(Logger *lg, const char *path, bool append)
{
    if (lg == NULL || path == NULL)
    {
        return false;
    }

    lg_mutex_lock(&lg->output_lock);

    FILE *file = fopen(path, append ? "a" : "w");

    if (file == NULL)
    {
        lg_mutex_unlock(&lg->output_lock);
        return false;
    }

    if (lg->owned_file != NULL)
    {
        fclose(lg->owned_file);
    }

    lg->owned_file = file;
    lg->output = file;

    lg_mutex_unlock(&lg->output_lock);
    return true;
}

void logger_set_console(Logger *lg)
{
    if (lg == NULL)
    {
        return;
    }

    lg_mutex_lock(&lg->output_lock);

    lg->output = stdout;

    if (lg->owned_file != NULL)
    {
        fclose(lg->owned_file);
        lg->owned_file = NULL;
    }

    lg_mutex_unlock(&lg->output_lock);
}

void logger_set_colour_enabled(Logger *lg, bool enabled)
{
    if (lg == NULL)
    {
        return;
    }

    lg_mutex_lock(&lg->task_lock);
    lg->colour_enabled = enabled;
    lg_mutex_unlock(&lg->task_lock);
}

void logger_change_date_format(Logger *lg, const char *type)
{
    if (lg == NULL || type == NULL)
    {
        return;
    }

    if (strcmp(type, "au") == 0 || strcmp(type, "us") == 0)
    {
        lg_mutex_lock(&lg->task_lock);
        lg->us_date = (strcmp(type, "us") == 0);
        lg_mutex_unlock(&lg->task_lock);
    }
}

void logger_flush(Logger *lg)
{
    if (lg == NULL)
    {
        return;
    }

    lg_mutex_lock(&lg->output_lock);
    fflush(lg->output);
    lg_mutex_unlock(&lg->output_lock);
}

/* ========================================================================
 * Contexts
 * ====================================================================== */
void logger_add_context_v(Logger *lg, const char *format_name, const char *name,
                          LoggerValue value, const char *colour)
{
    if (lg == NULL || format_name == NULL || name == NULL)
    {
        return;
    }

    lg_mutex_lock(&lg->task_lock);
    list_upsert(&format_get(lg, format_name)->persistent, name, value, colour, lg->next_context_id++);
    lg_mutex_unlock(&lg->task_lock);
}

void logger_add_context_once_v(Logger *lg, const char *format_name, const char *name,
                               LoggerValue value, const char *colour)
{
    if (lg == NULL || format_name == NULL || name == NULL)
    {
        return;
    }

    lg_mutex_lock(&lg->task_lock);
    list_upsert(&format_get(lg, format_name)->oneshot, name, value, colour, 0);
    lg_mutex_unlock(&lg->task_lock);
}

LoggerScope logger_begin_context_v(Logger *lg, const char *format_name, const char *name,
                                   LoggerValue value, const char *colour)
{
    LoggerScope scope = {NULL, NULL, 0};

    if (lg == NULL || format_name == NULL || name == NULL)
    {
        return scope;
    }

    lg_mutex_lock(&lg->task_lock);

    size_t id = lg->next_context_id++;
    list_push(&format_get(lg, format_name)->persistent, name, value, colour, id);

    lg_mutex_unlock(&lg->task_lock);

    scope.logger = lg;
    scope.format_name = lg_strdup(format_name);
    scope.id = id;
    return scope;
}

void logger_scope_end(LoggerScope *scope)
{
    if (scope == NULL || scope->logger == NULL)
    {
        return;
    }

    Logger *lg = scope->logger;

    lg_mutex_lock(&lg->task_lock);

    Format *f = format_find(lg, scope->format_name);

    if (f != NULL)
    {
        list_remove_where(&f->persistent, NULL, scope->id, true);
    }

    lg_mutex_unlock(&lg->task_lock);

    free(scope->format_name);
    scope->format_name = NULL;
    scope->logger = NULL;
    scope->id = 0;
}

void logger_remove_context(Logger *lg, const char *format_name, const char *name)
{
    if (lg == NULL || format_name == NULL || name == NULL)
    {
        return;
    }

    lg_mutex_lock(&lg->task_lock);

    Format *f = format_find(lg, format_name);

    if (f != NULL)
    {
        list_remove_where(&f->persistent, name, 0, false);
    }

    lg_mutex_unlock(&lg->task_lock);
}

void logger_add_global_context_v(Logger *lg, const char *name, LoggerValue value, const char *colour)
{
    if (lg == NULL || name == NULL)
    {
        return;
    }

    lg_mutex_lock(&lg->task_lock);
    list_upsert(&lg->global_persistent, name, value, colour, lg->next_context_id++);
    lg_mutex_unlock(&lg->task_lock);
}

void logger_add_global_context_once_v(Logger *lg, const char *name, LoggerValue value, const char *colour)
{
    if (lg == NULL || name == NULL)
    {
        return;
    }

    lg_mutex_lock(&lg->task_lock);
    list_upsert(&lg->global_oneshot, name, value, colour, 0);
    lg_mutex_unlock(&lg->task_lock);
}

void logger_remove_global_context(Logger *lg, const char *name)
{
    if (lg == NULL || name == NULL)
    {
        return;
    }

    lg_mutex_lock(&lg->task_lock);
    list_remove_where(&lg->global_persistent, name, 0, false);
    lg_mutex_unlock(&lg->task_lock);
}

/* ========================================================================
 * Logging
 * ====================================================================== */
typedef struct TimeSnap
{
    struct tm tm;
    int ms;
} TimeSnap;

static void time_snapshot(TimeSnap *snap)
{
    time_t secs;

    memset(snap, 0, sizeof *snap);
    lg_now(&secs, &snap->ms);
    lg_localtime(&secs, &snap->tm);
}

static void append_strftime(StrBuf *sb, const char *fmt, const struct tm *tm)
{
    char buf[128];
    size_t n = strftime(buf, sizeof buf, fmt, tm);
    sb_append_n(sb, buf, n);
}

/* True if the level has its own context with this name (so the global one
 * of the same name is skipped for that level). */
static bool format_has_context(const Format *f, const char *name)
{
    return list_has(&f->persistent, name) || list_has(&f->oneshot, name);
}

/* Pass 1 (dry_run) only counts. Pass 2 writes. `skip_if_in` is the level
 * whose contexts override entries of a global list, or NULL. */
static void emit_list(const Logger *lg, const ContextList *list, const Format *skip_if_in,
                      StrBuf *sb, size_t *emitted, bool dry_run)
{
    for (size_t i = 0; i < list->count; ++i)
    {
        const ContextEntry *e = &list->items[i];

        if (skip_if_in != NULL && format_has_context(skip_if_in, e->name))
        {
            continue;
        }

        if (!dry_run)
        {
            bool has_colour = lg->colour_enabled && e->colour != NULL;

            if (*emitted > 0)
            {
                sb_putc(sb, ' ');
            }

            if (has_colour)
            {
                sb_append(sb, e->colour);
            }

            sb_putc(sb, '[');
            sb_append(sb, e->name);
            sb_append(sb, ": ");
            value_render(&e->value, sb);
            sb_putc(sb, ']');

            if (has_colour)
            {
                sb_append(sb, LOGGER_COLOUR_RESET);
            }
        }

        (*emitted)++;
    }
}

static void render_contexts(Logger *lg, Format *f, const Token *tok, StrBuf *sb)
{
    size_t total = 0;

    emit_list(lg, &lg->global_persistent, f, sb, &total, true);
    emit_list(lg, &lg->global_oneshot, f, sb, &total, true);
    emit_list(lg, &f->persistent, NULL, sb, &total, true);
    emit_list(lg, &f->oneshot, NULL, sb, &total, true);

    /* The leading space is always emitted so the column after it stays
     * aligned whether or not contexts exist. */
    if (tok->lead)
    {
        sb_putc(sb, ' ');
    }

    size_t emitted = 0;

    /* Order: global persistent, global one-shot, level persistent, level one-shot. */
    emit_list(lg, &lg->global_persistent, f, sb, &emitted, false);
    emit_list(lg, &lg->global_oneshot, f, sb, &emitted, false);
    emit_list(lg, &f->persistent, NULL, sb, &emitted, false);
    emit_list(lg, &f->oneshot, NULL, sb, &emitted, false);

    if (total > 0 && tok->trail)
    {
        sb_putc(sb, ' ');
    }
}

void logger_log_at(Logger *lg, const char *format_name, const char *message,
                   const char *file, int line, const char *func)
{
    if (lg == NULL || format_name == NULL)
    {
        return;
    }

    if (message == NULL)
    {
        message = "";
    }

    StrBuf sb;
    sb_init(&sb);

    lg_mutex_lock(&lg->task_lock);

    Format *f = format_find(lg, format_name);

    if (f == NULL || !f->registered)
    {
        sb_append(&sb, "[UNREGISTERED] ");
        sb_append(&sb, message);
        sb_putc(&sb, '\n');
    }
    else
    {
        if (!f->enabled)
        {
            lg_mutex_unlock(&lg->task_lock);
            return;
        }

        TimeSnap now;
        time_snapshot(&now);

        for (size_t i = 0; i < f->ntokens; ++i)
        {
            const Token *tok = &f->tokens[i];

            switch (tok->type)
            {
                case TOK_LITERAL:
                    sb_append(&sb, tok->text);
                    break;

                case TOK_COLOUR:
                    if (lg->colour_enabled) { sb_append(&sb, f->colour); }
                    break;

                case TOK_GREY:
                    if (lg->colour_enabled) { sb_append(&sb, LOGGER_COLOUR_GREY); }
                    break;

                case TOK_RESET:
                    if (lg->colour_enabled) { sb_append(&sb, LOGGER_COLOUR_RESET); }
                    break;

                case TOK_PADDING:
                {
                    size_t n = strlen(f->name);

                    for (; n < lg->max_name_length; ++n)
                    {
                        sb_putc(&sb, ' ');
                    }
                    break;
                }

                case TOK_TIME:
                    append_strftime(&sb, "%X", &now.tm);
                    break;

                case TOK_DATE:
                    append_strftime(&sb, lg->us_date ? "%m/%d/%Y" : "%d/%m/%Y", &now.tm);
                    break;

                case TOK_TIMEZONE:
                    append_strftime(&sb, "%Z", &now.tm);
                    break;

                case TOK_MILLISECONDS:
                    sb_appendf(&sb, "%03d", now.ms);
                    break;

                case TOK_THREAD_ID:
                    sb_appendf(&sb, "%lu", lg_thread_id());
                    break;

                case TOK_LEVEL_NAME:
                    sb_append(&sb, f->name);
                    break;

                case TOK_MESSAGE:
                    sb_append(&sb, message);
                    break;

                case TOK_PERCENT:
                    sb_putc(&sb, '%');
                    break;

                case TOK_SOURCE_FILE:
                    sb_append(&sb, (file != NULL && file[0] != '\0') ? file : "UnknownFile");
                    break;

                case TOK_SOURCE_LINE:
                    if (line == 0) { sb_append(&sb, "unknown_line"); }
                    else { sb_appendf(&sb, "%d", line); }
                    break;

                case TOK_SOURCE_FUNCTION:
                    sb_append(&sb, (func != NULL && func[0] != '\0') ? func : "unknown_method");
                    break;

                case TOK_CONTEXTS:
                    render_contexts(lg, f, tok, &sb);
                    break;
            }
        }

        /* One-shot contexts only live for one log call. Global one-shots are
         * consumed by whichever enabled, registered level logs first. */
        list_clear(&f->oneshot);
        list_clear(&lg->global_oneshot);

        bool ends_with_reset = f->ntokens > 0 && f->tokens[f->ntokens - 1].type == TOK_RESET;

        if (lg->colour_enabled && !ends_with_reset)
        {
            sb_append(&sb, LOGGER_COLOUR_RESET);
        }

        sb_putc(&sb, '\n');
    }

    lg_mutex_unlock(&lg->task_lock);

    /* Synchronous write: once this returns, the line is on the stream. */
    lg_mutex_lock(&lg->output_lock);
    fputs(sb_cstr(&sb), lg->output);
    fflush(lg->output);
    lg_mutex_unlock(&lg->output_lock);

    sb_free(&sb);
}

void logger_logf_at(Logger *lg, const char *format_name,
                    const char *file, int line, const char *func,
                    const char *fmt, ...)
{
    StrBuf sb;
    va_list ap;

    sb_init(&sb);

    if (fmt == NULL)
    {
        fmt = "";
    }

    va_start(ap, fmt);
    sb_vappendf(&sb, fmt, ap);
    va_end(ap);

    logger_log_at(lg, format_name, sb_cstr(&sb), file, line, func);
    sb_free(&sb);
}

/* ========================================================================
 * Tasks
 * ====================================================================== */
#define TREE_LAST "\xE2\x94\x94\xE2\x94\x80 " /* "L- "  box drawing */
#define TREE_MID  "\xE2\x94\x9C\xE2\x94\x80 " /* "T- "  box drawing */
#define TREE_PIPE "\xE2\x94\x82  "            /* "|  "  box drawing */

static LoggerTask *task_new(Logger *lg, const char *format_name, const char *message)
{
    LoggerTask *node = (LoggerTask *)lg_realloc(NULL, sizeof *node);
    memset(node, 0, sizeof *node);

    node->logger = lg;
    node->format_name = lg_strdup(format_name);
    node->message = lg_strdup(message);
    return node;
}

static void task_free_tree(LoggerTask *node)
{
    for (size_t i = 0; i < node->nentries; ++i)
    {
        TaskEntry *entry = &node->entries[i];

        free(entry->message);

        for (size_t k = 0; k < entry->nsnaps; ++k)
        {
            free(entry->snaps[k].name);
            free(entry->snaps[k].value);
            free(entry->snaps[k].colour);
        }

        free(entry->snaps);

        if (entry->is_child)
        {
            task_free_tree(entry->child);
        }
    }

    free(node->entries);
    free(node->format_name);
    free(node->message);
    list_free(&node->contexts);
    free(node);
}

static void root_unlink(Logger *lg, LoggerTask *root)
{
    LoggerTask **link = &lg->roots;

    while (*link != NULL)
    {
        if (*link == root)
        {
            *link = root->next_root;
            root->next_root = NULL;
            return;
        }

        link = &(*link)->next_root;
    }
}

LoggerTask *logger_begin_main(Logger *lg, const char *format_name, const char *message)
{
    if (lg == NULL || format_name == NULL)
    {
        return NULL;
    }

    lg_mutex_lock(&lg->task_lock);

    LoggerTask *node = task_new(lg, format_name, message);
    node->next_root = lg->roots;
    lg->roots = node;

    lg_mutex_unlock(&lg->task_lock);
    return node;
}

void logger_task_log(LoggerTask *task, const char *message)
{
    if (task == NULL)
    {
        return;
    }

    Logger *lg = task->logger;

    lg_mutex_lock(&lg->task_lock);

    if (task->ended)
    {
        lg_mutex_unlock(&lg->task_lock);
        return;
    }

    LG_ENSURE(task->entries, task->nentries, task->centries);

    TaskEntry *entry = &task->entries[task->nentries++];
    memset(entry, 0, sizeof *entry);
    entry->message = lg_strdup(message);

    /* Snapshot the task's current context chain so each leaf carries the
     * context that was active when it was logged. */
    if (task->contexts.count > 0)
    {
        entry->snaps = (CtxSnapshot *)lg_realloc(NULL, task->contexts.count * sizeof *entry->snaps);
        entry->nsnaps = task->contexts.count;

        for (size_t i = 0; i < task->contexts.count; ++i)
        {
            const ContextEntry *ctx = &task->contexts.items[i];
            StrBuf value;

            sb_init(&value);
            value_render(&ctx->value, &value);

            entry->snaps[i].name = lg_strdup(ctx->name);
            entry->snaps[i].value = lg_strdup(sb_cstr(&value));
            entry->snaps[i].colour = ctx->colour ? lg_strdup(ctx->colour) : NULL;

            sb_free(&value);
        }
    }

    lg_mutex_unlock(&lg->task_lock);
}

void logger_task_logf(LoggerTask *task, const char *fmt, ...)
{
    StrBuf sb;
    va_list ap;

    sb_init(&sb);

    if (fmt == NULL)
    {
        fmt = "";
    }

    va_start(ap, fmt);
    sb_vappendf(&sb, fmt, ap);
    va_end(ap);

    logger_task_log(task, sb_cstr(&sb));
    sb_free(&sb);
}

LoggerTask *logger_task_begin(LoggerTask *parent, const char *message)
{
    if (parent == NULL)
    {
        return NULL;
    }

    Logger *lg = parent->logger;

    lg_mutex_lock(&lg->task_lock);

    if (parent->ended)
    {
        lg_mutex_unlock(&lg->task_lock);
        return NULL;
    }

    LoggerTask *child = task_new(lg, parent->format_name, message);
    child->parent = parent;

    /* Children inherit the parent's context list at creation time. */
    list_copy(&child->contexts, &parent->contexts);

    LG_ENSURE(parent->entries, parent->nentries, parent->centries);

    TaskEntry *entry = &parent->entries[parent->nentries++];
    memset(entry, 0, sizeof *entry);
    entry->is_child = true;
    entry->child = child;

    parent->active_children++;

    lg_mutex_unlock(&lg->task_lock);
    return child;
}

void logger_task_add_context_v(LoggerTask *task, const char *name, LoggerValue value, const char *colour)
{
    if (task == NULL || name == NULL)
    {
        return;
    }

    Logger *lg = task->logger;

    lg_mutex_lock(&lg->task_lock);

    if (!task->ended)
    {
        list_push(&task->contexts, name, value, colour, 0);
    }

    lg_mutex_unlock(&lg->task_lock);
}

static void render_entries(const LoggerTask *node, StrBuf *out, const char *prefix,
                           const char *colour, bool colour_enabled)
{
    for (size_t i = 0; i < node->nentries; ++i)
    {
        const TaskEntry *entry = &node->entries[i];
        bool last = (i + 1 == node->nentries);

        sb_putc(out, '\n');

        /* Tree structure: prefix + branch glyphs in the log-level colour */
        if (colour_enabled)
        {
            sb_append(out, colour);
        }

        sb_append(out, prefix);
        sb_append(out, last ? TREE_LAST : TREE_MID);

        /* Message content: always grey, regardless of depth or type. */
        if (colour_enabled)
        {
            sb_append(out, LOGGER_COLOUR_RESET);
            sb_append(out, LOGGER_COLOUR_GREY);
        }

        if (entry->is_child)
        {
            StrBuf child_prefix;

            sb_append(out, entry->child->message);

            sb_init(&child_prefix);
            sb_append(&child_prefix, prefix);
            sb_append(&child_prefix, last ? "   " : TREE_PIPE);

            render_entries(entry->child, out, sb_cstr(&child_prefix), colour, colour_enabled);
            sb_free(&child_prefix);
        }
        else
        {
            /* Task-local contexts are emitted inline, before the message. */
            for (size_t k = 0; k < entry->nsnaps; ++k)
            {
                const CtxSnapshot *snap = &entry->snaps[k];
                bool has_colour = colour_enabled && snap->colour != NULL;

                if (has_colour)
                {
                    sb_append(out, snap->colour);
                }

                sb_putc(out, '[');
                sb_append(out, snap->name);
                sb_append(out, ": ");
                sb_append(out, snap->value);
                sb_append(out, "] ");

                if (has_colour)
                {
                    /* Restore the grey that was set for the message content. */
                    sb_append(out, LOGGER_COLOUR_RESET);
                    sb_append(out, LOGGER_COLOUR_GREY);
                }
            }

            sb_append(out, entry->message);
        }
    }
}

void logger_task_end_at(LoggerTask *task, const char *file, int line, const char *func)
{
    if (task == NULL)
    {
        return;
    }

    Logger *lg = task->logger;
    LoggerTask *root = NULL;
    char *format_name = NULL;
    StrBuf rendered;

    sb_init(&rendered);

    lg_mutex_lock(&lg->task_lock);

    if (task->ended)
    {
        lg_mutex_unlock(&lg->task_lock);
        return;
    }

    task->ended = true;

    /* Walk upwards: a node is finished when it has ended and all of its
     * children are finished. The root finishing triggers the render. */
    LoggerTask *current = task;

    while (current != NULL && current->ended && current->active_children == 0 && !current->rendered)
    {
        current->rendered = true;

        LoggerTask *parent = current->parent;

        if (parent == NULL)
        {
            root = current;
            break;
        }

        if (parent->active_children > 0)
        {
            parent->active_children--;
        }

        current = parent;
    }

    if (root != NULL)
    {
        /* Look up the colour associated with this log format (e.g. INFO -> GREEN) */
        const char *colour = LOGGER_COLOUR_WHITE;
        Format *f = format_find(lg, root->format_name);

        if (f != NULL && f->colour != NULL)
        {
            colour = f->colour;
        }

        sb_append(&rendered, root->message);
        render_entries(root, &rendered, "", colour, lg->colour_enabled);

        format_name = lg_strdup(root->format_name);
        root_unlink(lg, root);
    }

    lg_mutex_unlock(&lg->task_lock);

    if (root != NULL)
    {
        logger_log_at(lg, format_name, sb_cstr(&rendered), file, line, func);

        free(format_name);
        task_free_tree(root);
    }

    sb_free(&rendered);
}