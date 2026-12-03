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

/*
 * Build (from the c/ directory, C11 or newer):
 *   gcc -std=c11 -Wall -Wextra -Iinclude -o app main.c src/Logger.c -lpthread
 *
 * The context macros (logger_add_context, logger_begin_context, ...) pick the
 * LoggerValue constructor from the argument's type with C11 _Generic. Without
 * C11, call the *_v functions with an explicit logger_value_*() instead.
 */

#include <stdio.h>
#include <string.h>

#include "Logger.h"

/* A custom renderer for logger_value_fn(): called at log time with the user
 * pointer you registered. Write at most `cap` bytes, NUL terminated. */
typedef struct Clock
{
    int seconds;
} Clock;

static void render_uptime(void *user, char *buf, size_t cap)
{
    const Clock *clock = (const Clock *)user;
    snprintf(buf, cap, "%dm%02ds", clock->seconds / 60, clock->seconds % 60);
}

int main(void)
{
    Logger *logger = logger_create();

    /* ====================================================================
     * STYLE 1: The Modern Standard
     * Appends the time zone abbreviation directly after the time inside the brackets.
     * %con sits between the timestamp and the arrow.
     * ================================================================== */
    printf("style 1: ---\n\n");

    const char *style_standard = "%C[%N]%c%S %G[%D %T %Z]%c %con -> %M";

    logger_add_format(logger, "SUCCESS", style_standard, LOGGER_COLOUR_GREEN);
    logger_add_format(logger, "INFO", style_standard, LOGGER_COLOUR_CYAN);
    logger_add_format(logger, "WARN", style_standard, LOGGER_COLOUR_YELLOW);
    logger_add_format(logger, "ERROR", style_standard, LOGGER_COLOUR_RED);

    logger_log(logger, "INFO", "Initializing core subsystem components.");
    logger_log(logger, "SUCCESS", "Database connection established smoothly.");
    logger_log(logger, "WARN", "High memory usage detected on node cluster.");
    logger_log(logger, "ERROR", "Failed to write to write-ahead log!");

    printf("\n");

    /* ====================================================================
     * STYLE 2: The Clean Pipe Minimalist
     * Places the time zone cleanly inside the center metadata column.
     * %con sits between the metadata column and the message column.
     * ================================================================== */
    printf("style 2: \n\n");

    const char *style_minimal = "%C %N %c%S | %G%T %Z%c %con | %M";

    logger_add_format(logger, "SUCCESS", style_minimal, LOGGER_COLOUR_GREEN);
    logger_add_format(logger, "INFO", style_minimal, LOGGER_COLOUR_CYAN);
    logger_add_format(logger, "WARN", style_minimal, LOGGER_COLOUR_YELLOW);
    logger_add_format(logger, "ERROR", style_minimal, LOGGER_COLOUR_RED);

    logger_log(logger, "INFO", "Spawning background thread pool worker.");
    logger_log(logger, "SUCCESS", "User session successfully authenticated.");
    logger_log(logger, "WARN", "Deprecated API endpoint called by remote client.");
    logger_log(logger, "ERROR", "Null pointer exception intercepted.");

    printf("\n");

    /* ====================================================================
     * STYLE 3: The Cloud Service Engine
     * Keeps high-precision sub-seconds and the zone contextualized right at the start.
     * %con sits between the level and the message.
     * (file:line) comes from __FILE__ and __LINE__, captured by the
     * logger_log / logger_logf macros.
     * ================================================================== */
    printf("style 3: \n\n");

    const char *style_engine = "%G%D %T.%ms %Z%c %C<%N>%c%S %con %M %G(%F:%L)%c";

    logger_add_format(logger, "SUCCESS", style_engine, LOGGER_COLOUR_GREEN);
    logger_add_format(logger, "INFO", style_engine, LOGGER_COLOUR_CYAN);
    logger_add_format(logger, "WARN", style_engine, LOGGER_COLOUR_YELLOW);
    logger_add_format(logger, "ERROR", style_engine, LOGGER_COLOUR_RED);

    logger_log(logger, "INFO", "Pinging internal microservices.");
    logger_log(logger, "SUCCESS", "Assets compiled and optimized.");
    logger_log(logger, "WARN", "Disk write latency exceeded threshold.");
    logger_log(logger, "ERROR", "Fatal handshake failure with auth token provider.");

    /* printf-style messages: logger_logf formats the message for you. */
    logger_logf(logger, "INFO", "Processed %d items in %.1f ms", 214, 3.5);

    printf("\n");

    /* ====================================================================
     * CONTEXT AND TASK DEMOS
     *
     * Every level uses the same format string (style 1) for all of the demos
     * below, so the only thing that changes between lines is the contexts.
     * Style 1 also suits tasks: the message is the last field on the line, so
     * the tree prints cleanly. (With style 3 the (file:line) tail would follow
     * the last tree line.)
     * ================================================================== */
    logger_add_format(logger, "INFO", style_standard, LOGGER_COLOUR_CYAN);
    logger_add_format(logger, "SUCCESS", style_standard, LOGGER_COLOUR_GREEN);
    logger_add_format(logger, "WARN", style_standard, LOGGER_COLOUR_YELLOW);
    logger_add_format(logger, "ERROR", style_standard, LOGGER_COLOUR_RED);
    logger_add_format(logger, "DEBUG", style_standard, LOGGER_COLOUR_GREY);

    /* --------------------------------------------------------------------
     * Global contexts: one call, every level
     * ------------------------------------------------------------------ */
    printf("global contexts: \n\n");

    logger_add_global_context(logger, "app", "demo", LOGGER_COLOUR_CYAN);
    logger_add_global_context(logger, "env", "staging", LOGGER_COLOUR_YELLOW);

    logger_log(logger, "INFO",    "Global contexts show on INFO");
    logger_log(logger, "SUCCESS", "and on SUCCESS");
    logger_log(logger, "WARN",    "and on WARN");
    logger_log(logger, "ERROR",   "and on ERROR");
    logger_log(logger, "DEBUG",   "and on DEBUG");

    /* A global one-shot is consumed by the next log call of ANY level. */
    logger_add_global_context_once(logger, "boot_id", 7, LOGGER_COLOUR_GREY);
    logger_log(logger, "WARN", "This line carries the one-shot boot_id");
    logger_log(logger, "ERROR", "This one does not");

    /* A format-specific context with the same name overrides the global one. */
    logger_add_context(logger, "DEBUG", "app", "debug-override", LOGGER_COLOUR_GREY);
    logger_log(logger, "INFO",  "INFO still shows app: demo");
    logger_log(logger, "DEBUG", "DEBUG shows its own app value instead");
    logger_remove_context(logger, "DEBUG", "app");

    printf("\n");

    /* --------------------------------------------------------------------
     * Per-level contexts
     * ------------------------------------------------------------------ */
    printf("per level contexts: \n\n");

    /* Persistent, only on ERROR */
    logger_add_context(logger, "ERROR", "code", 503, LOGGER_COLOUR_RED);
    logger_log(logger, "ERROR", "Only ERROR lines carry the code");
    logger_log(logger, "WARN",  "WARN lines do not");
    logger_remove_context(logger, "ERROR", "code");

    /* Scoped, only on INFO, gone after logger_scope_end() */
    {
        LoggerScope request = logger_begin_context(logger, "INFO", "request_id", 1042, LOGGER_COLOUR_YELLOW);
        logger_log(logger, "INFO", "Inside the scope");
        logger_log(logger, "SUCCESS", "SUCCESS is a different level, so no request_id");
        logger_scope_end(&request);
    }
    logger_log(logger, "INFO", "Scope ended");

    /* Per-level one-shot */
    logger_add_context_once(logger, "SUCCESS", "took", "42ms", LOGGER_COLOUR_GREEN);
    logger_log(logger, "SUCCESS", "Deploy finished");
    logger_log(logger, "SUCCESS", "Next line has no timing");

    /* Lazy pointer: the value is read at log time. The pointer must stay
     * valid until the context is removed (here, by logger_scope_end). */
    int queue_depth = 0;
    {
        LoggerScope depth = logger_begin_context(logger, "WARN", "queue", &queue_depth, LOGGER_COLOUR_RED);
        logger_log(logger, "WARN", "Queue is empty");
        queue_depth = 17;
        logger_log(logger, "WARN", "Queue is filling");
        queue_depth = 240;
        logger_log(logger, "WARN", "Queue is backing up");
        logger_scope_end(&depth); /* removed before queue_depth goes out of scope */
    }

    /* Callback value: for anything the type dispatch does not cover, use the
     * *_v function with logger_value_fn(). The callback runs at log time. */
    Clock uptime = {75};
    logger_add_context_v(logger, "INFO", "uptime", logger_value_fn(render_uptime, &uptime), LOGGER_COLOUR_GREY);
    logger_log(logger, "INFO", "Uptime context rendered by a callback");
    uptime.seconds = 3725;
    logger_log(logger, "INFO", "Same context, new value");
    logger_remove_context(logger, "INFO", "uptime");

    /* Global contexts can be removed by name. */
    logger_remove_global_context(logger, "env");
    logger_log(logger, "SUCCESS", "env removed from the global contexts, app remains");

    printf("\n");

    /* --------------------------------------------------------------------
     * Tasks
     *
     * The whole tree is emitted as one log call when the root and all of its
     * children have ended. Contexts added to a task appear inline on its
     * entries, and children inherit the parent's contexts at creation time.
     *
     * Ownership: the logger owns every LoggerTask. Once the root has ended
     * the whole tree is freed, so do not touch any handle from it afterwards.
     * ------------------------------------------------------------------ */
    printf("tasks: \n\n");

    {
        LoggerTask *deploy = logger_begin_main(logger, "INFO", "Deploying release 2.4.1");
        logger_task_add_context(deploy, "user", "david", LOGGER_COLOUR_CYAN);
        logger_task_log(deploy, "Fetching manifest");

        LoggerTask *build = logger_task_begin(deploy, "Build");
        logger_task_add_context(build, "target", "x86_64", LOGGER_COLOUR_YELLOW);
        logger_task_log(build, "Compiling 214 files");
        logger_task_log(build, "Linking");
        logger_task_end(build);

        LoggerTask *tests = logger_task_begin(deploy, "Tests");
        logger_task_log(tests, "Unit: 1312 passed");

        LoggerTask *integration = logger_task_begin(tests, "Integration");
        logger_task_log(integration, "Auth flow passed");
        logger_task_log(integration, "Billing flow passed");
        logger_task_end(integration);

        logger_task_end(tests);

        logger_task_logf(deploy, "Uploading %d artifacts", 3);
        logger_task_end(deploy); /* last open node: the tree is emitted here */
    }

    printf("\n\n");

    {
        LoggerTask *rollback = logger_begin_main(logger, "ERROR", "Rolling back release 2.4.1");
        logger_task_add_context(rollback, "reason", "health check", LOGGER_COLOUR_RED);
        logger_task_log(rollback, "Draining traffic");

        LoggerTask *restore = logger_task_begin(rollback, "Restore previous version");
        logger_task_log(restore, "Snapshot 2.4.0 located");
        logger_task_log(restore, "Snapshot applied");
        logger_task_end(restore);

        logger_task_log(rollback, "Traffic restored");
        logger_task_end(rollback);
    }

    /* There is no destructor in C: a task that is never ended is never
     * emitted. logger_destroy() frees it silently. */
    printf("\ntask never ended (nothing is printed for it)\n");

    {
        LoggerTask *cleanup = logger_begin_main(logger, "WARN", "Cleanup pass");
        logger_task_log(cleanup, "Removed stale temp files");
        (void)cleanup;
    }

    /* --------------------------------------------------------------------
     * Output sinks and colour
     * ------------------------------------------------------------------ */
    printf("\noutput sinks: \n\n");

    /* Colour off: no ANSI escapes anywhere (level colour, contexts, task trees).
     * This is the setting you want for a log file. */
    logger_set_colour_enabled(logger, false);
    logger_log(logger, "INFO", "Colour is off, so no ANSI escapes are written");

    if (logger_set_file(logger, "logger-demo.log", false))
    {
        logger_log(logger, "INFO", "This line goes to logger-demo.log");
        logger_set_console(logger); /* closes the file, back to stdout */
    }

    logger_set_colour_enabled(logger, true);
    logger_log(logger, "INFO", "Back on the console with colour, see logger-demo.log for the line before");

    printf("\n=====================================\n");

    logger_destroy(logger);
    return 0;
}