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

import include.Colour;
import include.Logger;

import java.util.concurrent.atomic.AtomicInteger;

public class main
{
    // The scoped contexts below are never referenced in their try bodies on purpose:
    // closing them is the whole point, so silence javac's [try] lint.
    @SuppressWarnings("try")
    public static void main(String[] args)
    {
        Logger logger = new Logger();

        // ====================================================================
        // STYLE 1: The Modern Standard
        // Appends the time zone abbreviation directly after the time inside the brackets.
        // %con sits between the timestamp and the arrow.
        // ====================================================================
        System.out.println("style 1: ---\n");

        String styleStandard = "%C[%N]%c%S %G[%D %T %Z]%c %con -> %M";

        logger.addFormat("SUCCESS", styleStandard, Colour.GREEN);
        logger.addFormat("INFO", styleStandard, Colour.CYAN);
        logger.addFormat("WARN", styleStandard, Colour.YELLOW);
        logger.addFormat("ERROR", styleStandard, Colour.RED);

        logger.log("INFO", "Initializing core subsystem components.");
        logger.log("SUCCESS", "Database connection established smoothly.");
        logger.log("WARN", "High memory usage detected on node cluster.");
        logger.log("ERROR", "Failed to write to write-ahead log!");

        System.out.println();

        // ====================================================================
        // STYLE 2: The Clean Pipe Minimalist
        // Places the time zone cleanly inside the center metadata column.
        // %con sits between the metadata column and the message column.
        // ====================================================================
        System.out.println("style 2: \n");

        String styleMinimal = "%C %N %c%S | %G%T %Z%c %con | %M";

        logger.addFormat("SUCCESS", styleMinimal, Colour.GREEN);
        logger.addFormat("INFO", styleMinimal, Colour.CYAN);
        logger.addFormat("WARN", styleMinimal, Colour.YELLOW);
        logger.addFormat("ERROR", styleMinimal, Colour.RED);

        logger.log("INFO", "Spawning background thread pool worker.");
        logger.log("SUCCESS", "User session successfully authenticated.");
        logger.log("WARN", "Deprecated API endpoint called by remote client.");
        logger.log("ERROR", "Null pointer exception intercepted.");

        System.out.println();

        // ====================================================================
        // STYLE 3: The Cloud Service Engine
        // Keeps high-precision sub-seconds and the zone contextualized right at the start.
        // %con sits between the level and the message.
        // The (file:line) tail comes from the first stack frame outside Logger,
        // and is only resolved because this format uses %F and %L.
        // ====================================================================
        System.out.println("style 3: \n");

        String styleEngine = "%G%D %T.%ms %Z%c %C<%N>%c%S %con %M %G(%F:%L)%c";

        logger.addFormat("SUCCESS", styleEngine, Colour.GREEN);
        logger.addFormat("INFO", styleEngine, Colour.CYAN);
        logger.addFormat("WARN", styleEngine, Colour.YELLOW);
        logger.addFormat("ERROR", styleEngine, Colour.RED);

        logger.log("INFO", "Pinging internal microservices.");
        logger.log("SUCCESS", "Assets compiled and optimized.");
        logger.log("WARN", "Disk write latency exceeded threshold.");
        logger.log("ERROR", "Fatal handshake failure with auth token provider.");

        System.out.println();

        // ====================================================================
        // CONTEXT AND TASK DEMOS
        //
        // Every level uses the same format string (style 1) for all of the demos
        // below, so the only thing that changes between lines is the contexts.
        // Style 1 also suits tasks: the message is the last field on the line, so
        // the tree prints cleanly. (With style 3 the (file:line) tail would follow
        // the last tree line.)
        // ====================================================================
        logger.addFormat("INFO", styleStandard, Colour.CYAN);
        logger.addFormat("SUCCESS", styleStandard, Colour.GREEN);
        logger.addFormat("WARN", styleStandard, Colour.YELLOW);
        logger.addFormat("ERROR", styleStandard, Colour.RED);
        logger.addFormat("DEBUG", styleStandard, Colour.GREY);

        // --------------------------------------------------------------------
        // Global contexts: one call, every level
        // --------------------------------------------------------------------
        System.out.println("global contexts: \n");

        logger.addGlobalContext("app", "demo", Colour.CYAN);
        logger.addGlobalContext("env", "staging", Colour.YELLOW);

        logger.log("INFO",    "Global contexts show on INFO");
        logger.log("SUCCESS", "and on SUCCESS");
        logger.log("WARN",    "and on WARN");
        logger.log("ERROR",   "and on ERROR");
        logger.log("DEBUG",   "and on DEBUG");

        // A global one-shot is consumed by the next log call of ANY level.
        logger.addGlobalContextOnce("boot_id", 7, Colour.GREY);
        logger.log("WARN", "This line carries the one-shot boot_id");
        logger.log("ERROR", "This one does not");

        // A format-specific context with the same name overrides the global one.
        logger.addContext("DEBUG", "app", "debug-override", Colour.GREY);
        logger.log("INFO",  "INFO still shows app: demo");
        logger.log("DEBUG", "DEBUG shows its own app value instead");
        logger.removeContext("DEBUG", "app");

        System.out.println();

        // --------------------------------------------------------------------
        // Per-level contexts
        // --------------------------------------------------------------------
        System.out.println("per level contexts: \n");

        // Persistent, only on ERROR
        logger.addContext("ERROR", "code", 503, Colour.RED);
        logger.log("ERROR", "Only ERROR lines carry the code");
        logger.log("WARN",  "WARN lines do not");
        logger.removeContext("ERROR", "code");

        // Scoped (try-with-resources), only on INFO, gone when the block ends
        try (Logger.Scope request = logger.beginContext("INFO", "request_id", 1042, Colour.YELLOW))
        {
            logger.log("INFO", "Inside the scope");
            logger.log("SUCCESS", "SUCCESS is a different level, so no request_id");
        }
        logger.log("INFO", "Scope ended");

        // Per-level one-shot
        logger.addContextOnce("SUCCESS", "took", "42ms", Colour.GREEN);
        logger.log("SUCCESS", "Deploy finished");
        logger.log("SUCCESS", "Next line has no timing");

        // Lazy value: the supplier is read at log time
        AtomicInteger queueDepth = new AtomicInteger(0);

        try (Logger.Scope depth = logger.beginContext("WARN", "queue", queueDepth::get, Colour.RED))
        {
            logger.log("WARN", "Queue is empty");
            queueDepth.set(17);
            logger.log("WARN", "Queue is filling");
            queueDepth.set(240);
            logger.log("WARN", "Queue is backing up");
        }

        // Global contexts can be removed by name.
        logger.removeGlobalContext("env");
        logger.log("SUCCESS", "env removed from the global contexts, app remains");

        System.out.println();

        // --------------------------------------------------------------------
        // Tasks
        //
        // The whole tree is emitted as one log call when the root and all of its
        // children have ended. Contexts added to a task appear inline on its
        // entries, and children inherit the parent's contexts at creation time.
        // --------------------------------------------------------------------
        System.out.println("tasks: \n");

        try (Logger.Task deploy = logger.beginMain("INFO", "Deploying release 2.4.1"))
        {
            deploy.addContext("user", "david", Colour.CYAN);
            deploy.log("Fetching manifest");

            Logger.Task build = deploy.begin("Build");
            build.addContext("target", "x86_64", Colour.YELLOW);
            build.log("Compiling 214 files");
            build.log("Linking");
            build.end();

            Logger.Task tests = deploy.begin("Tests");
            tests.log("Unit: 1312 passed");

            Logger.Task integration = tests.begin("Integration");
            integration.log("Auth flow passed");
            integration.log("Billing flow passed");
            integration.end();

            tests.end();

            deploy.log("Uploading artifacts");
        } // closing the root ends it, which emits the tree

        System.out.println("\n");

        try (Logger.Task rollback = logger.beginMain("ERROR", "Rolling back release 2.4.1"))
        {
            rollback.addContext("reason", "health check", Colour.RED);
            rollback.log("Draining traffic");

            Logger.Task restore = rollback.begin("Restore previous version");
            restore.log("Snapshot 2.4.0 located");
            restore.log("Snapshot applied");
            restore.end();

            rollback.log("Traffic restored");
        }

        System.out.println("\ntask ended by close() (try-with-resources)\n");

        try (Logger.Task cleanup = logger.beginMain("WARN", "Cleanup pass"))
        {
            cleanup.log("Removed stale temp files");
            cleanup.log("Skipped one locked file");
        }

        System.out.println("\n=====================================");
    }
}