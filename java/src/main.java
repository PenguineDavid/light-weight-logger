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

import include.Logger;
import include.Colour;

public class main {
    public static void main(String[] args) {
        Logger logger = new Logger();

        // ========================================================================
        // STYLE 1: The Modern Standard
        // Appends the time zone abbreviation directly after the time inside the
        // brackets.
        // ========================================================================
        System.out.println("--- STYLE 1: MODERN STANDARD ---\n");

        String styleStandard = "%C[%N]%c%S %G[%D %T %Z]%c -> %M";

        logger.add_format("SUCCESS", styleStandard, Colour.GREEN);
        logger.add_format("INFO", styleStandard, Colour.CYAN);
        logger.add_format("WARN", styleStandard, Colour.YELLOW);
        logger.add_format("ERROR", styleStandard, Colour.RED);

        logger.log("INFO", "Initializing core subsystem components.");
        logger.log("SUCCESS", "Database connection established smoothly.");
        logger.log("WARN", "High memory usage detected on node cluster.");
        logger.log("ERROR", "Failed to write to write-ahead log!");

        System.out.println();

        // ========================================================================
        // STYLE 2: The Clean Pipe Minimalist
        // Places the time zone cleanly inside the center metadata column.
        // ========================================================================
        System.out.println("--- STYLE 2: CLEAN MINIMALIST ---\n");

        String styleMinimal = "%C %N %c%S | %G%T %Z%c | %M";

        logger.add_format("SUCCESS", styleMinimal, Colour.GREEN);
        logger.add_format("INFO", styleMinimal, Colour.CYAN);
        logger.add_format("WARN", styleMinimal, Colour.YELLOW);
        logger.add_format("ERROR", styleMinimal, Colour.RED);

        logger.log("INFO", "Spawning background thread pool worker.");
        logger.log("SUCCESS", "User session successfully authenticated.");
        logger.log("WARN", "Deprecated API endpoint called by remote client.");
        logger.log("ERROR", "Null pointer exception intercepted!");

        System.out.println();

        // ========================================================================
        // STYLE 3: The Cloud Service Engine
        // Keeps high-precision sub-seconds and the zone contextualized right at the
        // start.
        // ========================================================================
        System.out.println("--- STYLE 3: CLOUD ENGINE (WITH METADATA) ---\n");

        String styleEngine = "%G%D %T.%ms %Z%c %C<%N>%c%S %M %G(%F:%L)%c";

        logger.add_format("SUCCESS", styleEngine, Colour.GREEN);
        logger.add_format("INFO", styleEngine, Colour.CYAN);
        logger.add_format("WARN", styleEngine, Colour.YELLOW);
        logger.add_format("ERROR", styleEngine, Colour.RED);

        logger.log("INFO", "Pinging internal microservices.");
        logger.log("SUCCESS", "Assets compiled and optimized.");
        logger.log("WARN", "Disk write latency exceeded threshold.");
        logger.log("ERROR", "Fatal handshake failure with auth token provider.");

        System.out.println("\n=====================================");
    }
}
