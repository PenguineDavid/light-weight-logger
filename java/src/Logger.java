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

import java.io.FileOutputStream;
import java.io.IOException;
import java.io.OutputStreamWriter;
import java.io.PrintWriter;
import java.nio.charset.StandardCharsets;
import java.time.ZonedDateTime;
import java.time.format.DateTimeFormatter;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Objects;
import java.util.function.Supplier;

/**
 * Format-string driven terminal logger (Java 21+).
 *
 * <p>Format strings are compiled once, in {@link #addFormat}, into a token list. {@link #log}
 * only walks that list. See the README for the full specifier table.
 *
 * <p>Concurrency: two locks. {@code stateLock} guards formats, contexts, tasks and flags and is
 * held while a line is built. {@code outputLock} guards the sink and is held only while the
 * finished line is written. Every public method is safe to call from any thread, including
 * registering levels while other threads log.
 *
 * <p>Context suppliers run while {@code stateLock} is held, so a supplier must not call back
 * into the logger.
 */
public final class Logger
{
    // ------------------------------------------------------------------
    // Tokens
    // ------------------------------------------------------------------
    private enum TokenType
    {
        LITERAL,
        COLOUR,
        GREY,
        RESET,
        PADDING,
        TIME,
        DATE,
        TIMEZONE,
        MILLISECONDS,
        THREAD_ID,
        LEVEL_NAME,
        MESSAGE,
        PERCENT,
        SOURCE_FILE,
        SOURCE_LINE,
        SOURCE_FUNCTION,
        CONTEXTS
    }

    private static final class Token
    {
        final TokenType type;
        String text;        // literal text, null for every other token
        boolean lead;       // CONTEXTS: emit a leading space
        boolean trail;      // CONTEXTS: emit a trailing space

        Token(TokenType type)
        {
            this(type, null);
        }

        Token(TokenType type, String text)
        {
            this.type = type;
            this.text = text;
        }
    }

    // ------------------------------------------------------------------
    // Storage
    // ------------------------------------------------------------------
    private static final class Entry
    {
        final String name;
        Supplier<String> render;
        String colour;      // null = no colour override
        long id;            // unique id for scoped removal

        Entry(String name, Supplier<String> render, String colour, long id)
        {
            this.name = name;
            this.render = render;
            this.colour = colour;
            this.id = id;
        }
    }

    private static final class Format
    {
        final String name;
        boolean registered;     // false for slots created only by context calls
        boolean enabled = true;
        String colour = Colour.WHITE;
        Token[] tokens = new Token[0];
        boolean needsSource;    // any of %F %L %f present
        final List<Entry> persistent = new ArrayList<>();
        final List<Entry> oneShot = new ArrayList<>();

        Format(String name)
        {
            this.name = name;
        }
    }

    private record Snapshot(String name, String value, String colour)
    {
    }

    private static final class TaskEntry
    {
        final TaskNode child;               // non-null for a sub-task
        final String message;
        final List<Snapshot> contexts;      // task contexts captured at log time

        TaskEntry(TaskNode child, String message, List<Snapshot> contexts)
        {
            this.child = child;
            this.message = message;
            this.contexts = contexts;
        }
    }

    private static final class TaskNode
    {
        final String formatName;
        final String message;
        final TaskNode parent;
        final List<TaskEntry> entries = new ArrayList<>();
        final List<Entry> contexts = new ArrayList<>();
        int activeChildren;
        boolean ended;
        boolean rendered;

        TaskNode(String formatName, String message, TaskNode parent)
        {
            this.formatName = formatName;
            this.message = message;
            this.parent = parent;
        }
    }

    // ------------------------------------------------------------------
    // Constants
    // ------------------------------------------------------------------
    private static final String TREE_LAST = "\u2514\u2500 ";
    private static final String TREE_MID = "\u251C\u2500 ";
    private static final String TREE_PIPE = "\u2502  ";

    private static final DateTimeFormatter TIME_FORMAT = DateTimeFormatter.ofPattern("HH:mm:ss", Locale.ROOT);
    private static final DateTimeFormatter DATE_AU = DateTimeFormatter.ofPattern("dd/MM/yyyy", Locale.ROOT);
    private static final DateTimeFormatter DATE_US = DateTimeFormatter.ofPattern("MM/dd/yyyy", Locale.ROOT);
    private static final DateTimeFormatter ZONE_FORMAT = DateTimeFormatter.ofPattern("z", Locale.ROOT);

    private static final StackWalker WALKER = StackWalker.getInstance();
    private static final String SELF = Logger.class.getName();

    // ------------------------------------------------------------------
    // State
    // ------------------------------------------------------------------
    private final Object stateLock = new Object();
    private final Object outputLock = new Object();

    private PrintWriter output = consoleWriter();   // guarded by outputLock
    private PrintWriter ownedFile;                  // guarded by outputLock

    private boolean colourEnabled = true;           // guarded by stateLock
    private boolean usDate = false;
    private int maxNameLength = 0;
    private long nextContextId = 1;

    private final Map<String, Format> formats = new HashMap<>();
    private final List<Entry> globalPersistent = new ArrayList<>();
    private final List<Entry> globalOneShot = new ArrayList<>();

    public Logger()
    {
    }

    private static PrintWriter consoleWriter()
    {
        return new PrintWriter(new OutputStreamWriter(System.out, System.out.charset()), true);
    }

    // ==================================================================
    // Configuration
    // ==================================================================

    /** Registers a level with the default (white) colour. */
    public void addFormat(String name, String formatString)
    {
        addFormat(name, formatString, Colour.WHITE);
    }

    /**
     * Registers a named level. Registering the same name again replaces its format and colour.
     * Contexts already attached to the name are kept. A null colour means white.
     */
    public void addFormat(String name, String formatString, CharSequence levelColour)
    {
        Objects.requireNonNull(name, "name");
        Objects.requireNonNull(formatString, "formatString");

        Token[] tokens = compileFormat(formatString);
        String colour = levelColour == null ? Colour.WHITE : levelColour.toString();
        boolean needsSource = false;

        for (Token token : tokens)
        {
            if (token.type == TokenType.SOURCE_FILE
                    || token.type == TokenType.SOURCE_LINE
                    || token.type == TokenType.SOURCE_FUNCTION)
            {
                needsSource = true;
            }
        }

        synchronized (stateLock)
        {
            Format f = formatGet(name);
            f.tokens = tokens;
            f.colour = colour;
            f.needsSource = needsSource;
            f.registered = true;
            maxNameLength = Math.max(maxNameLength, name.length());
        }
    }

    /** Enables or disables a level. Disabled levels log nothing and consume no one-shot contexts. */
    public void setEnable(String name, boolean enabled)
    {
        Objects.requireNonNull(name, "name");

        synchronized (stateLock)
        {
            formatGet(name).enabled = enabled;
        }
    }

    /** Accepts "au" (DD/MM/YYYY, default) or "us" (MM/DD/YYYY). Anything else is ignored. */
    public void changeDateFormat(String type)
    {
        if ("au".equals(type) || "us".equals(type))
        {
            synchronized (stateLock)
            {
                usDate = "us".equals(type);
            }
        }
    }

    /** Turns ANSI escape output on or off. Context and tree colours are suppressed as well. */
    public void setColourEnabled(boolean enabled)
    {
        synchronized (stateLock)
        {
            colourEnabled = enabled;
        }
    }

    /**
     * Redirects output to a writer. The logger never closes a writer you pass in. A file opened
     * by {@link #setFile} is closed first.
     *
     * @throws IllegalArgumentException if stream is null
     */
    public void setOutputStream(PrintWriter stream)
    {
        if (stream == null)
        {
            throw new IllegalArgumentException("stream must not be null");
        }

        synchronized (outputLock)
        {
            closeOwnedFile(stream);
            output = stream;
        }
    }

    /**
     * Opens a file and logs to it. Returns false and leaves the current output unchanged if the
     * file cannot be opened.
     */
    public boolean setFile(String path, boolean append)
    {
        Objects.requireNonNull(path, "path");

        PrintWriter file;

        try
        {
            file = new PrintWriter(new OutputStreamWriter(new FileOutputStream(path, append), StandardCharsets.UTF_8));
        }
        catch (IOException | SecurityException e)
        {
            return false;
        }

        synchronized (outputLock)
        {
            closeOwnedFile(file);
            ownedFile = file;
            output = file;
        }

        return true;
    }

    /** Closes any file opened by {@link #setFile} and goes back to System.out. */
    public void setConsole()
    {
        synchronized (outputLock)
        {
            closeOwnedFile(null);
            output = consoleWriter();
        }
    }

    /** Flushes the current sink. Output is already flushed after every line. */
    public void flush()
    {
        synchronized (outputLock)
        {
            output.flush();
        }
    }

    // outputLock must be held
    private void closeOwnedFile(PrintWriter keep)
    {
        if (ownedFile != null && ownedFile != keep)
        {
            ownedFile.close();
        }

        ownedFile = null;
    }

    // stateLock must be held
    private Format formatGet(String name)
    {
        return formats.computeIfAbsent(name, Format::new);
    }

    // ==================================================================
    // Format compiler
    // ==================================================================
    private static Token[] compileFormat(String fs)
    {
        List<Token> list = new ArrayList<>();
        StringBuilder lit = new StringBuilder();
        int len = fs.length();

        for (int i = 0; i < len; ++i)
        {
            char ch = fs.charAt(i);

            if (ch != '%' || i + 1 >= len)
            {
                lit.append(ch);
                continue;
            }

            flushLiteral(list, lit);

            switch (fs.charAt(i + 1))
            {
                case 'C' -> { list.add(new Token(TokenType.COLOUR)); i++; }
                case 'G' -> { list.add(new Token(TokenType.GREY)); i++; }
                case 'S' -> { list.add(new Token(TokenType.PADDING)); i++; }
                case 'T' -> { list.add(new Token(TokenType.TIME)); i++; }
                case 'D' -> { list.add(new Token(TokenType.DATE)); i++; }
                case 'Z' -> { list.add(new Token(TokenType.TIMEZONE)); i++; }
                case 't' -> { list.add(new Token(TokenType.THREAD_ID)); i++; }
                case 'N' -> { list.add(new Token(TokenType.LEVEL_NAME)); i++; }
                case 'M' -> { list.add(new Token(TokenType.MESSAGE)); i++; }
                case '%' -> { list.add(new Token(TokenType.PERCENT)); i++; }
                case 'F' -> { list.add(new Token(TokenType.SOURCE_FILE)); i++; }
                case 'L' -> { list.add(new Token(TokenType.SOURCE_LINE)); i++; }
                case 'f' -> { list.add(new Token(TokenType.SOURCE_FUNCTION)); i++; }

                case 'c' ->
                {
                    // %con must be checked before plain %c
                    if (i + 3 < len && fs.charAt(i + 2) == 'o' && fs.charAt(i + 3) == 'n')
                    {
                        list.add(new Token(TokenType.CONTEXTS));
                        i += 3;
                    }
                    else
                    {
                        list.add(new Token(TokenType.RESET));
                        i++;
                    }
                }

                case 'm' ->
                {
                    if (i + 2 < len && fs.charAt(i + 2) == 's')
                    {
                        list.add(new Token(TokenType.MILLISECONDS));
                        i += 2;
                    }
                    else
                    {
                        lit.append('%'); // a lone %m is literal text
                    }
                }

                default -> lit.append('%'); // unknown specifier, keep raw
            }
        }

        flushLiteral(list, lit);

        // %con steals one space from the literal on either side and re-emits it
        // only when at least one context is present.
        for (int i = 0; i < list.size(); ++i)
        {
            Token token = list.get(i);

            if (token.type != TokenType.CONTEXTS)
            {
                continue;
            }

            if (i > 0 && list.get(i - 1).type == TokenType.LITERAL)
            {
                Token prev = list.get(i - 1);

                if (!prev.text.isEmpty() && prev.text.charAt(prev.text.length() - 1) == ' ')
                {
                    prev.text = prev.text.substring(0, prev.text.length() - 1);
                    token.lead = true;
                }
            }

            if (i + 1 < list.size() && list.get(i + 1).type == TokenType.LITERAL)
            {
                Token next = list.get(i + 1);

                if (!next.text.isEmpty() && next.text.charAt(0) == ' ')
                {
                    next.text = next.text.substring(1);
                    token.trail = true;
                }
            }
        }

        return list.toArray(new Token[0]);
    }

    private static void flushLiteral(List<Token> list, StringBuilder lit)
    {
        if (lit.length() > 0)
        {
            list.add(new Token(TokenType.LITERAL, lit.toString()));
            lit.setLength(0);
        }
    }

    // ==================================================================
    // Contexts
    // ==================================================================
    private static Supplier<String> renderer(Object value)
    {
        if (value instanceof Supplier<?> supplier)
        {
            return () -> String.valueOf(supplier.get());
        }

        // Plain values are rendered now, like a copy in the C and C++ ports.
        String snapshot = String.valueOf(value);
        return () -> snapshot;
    }

    private static String colourOrNull(CharSequence colour)
    {
        return (colour == null || colour.length() == 0) ? null : colour.toString();
    }

    private static void upsert(List<Entry> list, String name, Supplier<String> render, String colour, long id)
    {
        for (Entry e : list)
        {
            if (e.name.equals(name))
            {
                e.render = render;
                e.colour = colour;
                e.id = id;
                return;
            }
        }

        list.add(new Entry(name, render, colour, id));
    }

    // ---- Per-level contexts ---------------------------------------------

    /** Persistent context: stays on the level until removed. Re-adding a name replaces it. */
    public void addContext(String formatName, String name, Object value)
    {
        addContext(formatName, name, value, null);
    }

    public void addContext(String formatName, String name, Object value, CharSequence colour)
    {
        Objects.requireNonNull(formatName, "formatName");
        Objects.requireNonNull(name, "name");

        Supplier<String> render = renderer(value);
        String c = colourOrNull(colour);

        synchronized (stateLock)
        {
            upsert(formatGet(formatName).persistent, name, render, c, nextContextId++);
        }
    }

    /** Lazy variant: the supplier is called each time a line is logged. */
    public void addContext(String formatName, String name, Supplier<?> value)
    {
        addContext(formatName, name, (Object) value, null);
    }

    public void addContext(String formatName, String name, Supplier<?> value, CharSequence colour)
    {
        addContext(formatName, name, (Object) value, colour);
    }

    /** One-shot context: lives for exactly one log call on that level. */
    public void addContextOnce(String formatName, String name, Object value)
    {
        addContextOnce(formatName, name, value, null);
    }

    public void addContextOnce(String formatName, String name, Object value, CharSequence colour)
    {
        Objects.requireNonNull(formatName, "formatName");
        Objects.requireNonNull(name, "name");

        Supplier<String> render = renderer(value);
        String c = colourOrNull(colour);

        synchronized (stateLock)
        {
            upsert(formatGet(formatName).oneShot, name, render, c, 0);
        }
    }

    public void addContextOnce(String formatName, String name, Supplier<?> value)
    {
        addContextOnce(formatName, name, (Object) value, null);
    }

    public void addContextOnce(String formatName, String name, Supplier<?> value, CharSequence colour)
    {
        addContextOnce(formatName, name, (Object) value, colour);
    }

    /** Removes a persistent context by name. */
    public void removeContext(String formatName, String name)
    {
        synchronized (stateLock)
        {
            Format f = formats.get(formatName);

            if (f != null)
            {
                f.persistent.removeIf(e -> e.name.equals(name));
            }
        }
    }

    /**
     * Scoped context: removed when the returned {@link Scope} is closed. Use try-with-resources.
     * Unlike {@link #addContext}, this always appends, even if the name already exists.
     */
    public Scope beginContext(String formatName, String name, Object value)
    {
        return beginContext(formatName, name, value, null);
    }

    public Scope beginContext(String formatName, String name, Object value, CharSequence colour)
    {
        Objects.requireNonNull(formatName, "formatName");
        Objects.requireNonNull(name, "name");

        Supplier<String> render = renderer(value);
        String c = colourOrNull(colour);

        synchronized (stateLock)
        {
            long id = nextContextId++;
            formatGet(formatName).persistent.add(new Entry(name, render, c, id));
            return new Scope(formatName, id);
        }
    }

    public Scope beginContext(String formatName, String name, Supplier<?> value)
    {
        return beginContext(formatName, name, (Object) value, null);
    }

    public Scope beginContext(String formatName, String name, Supplier<?> value, CharSequence colour)
    {
        return beginContext(formatName, name, (Object) value, colour);
    }

    // ---- Global contexts ------------------------------------------------

    /**
     * Global persistent context: applies to every level that has a %con token. A level-specific
     * context of the same name overrides it for that level.
     */
    public void addGlobalContext(String name, Object value)
    {
        addGlobalContext(name, value, null);
    }

    public void addGlobalContext(String name, Object value, CharSequence colour)
    {
        Objects.requireNonNull(name, "name");

        Supplier<String> render = renderer(value);
        String c = colourOrNull(colour);

        synchronized (stateLock)
        {
            upsert(globalPersistent, name, render, c, nextContextId++);
        }
    }

    public void addGlobalContext(String name, Supplier<?> value)
    {
        addGlobalContext(name, (Object) value, null);
    }

    public void addGlobalContext(String name, Supplier<?> value, CharSequence colour)
    {
        addGlobalContext(name, (Object) value, colour);
    }

    /** Global one-shot context: consumed by the next line logged on any level. */
    public void addGlobalContextOnce(String name, Object value)
    {
        addGlobalContextOnce(name, value, null);
    }

    public void addGlobalContextOnce(String name, Object value, CharSequence colour)
    {
        Objects.requireNonNull(name, "name");

        Supplier<String> render = renderer(value);
        String c = colourOrNull(colour);

        synchronized (stateLock)
        {
            upsert(globalOneShot, name, render, c, 0);
        }
    }

    public void addGlobalContextOnce(String name, Supplier<?> value)
    {
        addGlobalContextOnce(name, (Object) value, null);
    }

    public void addGlobalContextOnce(String name, Supplier<?> value, CharSequence colour)
    {
        addGlobalContextOnce(name, (Object) value, colour);
    }

    /** Removes a global persistent context by name. */
    public void removeGlobalContext(String name)
    {
        synchronized (stateLock)
        {
            globalPersistent.removeIf(e -> e.name.equals(name));
        }
    }

    /** Handle for a scoped context. Closing it more than once is harmless. */
    public final class Scope implements AutoCloseable
    {
        private final String formatName;
        private final long id;
        private boolean active = true;

        private Scope(String formatName, long id)
        {
            this.formatName = formatName;
            this.id = id;
        }

        /** Removes the context now (idempotent). */
        public void pop()
        {
            synchronized (stateLock)
            {
                if (!active)
                {
                    return;
                }

                active = false;

                Format f = formats.get(formatName);

                if (f != null)
                {
                    f.persistent.removeIf(e -> e.id == id);
                }
            }
        }

        @Override
        public void close()
        {
            pop();
        }
    }

    // ==================================================================
    // Logging
    // ==================================================================

    /**
     * Emits a log line. An unregistered level prints "[UNREGISTERED]" followed by the message.
     * The source location for %F, %L and %f is the first stack frame outside this library, and
     * is only resolved when the level's format actually uses one of those tokens.
     */
    public void log(String formatName, String message)
    {
        emit(formatName, message == null ? "" : message);
    }

    private static StackWalker.StackFrame callSite()
    {
        return WALKER.walk(frames -> frames
                .filter(frame ->
                {
                    String cls = frame.getClassName();
                    return !(cls.equals(SELF) || cls.startsWith(SELF + "$"));
                })
                .findFirst()
                .orElse(null));
    }

    private void emit(String formatName, String message)
    {
        StringBuilder sb = new StringBuilder(128);

        synchronized (stateLock)
        {
            Format f = formatName == null ? null : formats.get(formatName);

            if (f == null || !f.registered)
            {
                sb.append("[UNREGISTERED] ").append(message).append('\n');
            }
            else
            {
                if (!f.enabled)
                {
                    return;
                }

                // One reading of the clock per line, only if a token needs it.
                ZonedDateTime now = null;
                StackWalker.StackFrame site = null;
                boolean siteResolved = false;

                for (Token tok : f.tokens)
                {
                    switch (tok.type)
                    {
                        case LITERAL -> sb.append(tok.text);
                        case COLOUR -> { if (colourEnabled) { sb.append(f.colour); } }
                        case GREY -> { if (colourEnabled) { sb.append(Colour.GREY); } }
                        case RESET -> { if (colourEnabled) { sb.append(Colour.RESET); } }

                        case PADDING ->
                        {
                            for (int n = f.name.length(); n < maxNameLength; ++n)
                            {
                                sb.append(' ');
                            }
                        }

                        case TIME, DATE, TIMEZONE, MILLISECONDS ->
                        {
                            if (now == null)
                            {
                                now = ZonedDateTime.now();
                            }

                            switch (tok.type)
                            {
                                case TIME -> sb.append(TIME_FORMAT.format(now));
                                case DATE -> sb.append((usDate ? DATE_US : DATE_AU).format(now));
                                case TIMEZONE -> sb.append(ZONE_FORMAT.format(now));
                                default ->
                                {
                                    int ms = now.getNano() / 1_000_000;

                                    if (ms < 100) { sb.append('0'); }
                                    if (ms < 10) { sb.append('0'); }

                                    sb.append(ms);
                                }
                            }
                        }

                        case THREAD_ID -> sb.append(Thread.currentThread().threadId());
                        case LEVEL_NAME -> sb.append(f.name);
                        case MESSAGE -> sb.append(message);
                        case PERCENT -> sb.append('%');

                        case SOURCE_FILE, SOURCE_LINE, SOURCE_FUNCTION ->
                        {
                            if (!siteResolved)
                            {
                                site = f.needsSource ? callSite() : null;
                                siteResolved = true;
                            }

                            switch (tok.type)
                            {
                                case SOURCE_FILE ->
                                {
                                    String file = site == null ? null : site.getFileName();
                                    sb.append(file == null || file.isEmpty() ? "UnknownFile" : file);
                                }
                                case SOURCE_LINE ->
                                {
                                    int line = site == null ? 0 : site.getLineNumber();

                                    if (line <= 0) { sb.append("unknown_line"); }
                                    else { sb.append(line); }
                                }
                                default ->
                                {
                                    String method = site == null ? null : site.getMethodName();
                                    sb.append(method == null || method.isEmpty() ? "unknown_method" : method);
                                }
                            }
                        }

                        case CONTEXTS -> renderContexts(f, tok, sb);
                    }
                }

                // One-shot contexts only live for one log call. Global one-shots are
                // consumed by whichever enabled, registered level logs first.
                f.oneShot.clear();
                globalOneShot.clear();

                boolean endsWithReset = f.tokens.length > 0
                        && f.tokens[f.tokens.length - 1].type == TokenType.RESET;

                if (colourEnabled && !endsWithReset)
                {
                    sb.append(Colour.RESET);
                }

                sb.append('\n');
            }
        }

        synchronized (outputLock)
        {
            output.print(sb.toString());
            output.flush();
        }
    }

    // stateLock must be held
    private void renderContexts(Format f, Token tok, StringBuilder sb)
    {
        List<Entry> parts = new ArrayList<>();

        // Order: global persistent, global one-shot, level persistent, level one-shot.
        // A level-specific context with the same name hides the global one.
        collectGlobals(globalPersistent, f, parts);
        collectGlobals(globalOneShot, f, parts);
        parts.addAll(f.persistent);
        parts.addAll(f.oneShot);

        // The leading space is always emitted so the column after it stays
        // aligned whether or not contexts exist.
        if (tok.lead)
        {
            sb.append(' ');
        }

        for (int k = 0; k < parts.size(); ++k)
        {
            Entry e = parts.get(k);

            if (k > 0)
            {
                sb.append(' ');
            }

            boolean hasColour = colourEnabled && e.colour != null;

            if (hasColour)
            {
                sb.append(e.colour);
            }

            sb.append('[').append(e.name).append(": ").append(e.render.get()).append(']');

            if (hasColour)
            {
                sb.append(Colour.RESET);
            }
        }

        // Trailing space only when contexts actually exist.
        if (!parts.isEmpty() && tok.trail)
        {
            sb.append(' ');
        }
    }

    private static void collectGlobals(List<Entry> globals, Format f, List<Entry> out)
    {
        for (Entry g : globals)
        {
            if (!hasContext(f, g.name))
            {
                out.add(g);
            }
        }
    }

    private static boolean hasContext(Format f, String name)
    {
        for (Entry e : f.persistent)
        {
            if (e.name.equals(name))
            {
                return true;
            }
        }

        for (Entry e : f.oneShot)
        {
            if (e.name.equals(name))
            {
                return true;
            }
        }

        return false;
    }

    // ==================================================================
    // Tasks
    // ==================================================================

    /**
     * Starts a root task. The whole tree is emitted as one log call on {@code formatName} when
     * the root and all of its children have ended. A task that is never ended is never emitted.
     * Use try-with-resources to end a task automatically.
     */
    public Task beginMain(String formatName, String message)
    {
        Objects.requireNonNull(formatName, "formatName");
        return new Task(new TaskNode(formatName, message == null ? "" : message, null));
    }

    /** A node in a task tree. All methods are no-ops once the task has ended. */
    public final class Task implements AutoCloseable
    {
        private final TaskNode node;    // null for the inert task returned by begin() on an ended parent

        private Task(TaskNode node)
        {
            this.node = node;
        }

        /** Adds a message line to this task. */
        public void log(String message)
        {
            if (node == null)
            {
                return;
            }

            synchronized (stateLock)
            {
                if (node.ended)
                {
                    return;
                }

                // Snapshot the task's current contexts so each line carries the
                // contexts that were active when it was logged.
                List<Snapshot> snaps = new ArrayList<>(node.contexts.size());

                for (Entry ctx : node.contexts)
                {
                    snaps.add(new Snapshot(ctx.name, ctx.render.get(), ctx.colour));
                }

                node.entries.add(new TaskEntry(null, message == null ? "" : message, snaps));
            }
        }

        /** Starts a sub-task. It inherits this task's contexts as they are right now. */
        public Task begin(String message)
        {
            if (node == null)
            {
                return new Task(null);
            }

            synchronized (stateLock)
            {
                if (node.ended)
                {
                    return new Task(null);
                }

                TaskNode child = new TaskNode(node.formatName, message == null ? "" : message, node);
                child.contexts.addAll(node.contexts);

                node.entries.add(new TaskEntry(child, null, null));
                node.activeChildren++;

                return new Task(child);
            }
        }

        /** Attaches a context to this task. Sub-tasks created afterwards inherit it. */
        public void addContext(String name, Object value)
        {
            addContext(name, value, null);
        }

        public void addContext(String name, Object value, CharSequence colour)
        {
            Objects.requireNonNull(name, "name");

            if (node == null)
            {
                return;
            }

            Supplier<String> render = renderer(value);
            String c = colourOrNull(colour);

            synchronized (stateLock)
            {
                if (!node.ended)
                {
                    node.contexts.add(new Entry(name, render, c, 0));
                }
            }
        }

        public void addContext(String name, Supplier<?> value)
        {
            addContext(name, (Object) value, null);
        }

        public void addContext(String name, Supplier<?> value, CharSequence colour)
        {
            addContext(name, (Object) value, colour);
        }

        /**
         * Ends this task. When the root and all of its children have ended, the whole tree is
         * emitted as a single log call. Ending twice is harmless.
         */
        public void end()
        {
            if (node == null)
            {
                return;
            }

            String formatName = null;
            String rendered = null;

            synchronized (stateLock)
            {
                if (node.ended)
                {
                    return;
                }

                node.ended = true;

                // Walk upwards: a node is finished when it has ended and all of its
                // children are finished. The root finishing triggers the render.
                TaskNode root = null;
                TaskNode current = node;

                while (current != null && current.ended && current.activeChildren == 0 && !current.rendered)
                {
                    current.rendered = true;

                    TaskNode parent = current.parent;

                    if (parent == null)
                    {
                        root = current;
                        break;
                    }

                    if (parent.activeChildren > 0)
                    {
                        parent.activeChildren--;
                    }

                    current = parent;
                }

                if (root != null)
                {
                    // Look up the colour associated with this log format (e.g. INFO -> GREEN)
                    Format f = formats.get(root.formatName);
                    String colour = f != null ? f.colour : Colour.WHITE;

                    StringBuilder sb = new StringBuilder(root.message);
                    renderEntries(root, sb, "", colour, colourEnabled);

                    formatName = root.formatName;
                    rendered = sb.toString();
                }
            }

            if (rendered != null)
            {
                emit(formatName, rendered);
            }
        }

        /** Same as {@link #end()}, so a task can be used in try-with-resources. */
        @Override
        public void close()
        {
            end();
        }
    }

    private static void renderEntries(TaskNode node, StringBuilder out, String prefix, String colour,
                                      boolean colourOn)
    {
        for (int i = 0; i < node.entries.size(); ++i)
        {
            TaskEntry entry = node.entries.get(i);
            boolean last = i + 1 == node.entries.size();

            out.append('\n');

            // Tree structure: prefix + branch glyphs in the log-level colour
            if (colourOn)
            {
                out.append(colour);
            }

            out.append(prefix).append(last ? TREE_LAST : TREE_MID);

            // Message content: always grey, regardless of depth or type.
            if (colourOn)
            {
                out.append(Colour.RESET).append(Colour.GREY);
            }

            if (entry.child != null)
            {
                out.append(entry.child.message);
                renderEntries(entry.child, out, prefix + (last ? "   " : TREE_PIPE), colour, colourOn);
            }
            else
            {
                // Task-local contexts are emitted inline, before the message.
                for (Snapshot snap : entry.contexts)
                {
                    boolean hasColour = colourOn && snap.colour() != null;

                    if (hasColour)
                    {
                        out.append(snap.colour());
                    }

                    out.append('[').append(snap.name()).append(": ").append(snap.value()).append("] ");

                    if (hasColour)
                    {
                        // Restore the grey that was set for the message content.
                        out.append(Colour.RESET).append(Colour.GREY);
                    }
                }

                out.append(entry.message);
            }
        }
    }
}