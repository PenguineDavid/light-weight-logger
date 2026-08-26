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

import java.io.PrintWriter;
import java.nio.file.Path;
import java.time.ZonedDateTime;
import java.time.format.DateTimeFormatter;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;

public class Logger {
    private enum TokenType {
        LITERAL,          // Static text such as "[", "]", and " -> "
        COLOUR,           // %C
        GREY_COLOUR,      // %G
        RESET_COLOUR,     // %c
        PADDING,          // %S
        TIME,             // %T
        DATE,             // %D
        TIMEZONE,         // %Z
        MILLISECONDS,     // %ms
        THREAD_ID,        // %t
        LOG_LEVEL_NAME,   // %N
        MESSAGE,          // %M
        PERCENT_SIGN,     // %%
        SOURCE_FILE,      // %F
        SOURCE_LINE,      // %L
        SOURCE_FUNCTION   // %f
    }

    // A compiled format token avoids reparsing the format on every log call.
    private static final class LogToken {
        private final TokenType type;
        private final String value; // Literal token text; other tokens use an empty value.

        private LogToken(TokenType type) {
            this(type, "");
        }

        private LogToken(TokenType type, String value) {
            this.type = type;
            this.value = value;
        }
    }

    private PrintWriter outputStream = new PrintWriter(System.out, true);
    private final Object outputLock = new Object();
    private String timeFormat = "au";
    private final Map<String, List<LogToken>> formats = new HashMap<>(); // Compiled format tokens by name.
    private final Map<String, String> formatColours = new HashMap<>();
    private int maxNameLength;

    public void addFormat(String name, String formatString) {
        addFormat(name, formatString, Colour.WHITE);
    }

    public void addFormat(String name, String formatString, String levelColour) {
        List<LogToken> compiledTokens = compileFormat(formatString);

        synchronized (outputLock) {
            formatColours.put(name, levelColour);
            maxNameLength = Math.max(maxNameLength, name.length());
            formats.put(name, compiledTokens);
        }
    }

    private static List<LogToken> compileFormat(String formatString) {
        List<LogToken> compiledTokens = new ArrayList<>();
        StringBuilder literalBuffer = new StringBuilder();

        // Parse each format once when it is registered, rather than on every log call.
        for (int i = 0; i < formatString.length(); i++) {
            if (formatString.charAt(i) != '%' || i + 1 >= formatString.length()) {
                literalBuffer.append(formatString.charAt(i));
                continue;
            }

            // Flush normal text collected before this format specifier.
            flushLiteral(compiledTokens, literalBuffer);
            char specifier = formatString.charAt(i + 1);
            switch (specifier) {
                case 'C' -> { compiledTokens.add(new LogToken(TokenType.COLOUR)); i++; }
                case 'G' -> { compiledTokens.add(new LogToken(TokenType.GREY_COLOUR)); i++; }
                case 'c' -> { compiledTokens.add(new LogToken(TokenType.RESET_COLOUR)); i++; }
                case 'S' -> { compiledTokens.add(new LogToken(TokenType.PADDING)); i++; }
                case 'T' -> { compiledTokens.add(new LogToken(TokenType.TIME)); i++; }
                case 'D' -> { compiledTokens.add(new LogToken(TokenType.DATE)); i++; }
                case 'Z' -> { compiledTokens.add(new LogToken(TokenType.TIMEZONE)); i++; }
                case 't' -> { compiledTokens.add(new LogToken(TokenType.THREAD_ID)); i++; }
                case 'N' -> { compiledTokens.add(new LogToken(TokenType.LOG_LEVEL_NAME)); i++; }
                case 'M' -> { compiledTokens.add(new LogToken(TokenType.MESSAGE)); i++; }
                case '%' -> { compiledTokens.add(new LogToken(TokenType.PERCENT_SIGN)); i++; }
                case 'F' -> { compiledTokens.add(new LogToken(TokenType.SOURCE_FILE)); i++; }
                case 'L' -> { compiledTokens.add(new LogToken(TokenType.SOURCE_LINE)); i++; }
                case 'f' -> { compiledTokens.add(new LogToken(TokenType.SOURCE_FUNCTION)); i++; }
                case 'm' -> {
                    if (i + 2 < formatString.length() && formatString.charAt(i + 2) == 's') {
                        compiledTokens.add(new LogToken(TokenType.MILLISECONDS));
                        i += 2;
                    } else {
                        literalBuffer.append('%');
                    }
                }
                default -> literalBuffer.append('%');
            }
        }

        // Flush any normal text left at the end of the format.
        flushLiteral(compiledTokens, literalBuffer);
        return compiledTokens;
    }

    private static void flushLiteral(List<LogToken> tokens, StringBuilder literalBuffer) {
        if (literalBuffer.length() > 0) {
            tokens.add(new LogToken(TokenType.LITERAL, literalBuffer.toString()));
            literalBuffer.setLength(0);
        }
    }

    public void setOutputStream(PrintWriter stream) {
        if (stream == null) {
            throw new IllegalArgumentException("Output stream cannot be null.");
        }
        synchronized (outputLock) {
            outputStream = stream;
        }
    }

    public void changeDateFormat(String format) {
        if (format.equals("au") || format.equals("us")) {
            synchronized (outputLock) {
                timeFormat = format;
            }
        }
    }

    public void log(String formatName, String message) {
        // Keep one complete log entry together when several threads share the logger.
        synchronized (outputLock) {
            List<LogToken> tokens = formats.get(formatName);
            if (tokens == null) {
                outputStream.println("[UNREGISTERED] " + message);
                return;
            }

            ZonedDateTime now = ZonedDateTime.now();
            // Find the caller frame to provide %F, %L, and %f metadata.
            StackWalker.StackFrame source = StackWalker.getInstance().walk(frames -> frames
                    .filter(frame -> !frame.getClassName().equals(Logger.class.getName()))
                    .findFirst()
                    .orElse(null));

            for (LogToken token : tokens) {
                switch (token.type) {
                    case LITERAL -> outputStream.print(token.value);
                    case COLOUR -> outputStream.print(formatColours.getOrDefault(formatName, Colour.WHITE));
                    case GREY_COLOUR -> outputStream.print(Colour.GREY);
                    case RESET_COLOUR -> outputStream.print(Colour.RESET);
                    case PADDING -> outputStream.print(" ".repeat(Math.max(0, maxNameLength - formatName.length())));
                    case TIME -> outputStream.print(now.format(DateTimeFormatter.ofPattern("HH:mm:ss")));
                    case DATE -> outputStream.print(now.format(DateTimeFormatter.ofPattern(
                            timeFormat.equals("au") ? "dd/MM/yyyy" : "MM/dd/yyyy")));
                    case TIMEZONE -> outputStream.print(now.format(DateTimeFormatter.ofPattern("z", Locale.ROOT)));
                    case MILLISECONDS -> outputStream.print(now.format(DateTimeFormatter.ofPattern("SSS")));
                    case THREAD_ID -> outputStream.print(Thread.currentThread().threadId());
                    case LOG_LEVEL_NAME -> outputStream.print(formatName);
                    case MESSAGE -> outputStream.print(message);
                    case PERCENT_SIGN -> outputStream.print('%');
                    // fine ternary operators I just want to stop typing now
                    case SOURCE_FILE -> outputStream.print(source == null ? "UnknownFile" : Path.of(source.getFileName()).getFileName());
                    case SOURCE_LINE -> outputStream.print(source == null ? "unknown_line" : source.getLineNumber());
                    case SOURCE_FUNCTION -> outputStream.print(source == null ? "unknown_method" : source.getMethodName());
                }
            }
            outputStream.println(Colour.RESET);
            outputStream.flush();
        }
    }
}
