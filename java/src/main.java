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

package src;

import include.Colour;
import include.Logger;

public class Main {
    public static void Main(String[] args) {
        Logger logger = new Logger();
        String styleStandard = "%C[%N]%c%S %G[%D %T %Z]%c -> %M";
        String styleMinimal = "%C %N %c%S | %G%T %Z%c | %M";
        String styleEngine = "%G%D %T.%ms %Z%c %C<%N>%c%S %M %G(%F:%L)%c";

        // STYLE 1: The modern standard, with the time zone inside the metadata brackets.
        System.out.println("--- STYLE 1: MODERN STANDARD ---\n");
        addFormats(logger, styleStandard);
        logStandardMessages(logger);

        // STYLE 2: A clean minimalist layout with centered metadata columns.
        System.out.println("\n--- STYLE 2: CLEAN MINIMALIST ---\n");
        addFormats(logger, styleMinimal);
        logger.log("INFO", "Spawning background thread pool worker.");
        logger.log("SUCCESS", "User session successfully authenticated.");
        logger.log("WARN", "Deprecated API endpoint called by remote client.");
        logger.log("ERROR", "Null pointer exception intercepted!");

        // STYLE 3: Cloud-engine layout with milliseconds and source metadata.
        System.out.println("\n--- STYLE 3: CLOUD ENGINE (WITH METADATA) ---\n");
        addFormats(logger, styleEngine);
        logger.log("INFO", "Pinging internal microservices.");
        logger.log("SUCCESS", "Assets compiled and optimized.");
        logger.log("WARN", "Disk write latency exceeded threshold.");
        logger.log("ERROR", "Fatal handshake failure with auth token provider.");

        System.out.println("\n=====================================");
    }

    private static void addFormats(Logger logger, String format) {
        logger.addFormat("SUCCESS", format, Colour.GREEN);
        logger.addFormat("INFO", format, Colour.CYAN);
        logger.addFormat("WARN", format, Colour.YELLOW);
        logger.addFormat("ERROR", format, Colour.RED);
    }

    private static void logStandardMessages(Logger logger) {
        logger.log("INFO", "Initializing core subsystem components.");
        logger.log("SUCCESS", "Database connection established smoothly.");
        logger.log("WARN", "High memory usage detected on node cluster.");
        logger.log("ERROR", "Failed to write to write-ahead log!");
    }
}
