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

#include <iostream>
#include <string>
#include "Logger.hpp"

int main()
{
    Logger logger;

    // ========================================================================
    // STYLE 1: The Modern Standard
    // Appends the time zone abbreviation directly after the time inside the brackets.
    // %con sits between the timestamp and the arrow.
    // ========================================================================
    std::cout << "style 1: ---\n\n";

    std::string style_standard = "%C[%N]%c%S %G[%D %T %Z]%c %con -> %M";

    logger.add_format("SUCCESS", style_standard, Colour::GREEN);
    logger.add_format("INFO", style_standard, Colour::CYAN);
    logger.add_format("WARN", style_standard, Colour::YELLOW);
    logger.add_format("ERROR", style_standard, Colour::RED);

    logger.log("INFO", "Initializing core subsystem components.");
    logger.log("SUCCESS", "Database connection established smoothly.");
    logger.log("WARN", "High memory usage detected on node cluster.");
    logger.log("ERROR", "Failed to write to write-ahead log!");

    std::cout << "\n";

    // ========================================================================
    // STYLE 2: The Clean Pipe Minimalist
    // Places the time zone cleanly inside the center metadata column.
    // %con sits between the metadata column and the message column.
    // ========================================================================
    std::cout << "style 2: \n\n";

    std::string style_minimal = "%C %N %c%S | %G%T %Z%c %con | %M";

    logger.add_format("SUCCESS", style_minimal, Colour::GREEN);
    logger.add_format("INFO", style_minimal, Colour::CYAN);
    logger.add_format("WARN", style_minimal, Colour::YELLOW);
    logger.add_format("ERROR", style_minimal, Colour::RED);

    logger.log("INFO", "Spawning background thread pool worker.");
    logger.log("SUCCESS", "User session successfully authenticated.");
    logger.log("WARN", "Deprecated API endpoint called by remote client.");
    logger.log("ERROR", "Null pointer exception intercepted.");

    std::cout << "\n";

    // ========================================================================
    // STYLE 3: The Cloud Service Engine
    // Keeps high-precision sub-seconds and the zone contextualized right at the start.
    // %con sits between the level and the message.
    // ========================================================================
    std::cout << "style 3: \n\n";

    std::string style_engine = "%G%D %T.%ms %Z%c %C<%N>%c%S %con %M %G(%F:%L)%c";

    logger.add_format("SUCCESS", style_engine, Colour::GREEN);
    logger.add_format("INFO", style_engine, Colour::CYAN);
    logger.add_format("WARN", style_engine, Colour::YELLOW);
    logger.add_format("ERROR", style_engine, Colour::RED);

    logger.log("INFO", "Pinging internal microservices.");
    logger.log("SUCCESS", "Assets compiled and optimized.");
    logger.log("WARN", "Disk write latency exceeded threshold.");
    logger.log("ERROR", "Fatal handshake failure with auth token provider.");

    std::cout << "\n";

    // ========================================================================
    // CONTEXT AND TASK DEMOS
    //
    // Every level uses the same format string (style 1) for all of the demos
    // below, so the only thing that changes between lines is the contexts.
    // Style 1 also suits tasks: the message is the last field on the line, so
    // the tree prints cleanly. (With style 3 the (file:line) tail would follow
    // the last tree line.)
    // ========================================================================
    logger.add_format("INFO", style_standard, Colour::CYAN);
    logger.add_format("SUCCESS", style_standard, Colour::GREEN);
    logger.add_format("WARN", style_standard, Colour::YELLOW);
    logger.add_format("ERROR", style_standard, Colour::RED);
    logger.add_format("DEBUG", style_standard, Colour::GREY);

    // ------------------------------------------------------------------------
    // Global contexts: one call, every level
    // ------------------------------------------------------------------------
    std::cout << "global contexts: \n\n";

    logger.add_global_context("app", "demo", Colour::CYAN);
    logger.add_global_context("env", "staging", Colour::YELLOW);

    logger.log("INFO",    "Global contexts show on INFO");
    logger.log("SUCCESS", "and on SUCCESS");
    logger.log("WARN",    "and on WARN");
    logger.log("ERROR",   "and on ERROR");
    logger.log("DEBUG",   "and on DEBUG");

    // A global one-shot is consumed by the next log call of ANY level.
    logger.add_global_context_once("boot_id", 7, Colour::GREY);
    logger.log("WARN", "This line carries the one-shot boot_id");
    logger.log("ERROR", "This one does not");

    // A format-specific context with the same name overrides the global one.
    logger.add_context("DEBUG", "app", "debug-override", Colour::GREY);
    logger.log("INFO",  "INFO still shows app: demo");
    logger.log("DEBUG", "DEBUG shows its own app value instead");
    logger.remove_context("DEBUG", "app");

    std::cout << "\n";

    // ------------------------------------------------------------------------
    // Per-level contexts
    // ------------------------------------------------------------------------
    std::cout << "per level contexts: \n\n";

    // Persistent, only on ERROR
    logger.add_context("ERROR", "code", 503, Colour::RED);
    logger.log("ERROR", "Only ERROR lines carry the code");
    logger.log("WARN",  "WARN lines do not");
    logger.remove_context("ERROR", "code");

    // Scoped (RAII), only on INFO, gone when the block ends
    {
        auto request = logger.begin_context("INFO", "request_id", 1042, Colour::YELLOW);
        logger.log("INFO", "Inside the scope");
        logger.log("SUCCESS", "SUCCESS is a different level, so no request_id");
    }
    logger.log("INFO", "Scope ended");

    // Per-level one-shot
    logger.add_context_once("SUCCESS", "took", "42ms", Colour::GREEN);
    logger.log("SUCCESS", "Deploy finished");
    logger.log("SUCCESS", "Next line has no timing");

    // Lazy pointer: the value is read at log time
    int queue_depth = 0;
    {
        auto depth = logger.begin_context("WARN", "queue", &queue_depth, Colour::RED);
        logger.log("WARN", "Queue is empty");
        queue_depth = 17;
        logger.log("WARN", "Queue is filling");
        queue_depth = 240;
        logger.log("WARN", "Queue is backing up");
    } // removed before queue_depth is destroyed

    // Global contexts can be removed by name.
    logger.remove_global_context("env");
    logger.log("SUCCESS", "env removed from the global contexts, app remains");

    std::cout << "\n";

    // ------------------------------------------------------------------------
    // Tasks
    //
    // The whole tree is emitted as one log call when the root and all of its
    // children have ended. Contexts added to a task appear inline on its
    // entries, and children inherit the parent's contexts at creation time.
    // ------------------------------------------------------------------------
    std::cout << "tasks: \n\n";

    {
        auto deploy = logger.begin_main("INFO", "Deploying release 2.4.1");
        deploy.add_context("user", "david", Colour::CYAN);
        deploy.log("Fetching manifest");

        auto build = deploy.begin("Build");
        build.add_context("target", "x86_64", Colour::YELLOW);
        build.log("Compiling 214 files");
        build.log("Linking");
        build.end();

        auto tests = deploy.begin("Tests");
        tests.log("Unit: 1312 passed");

        auto integration = tests.begin("Integration");
        integration.log("Auth flow passed");
        integration.log("Billing flow passed");
        integration.end();

        tests.end();

        deploy.log("Uploading artifacts");
        deploy.end();
    }

    std::cout << "\n\n";

    {
        auto rollback = logger.begin_main("ERROR", "Rolling back release 2.4.1");
        rollback.add_context("reason", "health check", Colour::RED);
        rollback.log("Draining traffic");

        auto restore = rollback.begin("Restore previous version");
        restore.log("Snapshot 2.4.0 located");
        restore.log("Snapshot applied");
        restore.end();

        rollback.log("Traffic restored");
        rollback.end();
    }

    std::cout << "\ntask ended by destructor (RAII)\n\n";

    {
        auto cleanup = logger.begin_main("WARN", "Cleanup pass");
        cleanup.log("Removed stale temp files");
        cleanup.log("Skipped one locked file");
    }

    std::cout << "\n=====================================\n";
    return 0;
}