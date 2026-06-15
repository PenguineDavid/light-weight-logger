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
    // ========================================================================
    std::cout << "--- STYLE 1: MODERN STANDARD ---\n\n";

    std::string style_standard = "%C[%N]%c%S %G[%D %T %Z]%c -> %M";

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
    // ========================================================================
    std::cout << "--- STYLE 2: CLEAN MINIMALIST ---\n\n";

    std::string style_minimal = "%C %N %c%S | %G%T %Z%c | %M";

    logger.add_format("SUCCESS", style_minimal, Colour::GREEN);
    logger.add_format("INFO", style_minimal, Colour::CYAN);
    logger.add_format("WARN", style_minimal, Colour::YELLOW);
    logger.add_format("ERROR", style_minimal, Colour::RED);

    logger.log("INFO", "Spawning background thread pool worker.");
    logger.log("SUCCESS", "User session successfully authenticated.");
    logger.log("WARN", "Deprecated API endpoint called by remote client.");
    logger.log("ERROR", "Null pointer exception intercepted!");

    std::cout << "\n";

    // ========================================================================
    // STYLE 3: The Cloud Service Engine
    // Keeps high-precision sub-seconds and the zone contextualized right at the start.
    // ========================================================================
    std::cout << "--- STYLE 3: CLOUD ENGINE (WITH METADATA) ---\n\n";

    std::string style_engine = "%G%D %T.%ms %Z%c %C<%N>%c%S %M %G(%F:%L)%c";

    logger.add_format("SUCCESS", style_engine, Colour::GREEN);
    logger.add_format("INFO", style_engine, Colour::CYAN);
    logger.add_format("WARN", style_engine, Colour::YELLOW);
    logger.add_format("ERROR", style_engine, Colour::RED);

    logger.log("INFO", "Pinging internal microservices.");
    logger.log("SUCCESS", "Assets compiled and optimized.");
    logger.log("WARN", "Disk write latency exceeded threshold.");
    logger.log("ERROR", "Fatal handshake failure with auth token provider.");

    std::cout << "\n=====================================\n";
    return 0;
}