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

using System;
using include; // Replaces Java's "import include.Logger;" and "import include.Colour;"

namespace src
{
    public class Program
    {
        public static void Main(string[] args)
        {
            Logger logger = new Logger();

            // ========================================================================
            // STYLE 1: The Modern Standard
            // Appends the time zone abbreviation directly after the time inside the
            // brackets.
            // ========================================================================
            Console.WriteLine("--- STYLE 1: MODERN STANDARD ---\n");

            string styleStandard = "%C[%N]%c%S %G[%D %T %Z]%c -> %M";

            // Methods mapped cleanly to C# PascalCase naming conventions
            logger.AddFormat("SUCCESS", styleStandard, Colour.GREEN);
            logger.AddFormat("INFO", styleStandard, Colour.CYAN);
            logger.AddFormat("WARN", styleStandard, Colour.YELLOW);
            logger.AddFormat("ERROR", styleStandard, Colour.RED);

            logger.Log("INFO", "Initializing core subsystem components.");
            logger.Log("SUCCESS", "Database connection established smoothly.");
            logger.Log("WARN", "High memory usage detected on node cluster.");
            logger.Log("ERROR", "Failed to write to write-ahead log!");

            Console.WriteLine();

            // ========================================================================
            // STYLE 2: The Clean Pipe Minimalist
            // Places the time zone cleanly inside the center metadata column.
            // ========================================================================
            Console.WriteLine("--- STYLE 2: CLEAN MINIMALIST ---\n");

            string styleMinimal = "%C %N %c%S | %G%T %Z%c | %M";

            logger.AddFormat("SUCCESS", styleMinimal, Colour.GREEN);
            logger.AddFormat("INFO", styleMinimal, Colour.CYAN);
            logger.AddFormat("WARN", styleMinimal, Colour.YELLOW);
            logger.AddFormat("ERROR", styleMinimal, Colour.RED);

            logger.Log("INFO", "Spawning background thread pool worker.");
            logger.Log("SUCCESS", "User session successfully authenticated.");
            logger.Log("WARN", "Deprecated API endpoint called by remote client.");
            logger.Log("ERROR", "Null pointer exception intercepted!");

            Console.WriteLine();

            // ========================================================================
            // STYLE 3: The Cloud Service Engine
            // Keeps high-precision sub-seconds and the zone contextualized right at the
            // start.
            // ========================================================================
            Console.WriteLine("--- STYLE 3: CLOUD ENGINE (WITH METADATA) ---\n");

            string styleEngine = "%G%D %T.%ms %Z%c %C<%N>%c%S %M %G(%F:%L)%c";

            logger.AddFormat("SUCCESS", styleEngine, Colour.GREEN);
            logger.AddFormat("INFO", styleEngine, Colour.CYAN);
            logger.AddFormat("WARN", styleEngine, Colour.YELLOW);
            logger.AddFormat("ERROR", styleEngine, Colour.RED);

            logger.Log("INFO", "Pinging internal microservices.");
            logger.Log("SUCCESS", "Assets compiled and optimized.");
            logger.Log("WARN", "Disk write latency exceeded threshold.");
            logger.Log("ERROR", "Fatal handshake failure with auth token provider.");

            Console.WriteLine("\n=====================================");
        }
    }
}
