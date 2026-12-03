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

#pragma once

#include <iostream>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>
#include <mutex>
#include <source_location>
#include <string_view>
#include <memory>
#include <sstream>
#include <functional>
#include <type_traits>
#include <utility>
#include <cstddef>
#include <ios>
#include <ctime>
#include <optional>

namespace Colour
{
    constexpr std::string_view RESET   = "\033[0m";
    constexpr std::string_view BLACK   = "\033[30m";
    constexpr std::string_view RED     = "\033[31m";
    constexpr std::string_view GREEN   = "\033[32m";
    constexpr std::string_view YELLOW  = "\033[33m";
    constexpr std::string_view BLUE    = "\033[34m";
    constexpr std::string_view MAGENTA = "\033[35m";
    constexpr std::string_view CYAN    = "\033[36m";
    constexpr std::string_view WHITE   = "\033[37m";
    constexpr std::string_view GREY    = "\033[90m";
}

class Logger;
class context;

// ============================================================
// Internal context storage entry
// ============================================================
struct LoggerContextEntry
{
    std::string name;
    std::function<std::string()> render; // returns the rendered value
    std::size_t id = 0;                  // unique id for scoped removal
    std::string colour;                  // empty = no colour override
};

// Helper trait used to decide whether a pointer should be lazily dereferenced.
template<typename T, typename = void>
struct logger_is_streamable : std::false_type {};

template<typename T>
struct logger_is_streamable<T, std::void_t<decltype(
    std::declval<std::ostream&>() << std::declval<const T&>()
)>> : std::true_type {};

// ============================================================
// RAII scoped context
//
//   auto ctx = logger.begin_context("INFO", "connection", id);
//   // ... context active here ...
//   // automatically removed when ctx leaves scope (or ctx.pop() is called)
// ============================================================
class context
{
private:
    Logger* logger = nullptr;
    std::string format_name;
    std::string context_name;
    std::size_t context_id = 0;
    bool active = false;

    friend class Logger;

    context(Logger* logger_instance, std::string fmt, std::string name, std::size_t id);

public:
    context() = default;

    ~context();

    context(const context&) = delete;
    context& operator=(const context&) = delete;

    context(context&& other) noexcept;
    context& operator=(context&& other) noexcept;

    // Explicit early removal (idempotent).
    void pop();
};

class loggertask
{
private:
    struct TaskNode;

    // Snapshot of a task context captured at log time.
    struct ContextSnapshot
    {
        std::string name;
        std::string value;
        std::string colour;
    };

    struct TaskEntry
    {
        bool child = false;
        std::string message;
        std::shared_ptr<TaskNode> task;

        // Snapshot of the task's context chain at log time.
        std::vector<ContextSnapshot> contexts;
    };

    struct TaskNode
    {
        std::string format_name;
        std::string message;
        std::weak_ptr<TaskNode> parent;
        std::vector<TaskEntry> entries;
        size_t active_children = 0;
        bool ended = false;
        bool rendered = false;

        // Task-local contexts (inherited by children at creation time).
        std::vector<LoggerContextEntry> contexts;
    };

    Logger *logger = nullptr;
    std::shared_ptr<TaskNode> node;

    loggertask(Logger *logger_instance, std::shared_ptr<TaskNode> task_node);

    static void render_entries(
        const std::shared_ptr<TaskNode> &task_node,
        std::string &output,
        const std::string &prefix,
        std::string_view colour,
        bool colour_enabled
    );

    friend class Logger;

public:
    loggertask() = default;

    ~loggertask();

    loggertask(const loggertask &) = delete;

    loggertask &operator=(const loggertask &) = delete;

    loggertask(loggertask &&other) noexcept;

    loggertask &operator=(loggertask &&other) noexcept;

    void log(const std::string &message);

    loggertask begin(const std::string &message);

    // Attach a context to this task. Inherited by children created afterwards.
    // `colour` is optional; when empty, no colour override is emitted.
    // Defined at the bottom of this header (needs Logger to be complete).
    template<typename T>
    void add_context(const std::string &name, T &&value, std::string_view colour = {});

    void end(
        const std::source_location location = std::source_location::current()
    );
};

class Logger
{
private:
    enum class TokenType
    {
        Literal,         // Static characters like "[", "]", " -> "
        Colour,          // %C
        GreyColour,      // %G
        ResetColour,     // %c
        Padding,         // %S
        Time,            // %T
        Date,            // %D
        Timezone,        // %Z
        Milliseconds,    // %ms
        ThreadId,        // %t
        LogLevelName,    // %N
        Message,         // %M
        PercentSign,     // %%
        SourceFile,      // %F
        SourceLine,      // %L
        SourceFunction,  // %f
        Contexts         // %con
    };

    struct LogToken
    {
        TokenType type;
        std::string value; // Literal text, or space flags for Contexts ("L"/"T")

        LogToken(TokenType token_type, std::string token_value = {})
            : type(token_type), value(std::move(token_value))
        {
        }
    };

    std::ostream* output_stream = &std::cout; // default to cout
    std::ofstream file_stream;                // owned file sink (empty unless set_file was called)
    bool colour_enabled = true;               // suppress ANSI escapes (guarded by task_mutex)
    mutable std::mutex output_mutex;          // guards stream writes
    mutable std::mutex task_mutex;            // guards task tree / format tables / contexts

    std::string time_format = "au";           // au: DD/MM/YYYY us: MM/DD/YYYY
    std::unordered_map<std::string, std::vector<LogToken>> formats;   // tokens per format
    std::unordered_map<std::string, std::string> format_colours;      // colour per format (owned copy)
    std::unordered_map<std::string, bool> format_toggles;             // enable/disable flag per format
    size_t max_name_length = 0;                                       // for column alignment

    // ---- Context storage ------------------------------------------------
    std::unordered_map<std::string, std::vector<LoggerContextEntry>> persistent_contexts;
    std::unordered_map<std::string, std::vector<LoggerContextEntry>> one_shot_contexts;
    std::size_t next_context_id = 1;

    // ---- Global context storage (applies to every format) ---------------
    std::vector<LoggerContextEntry> global_contexts;
    std::vector<LoggerContextEntry> global_one_shot_contexts;

    // ==============
    // Helper methods
    // ==============

    // One reading of the clock, shared by every time token in a log call so
    // %T, %D, %ms and %Z can never disagree with each other.
    struct TimeSnapshot
    {
        std::tm tm{};
        int ms = 0;
    };

    static TimeSnapshot take_time_snapshot();

    // method to print the time for %T
    static void print_current_time(std::ostream &stream, const TimeSnapshot &snap);

    // method to print the date for %D, formatted based on the time_format
    void print_current_date(std::ostream &stream, const TimeSnapshot &snap) const;

    // print milliseconds used for %ms (and restore previous stream fill character)
    static void print_current_milliseconds(std::ostream &stream, const TimeSnapshot &snap);

    // print local time zone for %Z
    static void print_current_timezone(std::ostream &stream, const TimeSnapshot &snap);

    // Remove a context by unique id (used by scoped `context`).
    void remove_context_by_id(const std::string &format_name, std::size_t id);

    friend class loggertask;
    friend class context;

public:
    Logger() = default;

    ~Logger();

    // Retained for API compatibility. Logging is synchronous now, so there is
    // nothing to drain: this is a no-op.
    void flush();

    // set_enable to enable / disable a specific log type
    void set_enable(const std::string &name, bool enabled);

    // ============================================================
    // Context API
    // ============================================================

    // Turn any streamable value into a deferred renderer. Raw pointers
    // (excluding char*/void*) are dereferenced at render time, so you can
    // pass a live address and have its current value captured at log time.
    // char* / const char* are copied immediately, like std::string.
    template<typename T>
    static std::function<std::string()> make_context_renderer(T &&value)
    {
        using Decayed = std::decay_t<T>;

        if constexpr (std::is_pointer_v<Decayed>)
        {
            using Pointee = std::remove_cv_t<std::remove_pointer_t<Decayed>>;

            if constexpr (std::is_same_v<Pointee, char>)
            {
                // C strings are copied now, like std::string values, so the
                // caller's buffer may die or change before the line is logged.
                Decayed c_string = value;
                std::string stored = c_string == nullptr ? std::string("null") : std::string(c_string);

                return [stored]() -> std::string
                {
                    return stored;
                };
            }
            else if constexpr (!std::is_same_v<Pointee, void> &&
                               logger_is_streamable<Pointee>::value)
            {
                auto ptr = value;

                return [ptr]() -> std::string
                {
                    if (ptr == nullptr)
                    {
                        return "null";
                    }

                    std::ostringstream os;
                    os << *ptr;
                    return os.str();
                };
            }
            else
            {
                // Treat as a plain value (void* and non-streamable pointees).
                Decayed stored = value;

                return [stored]() -> std::string
                {
                    std::ostringstream os;
                    os << stored;
                    return os.str();
                };
            }
        }
        else
        {
            Decayed stored = std::forward<T>(value);

            return [stored]() -> std::string
            {
                std::ostringstream os;
                os << stored;
                return os.str();
            };
        }
    }

    // Persistent context: stays attached to the format until removed.
    // `colour` is optional; when empty, no colour override is emitted and the
    // context renders in whatever colour is currently active.
    template<typename T>
    void add_context(const std::string &format_name, const std::string &name, T &&value,
                     std::string_view colour = {})
    {
        std::lock_guard<std::mutex> lock(task_mutex);

        auto render = make_context_renderer(std::forward<T>(value));
        auto &vec = persistent_contexts[format_name];

        std::string colour_storage(colour);

        for (auto &entry : vec)
        {
            if (entry.name == name)
            {
                entry.render = std::move(render);
                entry.colour = std::move(colour_storage);
                entry.id = next_context_id++;
                return;
            }
        }

        vec.push_back({name, std::move(render), next_context_id++, std::move(colour_storage)});
    }

    // Remove a persistent context by name.
    void remove_context(const std::string &format_name, const std::string &name);

    // Scoped context: removed automatically when the returned object dies.
    template<typename T>
    context begin_context(const std::string &format_name, const std::string &name, T &&value,
                          std::string_view colour = {})
    {
        std::lock_guard<std::mutex> lock(task_mutex);

        auto render = make_context_renderer(std::forward<T>(value));
        std::size_t id = next_context_id++;

        persistent_contexts[format_name].push_back(
            {name, std::move(render), id, std::string(colour)}
        );

        return context(this, format_name, name, id);
    }

    // One-shot context: lives for exactly one matching log call.
    template<typename T>
    void add_context_once(const std::string &format_name, const std::string &name, T &&value,
                          std::string_view colour = {})
    {
        std::lock_guard<std::mutex> lock(task_mutex);

        auto render = make_context_renderer(std::forward<T>(value));
        auto &vec = one_shot_contexts[format_name];

        std::string colour_storage(colour);

        for (auto &entry : vec)
        {
            if (entry.name == name)
            {
                entry.render = std::move(render);
                entry.colour = std::move(colour_storage);
                return;
            }
        }

        vec.push_back({name, std::move(render), 0, std::move(colour_storage)});
    }

    // ------------------------------------------------------------
    // Global contexts: not bound to a single format name.
    //
    // They render on every registered format that has a %con token, and on
    // the final line of every task. If a format-specific context has the same
    // name as a global one, the format-specific one wins for that format.
    // ------------------------------------------------------------

    // Global persistent context: stays attached to every format until removed
    // with remove_global_context. Re-adding the same name replaces the value.
    template<typename T>
    void add_global_context(const std::string &name, T &&value, std::string_view colour = {})
    {
        std::lock_guard<std::mutex> lock(task_mutex);

        auto render = make_context_renderer(std::forward<T>(value));
        std::string colour_storage(colour);

        for (auto &entry : global_contexts)
        {
            if (entry.name == name)
            {
                entry.render = std::move(render);
                entry.colour = std::move(colour_storage);
                entry.id = next_context_id++;
                return;
            }
        }

        global_contexts.push_back({name, std::move(render), next_context_id++, std::move(colour_storage)});
    }

    // Global one-shot context: lives for exactly one log call of any format,
    // then is discarded. The next log call (whatever its level) consumes it.
    template<typename T>
    void add_global_context_once(const std::string &name, T &&value, std::string_view colour = {})
    {
        std::lock_guard<std::mutex> lock(task_mutex);

        auto render = make_context_renderer(std::forward<T>(value));
        std::string colour_storage(colour);

        for (auto &entry : global_one_shot_contexts)
        {
            if (entry.name == name)
            {
                entry.render = std::move(render);
                entry.colour = std::move(colour_storage);
                return;
            }
        }

        global_one_shot_contexts.push_back({name, std::move(render), 0, std::move(colour_storage)});
    }

    // Remove a global persistent context by name.
    void remove_global_context(const std::string &name);

    // ============================================================
    // Format registration
    // ============================================================

    // add_format steps through the format string and builds the tokens
    void add_format(const std::string &name, const std::string &format_string, std::string_view level_colour = Colour::WHITE);

    // public setter for the output stream
    void set_output_stream(std::ostream& stream);

    // Redirect all log output to a file. Mode defaults to append.
    // Returns false if the file could not be opened. A previous set_file sink is
    // closed first, so on failure output falls back to std::cout in that case.
    bool set_file(const std::string& path, std::ios::openmode mode = std::ios::app);

    // Close any open file and go back to std::cout
    void set_console();

    // Toggle ANSI escape sequences on/off
    void set_colour_enabled(bool enabled);

    // quick public method to change private date format string
    void change_date_format(std::string type);

    loggertask begin_main(const std::string &format_name, const std::string &message);

    void log(const std::string &format_name, const std::string &message, const std::source_location location = std::source_location::current());
};

// ============================================================
// Template definitions that require Logger to be complete
// ============================================================

template<typename T>
void loggertask::add_context(const std::string &name, T &&value, std::string_view colour)
{
    if (logger == nullptr || node == nullptr)
    {
        return;
    }

    std::lock_guard<std::mutex> lock(logger->task_mutex);

    if (node->ended)
    {
        return;
    }

    auto render = Logger::make_context_renderer(std::forward<T>(value));
    node->contexts.push_back({name, std::move(render), 0, std::string(colour)});
}