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

#include "Logger.hpp"

#include <chrono>
#include <ctime>
#include <iomanip>
#include <thread>
#include <algorithm>
#include <utility>

// ============================================================
// context
// ============================================================

context::context(Logger* logger_instance, std::string fmt, std::string name, std::size_t id)
    : logger(logger_instance),
      format_name(std::move(fmt)),
      context_name(std::move(name)),
      context_id(id),
      active(true)
{
}

context::~context()
{
    pop();
}

context::context(context&& other) noexcept
    : logger(other.logger),
      format_name(std::move(other.format_name)),
      context_name(std::move(other.context_name)),
      context_id(other.context_id),
      active(other.active)
{
    other.logger = nullptr;
    other.active = false;
}

context& context::operator=(context&& other) noexcept
{
    if (this != &other)
    {
        pop();

        logger = other.logger;
        format_name = std::move(other.format_name);
        context_name = std::move(other.context_name);
        context_id = other.context_id;
        active = other.active;

        other.logger = nullptr;
        other.active = false;
    }

    return *this;
}

void context::pop()
{
    if (!active || logger == nullptr)
    {
        return;
    }

    logger->remove_context_by_id(format_name, context_id);

    active = false;
    logger = nullptr;
}

// ============================================================
// Logger helper methods
// ============================================================

// take one reading of the clock for the whole log call
Logger::TimeSnapshot Logger::take_time_snapshot()
{
    auto now = std::chrono::system_clock::now();
    auto in_time_t = std::chrono::system_clock::to_time_t(now);
    auto since_epoch = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch());

    TimeSnapshot snap;
    snap.ms = static_cast<int>(since_epoch.count() % 1000);

    #ifdef _WIN32
    localtime_s(&snap.tm, &in_time_t);
    #else
    localtime_r(&in_time_t, &snap.tm);
    #endif

    return snap;
}

// method to print the time for %T
void Logger::print_current_time(std::ostream &stream, const TimeSnapshot &snap)
{
    stream << std::put_time(&snap.tm, "%X");
}

// method to print the date for %D, formatted based on the time_format
void Logger::print_current_date(std::ostream &stream, const TimeSnapshot &snap) const
{
    if (time_format == "au")
    {
        stream << std::put_time(&snap.tm, "%d/%m/%Y");
        return;
    }

    stream << std::put_time(&snap.tm, "%m/%d/%Y");
}

// print milliseconds used for %ms (and restore previous stream fill character)
void Logger::print_current_milliseconds(std::ostream &stream, const TimeSnapshot &snap)
{
    char old_fill = stream.fill('0');
    stream << std::setw(3) << snap.ms;
    stream.fill(old_fill);
}

// print local time zone for %Z
void Logger::print_current_timezone(std::ostream &stream, const TimeSnapshot &snap)
{
    stream << std::put_time(&snap.tm, "%Z");
}

// Remove a context by unique id (used by scoped `context`).
void Logger::remove_context_by_id(const std::string &format_name, std::size_t id)
{
    std::lock_guard<std::mutex> lock(task_mutex);

    auto it = persistent_contexts.find(format_name);

    if (it == persistent_contexts.end())
    {
        return;
    }

    auto &vec = it->second;

    vec.erase(
        std::remove_if(
            vec.begin(),
            vec.end(),
            [id](const LoggerContextEntry &entry) { return entry.id == id; }
        ),
        vec.end()
    );
}

// ============================================================
// Logger public API
// ============================================================

Logger::~Logger()
{
    if (file_stream.is_open())
    {
        file_stream.close();
    }
}

void Logger::flush()
{
}

void Logger::set_enable(const std::string &name, bool enabled)
{
    std::lock_guard<std::mutex> lock(task_mutex);
    format_toggles[name] = enabled;
}

void Logger::remove_context(const std::string &format_name, const std::string &name)
{
    std::lock_guard<std::mutex> lock(task_mutex);

    auto it = persistent_contexts.find(format_name);

    if (it == persistent_contexts.end())
    {
        return;
    }

    auto &vec = it->second;

    vec.erase(
        std::remove_if(
            vec.begin(),
            vec.end(),
            [&name](const LoggerContextEntry &entry) { return entry.name == name; }
        ),
        vec.end()
    );
}

void Logger::remove_global_context(const std::string &name)
{
    std::lock_guard<std::mutex> lock(task_mutex);

    global_contexts.erase(
        std::remove_if(
            global_contexts.begin(),
            global_contexts.end(),
            [&name](const LoggerContextEntry &entry) { return entry.name == name; }
        ),
        global_contexts.end()
    );
}

void Logger::add_format(const std::string &name, const std::string &format_string, std::string_view level_colour)
{
    std::vector<LogToken> compiled_tokens;
    std::string literal_buffer = "";

    for (size_t i = 0; i < format_string.length(); ++i)
    {
        if (format_string[i] == '%' && i + 1 < format_string.length())
        {
            // Before handling the specifier, flush out any accumulated static text
            if (!literal_buffer.empty())
            {
                compiled_tokens.push_back({TokenType::Literal, literal_buffer});
                literal_buffer.clear();
            }

            char specifier = format_string[i + 1];

            switch (specifier)
            {
                case 'C':
                    compiled_tokens.push_back({TokenType::Colour});
                    i++;
                    break;

                case 'G':
                    compiled_tokens.push_back({TokenType::GreyColour});
                    i++;
                    break;

                case 'c':
                    // %con -> Contexts token (must be checked before plain %c)
                    if (i + 3 < format_string.length() &&
                        format_string[i + 2] == 'o' &&
                        format_string[i + 3] == 'n')
                    {
                        compiled_tokens.push_back({TokenType::Contexts});
                        i += 3;
                    }
                    else
                    {
                        compiled_tokens.push_back({TokenType::ResetColour});
                        i++;
                    }
                    break;

                case 'S':
                    compiled_tokens.push_back({TokenType::Padding});
                    i++;
                    break;

                case 'T':
                    compiled_tokens.push_back({TokenType::Time});
                    i++;
                    break;

                case 'D':
                    compiled_tokens.push_back({TokenType::Date});
                    i++;
                    break;

                case 'Z':
                    compiled_tokens.push_back({TokenType::Timezone});
                    i++;
                    break;

                case 't':
                    compiled_tokens.push_back({TokenType::ThreadId});
                    i++;
                    break;

                case 'N':
                    compiled_tokens.push_back({TokenType::LogLevelName});
                    i++;
                    break;

                case 'M':
                    compiled_tokens.push_back({TokenType::Message});
                    i++;
                    break;

                case '%':
                    compiled_tokens.push_back({TokenType::PercentSign});
                    i++;
                    break;

                case 'F':
                    compiled_tokens.push_back({TokenType::SourceFile});
                    i++;
                    break;

                case 'L':
                    compiled_tokens.push_back({TokenType::SourceLine});
                    i++;
                    break;

                case 'f':
                    compiled_tokens.push_back({TokenType::SourceFunction});
                    i++;
                    break;

                case 'm':
                    if (i + 2 < format_string.length() && format_string[i + 2] == 's')
                    {
                        compiled_tokens.push_back({TokenType::Milliseconds});
                        i += 2; // Skip 'm' and 's'
                    }
                    else
                    {
                        literal_buffer += '%'; // Treat a lone %m as literal text
                    }
                    break;

                default:
                    literal_buffer += format_string[i]; // Unknown specifier, keep raw
                    break;
            }
        }
        else
        {
            literal_buffer += format_string[i];
        }
    }

    // Flush remaining literal characters
    if (!literal_buffer.empty())
    {
        compiled_tokens.push_back({TokenType::Literal, literal_buffer});
    }

    // Post-process: %con steals one space from the literal on either side
    // and re-emits it only when at least one context is present. This
    // collapses the "no context" case to a single space instead of two.
    for (size_t i = 0; i < compiled_tokens.size(); ++i)
    {
        if (compiled_tokens[i].type != TokenType::Contexts)
        {
            continue;
        }

        bool has_leading = false;
        bool has_trailing = false;

        if (i > 0 && compiled_tokens[i - 1].type == TokenType::Literal)
        {
            std::string &prev = compiled_tokens[i - 1].value;

            if (!prev.empty() && prev.back() == ' ')
            {
                prev.pop_back();
                has_leading = true;
            }
        }

        if (i + 1 < compiled_tokens.size() &&
            compiled_tokens[i + 1].type == TokenType::Literal)
        {
            std::string &next = compiled_tokens[i + 1].value;

            if (!next.empty() && next.front() == ' ')
            {
                next.erase(next.begin());
                has_trailing = true;
            }
        }

        std::string flags;

        if (has_leading)  flags += 'L';
        if (has_trailing) flags += 'T';

        compiled_tokens[i].value = std::move(flags);
    }

    std::lock_guard<std::mutex> lock(task_mutex);

    format_colours[name] = std::string(level_colour);
    max_name_length = std::max(max_name_length, name.length());
    formats[name] = std::move(compiled_tokens);

    format_toggles.try_emplace(name, true);
}

void Logger::set_output_stream(std::ostream& stream)
{
    std::lock_guard<std::mutex> lock(output_mutex);
    output_stream = &stream;
}

bool Logger::set_file(const std::string& path, std::ios::openmode mode)
{
    std::lock_guard<std::mutex> lock(output_mutex);

    file_stream.close();
    file_stream.clear();
    file_stream.open(path, mode);

    if (!file_stream.is_open())
    {
        // If we were already writing to the (now-closed) file, fall back to cout
        if (output_stream == &file_stream)
        {
            output_stream = &std::cout;
        }

        return false;
    }

    output_stream = &file_stream;
    return true;
}

void Logger::set_console()
{
    std::lock_guard<std::mutex> lock(output_mutex);

    file_stream.close();
    file_stream.clear();
    output_stream = &std::cout;
}

void Logger::set_colour_enabled(bool enabled)
{
    std::lock_guard<std::mutex> lock(task_mutex);
    colour_enabled = enabled;
}

void Logger::change_date_format(std::string type)
{
    if (type == "au" || type == "us")
    {
        std::lock_guard<std::mutex> lock(task_mutex);
        time_format = type;
    }
}

loggertask Logger::begin_main(const std::string &format_name, const std::string &message)
{
    std::lock_guard<std::mutex> lock(task_mutex);

    auto task_node = std::make_shared<loggertask::TaskNode>();
    task_node->format_name = format_name;
    task_node->message = message;

    return loggertask(this, std::move(task_node));
}

void Logger::log(const std::string &format_name, const std::string &message, const std::source_location location)
{
    std::ostringstream stream;

    {
        std::lock_guard<std::mutex> lock(task_mutex);

        auto it = formats.find(format_name);

        if (it == formats.end())
        {
            stream << "[UNREGISTERED] " << message << "\n";
        }
        else
        {
            auto toggle_it = format_toggles.find(format_name);

            if (toggle_it == format_toggles.end() || !toggle_it->second)
            {
                return;
            }

            const std::vector<LogToken> &tokens = it->second;
            std::string_view level_colour = format_colours[format_name];

            // Read the clock at most once per line, and only if a token needs it.
            std::optional<TimeSnapshot> snapshot;
            auto snap = [&snapshot]() -> const TimeSnapshot &
            {
                if (!snapshot)
                {
                    snapshot = take_time_snapshot();
                }

                return *snapshot;
            };

            // log through all the tokens into memory stream
            for (const auto &token : tokens)
            {
                // switch based on token type
                switch (token.type)
                {
                    case TokenType::Literal:
                        stream << token.value;
                        break;

                    case TokenType::Colour:
                        if (colour_enabled) stream << level_colour;
                        break;

                    case TokenType::GreyColour:
                        if (colour_enabled) stream << Colour::GREY;
                        break;

                    case TokenType::ResetColour:
                        if (colour_enabled) stream << Colour::RESET;
                        break;

                    case TokenType::Padding:
                        if (format_name.length() < max_name_length)
                        {
                            stream << std::string(max_name_length - format_name.length(), ' ');
                        }
                        break;

                    case TokenType::Time:
                        print_current_time(stream, snap());
                        break;

                    case TokenType::Date:
                        print_current_date(stream, snap());
                        break;

                    case TokenType::Timezone:
                        print_current_timezone(stream, snap());
                        break;

                    case TokenType::Milliseconds:
                        print_current_milliseconds(stream, snap());
                        break;

                    case TokenType::ThreadId:
                        stream << std::this_thread::get_id();
                        break;

                    case TokenType::LogLevelName:
                        stream << format_name;
                        break;

                    case TokenType::Message:
                        stream << message;
                        break;

                    case TokenType::PercentSign:
                        stream << '%';
                        break;

                    case TokenType::SourceFile:
                    {
                        const char* file = location.file_name();

                        if (file == nullptr || file[0] == '\0')
                        {
                            stream << "UnknownFile";
                        }
                        else
                        {
                            stream << file;
                        }
                        break;
                    }

                    case TokenType::SourceLine:
                        if (location.line() == 0)
                        {
                            stream << "unknown_line";
                        }
                        else
                        {
                            stream << location.line();
                        }
                        break;

                    case TokenType::SourceFunction:
                    {
                        const char* func = location.function_name();

                        if (func == nullptr || func[0] == '\0')
                        {
                            stream << "unknown_method";
                        }
                        else
                        {
                            stream << func;
                        }
                        break;
                    }

                    case TokenType::Contexts:
                    {
                        // Collect the rendered contexts first so we know
                        // whether we should emit the surrounding spaces.
                        struct RenderedContext
                        {
                            std::string name;
                            std::string value;
                            std::string colour;
                        };

                        std::vector<RenderedContext> rendered;

                        auto persistent_it = persistent_contexts.find(format_name);
                        auto oneshot_it = one_shot_contexts.find(format_name);

                        // A format-specific context with the same name overrides
                        // the global one, so skip the global entry in that case.
                        auto overridden = [&](const std::string &ctx_name) -> bool
                        {
                            if (persistent_it != persistent_contexts.end())
                            {
                                for (const LoggerContextEntry &entry : persistent_it->second)
                                {
                                    if (entry.name == ctx_name)
                                    {
                                        return true;
                                    }
                                }
                            }

                            if (oneshot_it != one_shot_contexts.end())
                            {
                                for (const LoggerContextEntry &entry : oneshot_it->second)
                                {
                                    if (entry.name == ctx_name)
                                    {
                                        return true;
                                    }
                                }
                            }

                            return false;
                        };

                        // Order: global persistent, global one-shot, then
                        // format persistent, then format one-shot.
                        for (const LoggerContextEntry &entry : global_contexts)
                        {
                            if (!overridden(entry.name))
                            {
                                rendered.push_back({entry.name, entry.render(), entry.colour});
                            }
                        }

                        for (const LoggerContextEntry &entry : global_one_shot_contexts)
                        {
                            if (!overridden(entry.name))
                            {
                                rendered.push_back({entry.name, entry.render(), entry.colour});
                            }
                        }

                        if (persistent_it != persistent_contexts.end())
                        {
                            for (const LoggerContextEntry &entry : persistent_it->second)
                            {
                                rendered.push_back({entry.name, entry.render(), entry.colour});
                            }
                        }

                        if (oneshot_it != one_shot_contexts.end())
                        {
                            for (const LoggerContextEntry &entry : oneshot_it->second)
                            {
                                rendered.push_back({entry.name, entry.render(), entry.colour});
                            }
                        }

                        bool has_leading  = token.value.find('L') != std::string::npos;
                        bool has_trailing = token.value.find('T') != std::string::npos;

                        // Leading space is always emitted so the column after
                        // it stays aligned whether or not contexts exist.
                        if (has_leading)
                        {
                            stream << ' ';
                        }

                        for (size_t k = 0; k < rendered.size(); ++k)
                        {
                            if (k > 0)
                            {
                                stream << ' ';
                            }

                            bool has_colour = colour_enabled && !rendered[k].colour.empty();

                            if (has_colour)
                            {
                                stream << rendered[k].colour;
                            }

                            stream << '[' << rendered[k].name
                                   << ": " << rendered[k].value << ']';

                            if (has_colour)
                            {
                                stream << Colour::RESET;
                            }
                        }

                        // Trailing space only when contexts actually exist.
                        if (!rendered.empty() && has_trailing)
                        {
                            stream << ' ';
                        }

                        break;
                    }
                }
            }

            // One-shot contexts only live for one matching log call.
            one_shot_contexts.erase(format_name);

            // Global one-shots are consumed by whichever log call comes first.
            global_one_shot_contexts.clear();

            // Skip the auto-reset if the format already ended with one
            bool ends_with_reset = !tokens.empty() && tokens.back().type == TokenType::ResetColour;

            if (colour_enabled && !ends_with_reset)
            {
                stream << Colour::RESET;
            }

            stream << "\n";
        }
    }

    // Write directly (synchronous). Once log() returns, the message is on the stream.
    {
        std::lock_guard<std::mutex> lock(output_mutex);
        (*output_stream) << stream.str();
        output_stream->flush();
    }
}

// ============================================================
// loggertask
// ============================================================

loggertask::loggertask(Logger *logger_instance, std::shared_ptr<TaskNode> task_node)
    : logger(logger_instance), node(std::move(task_node))
{
}

loggertask::~loggertask()
{
    end();
}

loggertask::loggertask(loggertask &&other) noexcept
    : logger(other.logger), node(std::move(other.node))
{
    other.logger = nullptr;
}

loggertask &loggertask::operator=(loggertask &&other) noexcept
{
    if (this != &other)
    {
        end();

        logger = other.logger;
        node = std::move(other.node);

        other.logger = nullptr;
    }

    return *this;
}

void loggertask::log(const std::string &message)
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

    TaskEntry entry;
    entry.child = false;
    entry.message = message;

    // Snapshot the task's current context chain so each leaf carries
    // the context that was active when it was logged.
    for (const auto &ctx : node->contexts)
    {
        entry.contexts.push_back({ctx.name, ctx.render(), ctx.colour});
    }

    node->entries.push_back(std::move(entry));
}

loggertask loggertask::begin(const std::string &message)
{
    if (logger == nullptr || node == nullptr)
    {
        return {};
    }

    std::lock_guard<std::mutex> lock(logger->task_mutex);

    if (node->ended)
    {
        return {};
    }

    auto child = std::make_shared<TaskNode>();
    child->format_name = node->format_name;
    child->message = message;
    child->parent = node;

    // Children inherit the parent's context list at creation time.
    child->contexts = node->contexts;

    TaskEntry entry;
    entry.child = true;
    entry.task = child;

    node->entries.push_back(std::move(entry));
    ++node->active_children;

    return loggertask(logger, std::move(child));
}

void loggertask::render_entries(
    const std::shared_ptr<TaskNode> &task_node,
    std::string &output,
    const std::string &prefix,
    std::string_view colour,
    bool colour_enabled
)
{
    for (size_t i = 0; i < task_node->entries.size(); ++i)
    {
        const TaskEntry &entry = task_node->entries[i];
        bool last = i + 1 == task_node->entries.size();

        output += '\n';

        // Tree structure: prefix + branch glyphs in the log-level colour
        if (colour_enabled)
        {
            output += colour;
        }

        output += prefix;
        output += last ? "└─ " : "├─ ";

        // Message content: always grey, regardless of depth or type.
        if (colour_enabled)
        {
            output += Colour::RESET;
            output += Colour::GREY;
        }

        if (entry.child)
        {
            output += entry.task->message;

            std::string child_prefix = prefix;

            if (last)
            {
                child_prefix += "   ";
            }
            else
            {
                child_prefix += "│  ";
            }

            render_entries(entry.task, output, child_prefix, colour, colour_enabled);
        }
        else
        {
            // Task-local contexts are emitted inline, before the message.
            for (const auto &ctx : entry.contexts)
            {
                bool has_colour = colour_enabled && !ctx.colour.empty();

                if (has_colour)
                {
                    output += ctx.colour;
                }

                output += '[';
                output += ctx.name;
                output += ": ";
                output += ctx.value;
                output += "] ";

                if (has_colour)
                {
                    // Restore the grey that was set for the message content.
                    output += Colour::RESET;
                    output += Colour::GREY;
                }
            }

            output += entry.message;
        }
    }
}

void loggertask::end(const std::source_location location)
{
    if (logger == nullptr || node == nullptr)
    {
        return;
    }

    std::shared_ptr<TaskNode> root_to_render;
    std::string rendered_task;

    {
        std::lock_guard<std::mutex> lock(logger->task_mutex);

        if (node->ended)
        {
            return;
        }

        node->ended = true;

        std::shared_ptr<TaskNode> current = node;

        while (current != nullptr && current->ended && current->active_children == 0 && !current->rendered)
        {
            current->rendered = true;

            std::shared_ptr<TaskNode> parent = current->parent.lock();

            if (parent == nullptr)
            {
                root_to_render = current;
                break;
            }

            if (parent->active_children > 0)
            {
                --parent->active_children;
            }

            current = parent;
        }

        if (root_to_render != nullptr)
        {
            // Look up the colour associated with this log format (e.g. INFO -> GREEN)
            std::string_view colour = Colour::WHITE;

            auto colour_it = logger->format_colours.find(root_to_render->format_name);

            if (colour_it != logger->format_colours.end())
            {
                colour = colour_it->second;
            }

            rendered_task = root_to_render->message;
            render_entries(root_to_render, rendered_task, "", colour, logger->colour_enabled);
        }
    }

    if (root_to_render != nullptr)
    {
        logger->log(root_to_render->format_name, rendered_task, location);
    }
}