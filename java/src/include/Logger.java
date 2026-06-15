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

package include;

import java.util.HashMap;
import java.util.Map;
import java.time.ZonedDateTime;
import java.time.format.DateTimeFormatter;

public class Logger {
    // Private instance fields use camelCase
    private String timeFormat = "au";
    private int maxNameLength = 0;

    // Static final constants use ALL_CAPS_WITH_UNDERSCORES
    private static final Map<String, String> FORMATS = new HashMap<>();
    private static final Map<String, CharSequence> FORMAT_COLOURS = new HashMap<>();

    private void printCurrentTime() {
        ZonedDateTime now = ZonedDateTime.now();
        DateTimeFormatter formatter = DateTimeFormatter.ofPattern("HH:mm:ss");
        System.out.print(now.format(formatter));
    }

    private void printCurrentDate() {
        ZonedDateTime now = ZonedDateTime.now();
        if ("au".equals(timeFormat)) {
            DateTimeFormatter formatter = DateTimeFormatter.ofPattern("dd/MM/yyyy");
            System.out.print(now.format(formatter));
            return;
        }
        DateTimeFormatter formatter = DateTimeFormatter.ofPattern("MM/dd/yyyy");
        System.out.print(now.format(formatter));
    }

    private void printCurrentMilliseconds() {
        ZonedDateTime now = ZonedDateTime.now();
        int ms = now.getNano() / 1_000_000;
        System.out.printf("%03d", ms);
    }

    private void printCurrentTimezone() {
        ZonedDateTime now = ZonedDateTime.now();
        DateTimeFormatter formatter = DateTimeFormatter.ofPattern("z");
        System.out.print(now.format(formatter));
    }

    // Fixed naming convention to camelCase: handleSpecifier
    private int handleSpecifier(int i, String formatName, String message, String fmt, StackTraceElement callerFrame) {
        char specifier = fmt.charAt(i + 1);

        switch (specifier) {
            // === SEMANTIC COLOUR FLAGS ===
            case 'C':
                if (FORMAT_COLOURS.containsKey(formatName)) {
                    System.out.print(FORMAT_COLOURS.get(formatName));
                }
                return i + 2;

            case 'G':
                System.out.print(Colour.GREY);
                return i + 2;

            case 'c':
                System.out.print(Colour.RESET);
                return i + 2;

            // === DYNAMIC PADDING ===
            case 'S':
                if (formatName.length() < maxNameLength) {
                    int paddingNeeded = maxNameLength - formatName.length();
                    System.out.print(" ".repeat(paddingNeeded));
                }
                return i + 2;

            // === METADATA FLAGS ===
            case 'T':
                printCurrentTime();
                return i + 2;

            case 'D':
                printCurrentDate();
                return i + 2;

            case 'Z':
                printCurrentTimezone();
                return i + 2;

            case 'm':
                if (i + 2 < fmt.length() && fmt.charAt(i + 2) == 's') {
                    printCurrentMilliseconds();
                    return i + 3;
                } else {
                    System.out.print(fmt.charAt(i));
                    return i + 1;
                }

            case 't':
                System.out.print(Thread.currentThread().threadId());
                return i + 2;

            case 'N':
                System.out.print(formatName);
                return i + 2;

            case 'M':
                System.out.print(message);
                return i + 2;

            case '%':
                System.out.print('%');
                return i + 2;

            // === DYNAMIC SOURCE LOCATION RESOLUTION ===
            case 'F':
                System.out.print(callerFrame != null ? callerFrame.getFileName() : "UnknownFile.java");
                return i + 2;

            case 'L':
                System.out.print(callerFrame != null ? callerFrame.getLineNumber() : "0");
                return i + 2;

            case 'f':
                System.out.print(callerFrame != null ? callerFrame.getMethodName() : "unknownMethod");
                return i + 2;

            default:
                System.out.print(fmt.charAt(i));
                return i + 1;
        }
    }

    // Fixed naming convention to camelCase: addFormat
    public void addFormat(String name, String formatString, CharSequence levelColour) {
        FORMATS.put(name, formatString);
        FORMAT_COLOURS.put(name, levelColour);
        maxNameLength = Math.max(maxNameLength, name.length());
    }

    // Overloaded implementation mapped to matching camelCase convention
    public void addFormat(String name, String formatString) {
        addFormat(name, formatString, Colour.WHITE);
    }

    // Fixed naming convention to camelCase: changeDateFormat
    public void changeDateFormat(String type) {
        if ("au".equals(type) || "us".equals(type)) {
            this.timeFormat = type; // Fixed the broken snake_case method fragment with direct assignment
        }
    }

    // Single-pass string loop macro layout parser (camelCase)
    public void log(String formatName, String message) {
        if (!FORMATS.containsKey(formatName)) {
            System.out.println("[UNREGISTERED] " + message);
            return;
        }

        // WALKING THE STACK:
        // index 0 is getStackTrace(), index 1 is this log() function.
        // index 2 is the actual caller class/method that executed logger.log().
        StackTraceElement[] stackTrace = Thread.currentThread().getStackTrace();
        StackTraceElement callerFrame = (stackTrace.length > 2) ? stackTrace[2] : null;

        String fmt = FORMATS.get(formatName);
        int i = 0;
        while (i < fmt.length()) {
            if (fmt.charAt(i) == '%' && i + 1 < fmt.length()) {
                i = handleSpecifier(i, formatName, message, fmt, callerFrame);
            } else {
                System.out.print(fmt.charAt(i));
                i++;
            }
        }

        System.out.print(Colour.RESET + "\n");
    }
}
