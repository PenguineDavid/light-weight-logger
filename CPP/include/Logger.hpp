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
#include <string>
#include <unordered_map>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <vector>
#include <mutex>
#include <source_location>
#include <string_view>
#include <thread>
#include <algorithm>
#include <utility>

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

class Logger
{
private:
    enum class TokenType 
    {
        Literal,          // Static characters like "[", "]", " -> "
        Colour,           // %C
        GreyColour,       // %G
        ResetColour,      // %c
        Padding,          // %S
        Time,             // %T
        Date,             // %D
        Timezone,         // %Z
        Milliseconds,     // %ms
        ThreadId,         // %t
        LogLevelName,     // %N
        Message,          // %M
        PercentSign,      // %%
        SourceFile,       // %F
        SourceLine,       // %L
        SourceFunction    // %f
    };
    
    struct LogToken 
    {
        TokenType type;
        std::string value; // Stores the actual text if type is 'Literal'

        LogToken(TokenType token_type, std::string token_value = {})
            : type(token_type), value(std::move(token_value)) {}
    };

    std::ostream* output_stream = &std::cout; // default to cout
    mutable std::mutex output_mutex;          // guards the entire log() call

    std::string time_format = "au"; // au: DD/MM/YYYY us: YYYY/MM/DD

    std::unordered_map<std::string, std::vector<LogToken>> formats;   // unordered_map holding the log tokens for a given format(key)
    std::unordered_map<std::string, std::string_view> format_colours; // unordered_map associating a format(key) with a log colour
    
    size_t max_name_length = 0; // variable to handle column alignment

    // ==============
    // Helper methods
    // ==============
    
    // method to print the current system time with chrono for %T
    void print_current_time()
    {
        auto now = std::chrono::system_clock::now();
        auto in_time_t = std::chrono::system_clock::to_time_t(now);
        struct tm tm_buf;  // local buffer on the stack -> thread-safe!
        
        #ifdef _WIN32
        localtime_s(&tm_buf, &in_time_t);
        #else
        localtime_r(&in_time_t, &tm_buf);
        #endif
        
        (*output_stream) << std::put_time(&tm_buf, "%X");
    }

    // method to print the local date that also formats based on the time_format
    void print_current_date()
    {
        auto now = std::chrono::system_clock::now();
        auto in_time_t = std::chrono::system_clock::to_time_t(now);
        struct tm tm_buf;

        #ifdef _WIN32
        localtime_s(&tm_buf, &in_time_t);
        #else
        localtime_r(&in_time_t, &tm_buf);
        #endif

        if (time_format == "au")
        {
            (*output_stream) << std::put_time(&tm_buf, "%d/%m/%Y");
            return;
        }
        (*output_stream) << std::put_time(&tm_buf, "%m/%d/%Y");
    }

    // print milliseconds used for %ms
    void print_current_milliseconds()
    {
        auto now = std::chrono::system_clock::now();
        auto duration = now.time_since_epoch();
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(duration) % 1000;
        (*output_stream) << std::setfill('0') << std::setw(3) << ms.count();
    }

    // print local time zone for %Z
    void print_current_timezone()
    {
        auto now = std::chrono::system_clock::now();
        auto in_time_t = std::chrono::system_clock::to_time_t(now);
        struct tm tm_buf;

        #ifdef _WIN32
        localtime_s(&tm_buf, &in_time_t);
        #else
        localtime_r(&in_time_t, &tm_buf);
        #endif

        (*output_stream) << std::put_time(&tm_buf, "%Z");
    }

public:
    // add_format steps through the format string and builds the tokens 
    void add_format(const std::string &name, const std::string &format_string, std::string_view level_colour = Colour::WHITE)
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
                    case 'C': compiled_tokens.push_back({TokenType::Colour}); i++; break;
                    case 'G': compiled_tokens.push_back({TokenType::GreyColour}); i++; break;
                    case 'c': compiled_tokens.push_back({TokenType::ResetColour}); i++; break;
                    case 'S': compiled_tokens.push_back({TokenType::Padding}); i++; break;
                    case 'T': compiled_tokens.push_back({TokenType::Time}); i++; break;
                    case 'D': compiled_tokens.push_back({TokenType::Date}); i++; break;
                    case 'Z': compiled_tokens.push_back({TokenType::Timezone}); i++; break;
                    case 't': compiled_tokens.push_back({TokenType::ThreadId}); i++; break;
                    case 'N': compiled_tokens.push_back({TokenType::LogLevelName}); i++; break;
                    case 'M': compiled_tokens.push_back({TokenType::Message}); i++; break;
                    case '%': compiled_tokens.push_back({TokenType::PercentSign}); i++; break;
                    case 'F': compiled_tokens.push_back({TokenType::SourceFile}); i++; break;
                    case 'L': compiled_tokens.push_back({TokenType::SourceLine}); i++; break;
                    case 'f': compiled_tokens.push_back({TokenType::SourceFunction}); i++; break;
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

        std::lock_guard<std::mutex> lock(output_mutex);
        format_colours[name] = level_colour;
        max_name_length = std::max(max_name_length, name.length());
        formats[name] = std::move(compiled_tokens);
    }

    // public setter for the output steam 
    void set_output_stream(std::ostream& stream) 
    {
        std::lock_guard<std::mutex> lock(output_mutex);
        output_stream = &stream;
    }

    // quick public method to change private date format string

    void change_date_format(std::string type)
    {
        if (type == "au" || type == "us")
        {
            std::lock_guard<std::mutex> lock(output_mutex);
            time_format = type;
        }
    }

    void log(const std::string &format_name, const std::string &message, const std::source_location location = std::source_location::current())
    {
        // Lock the entire log operation, including shared state reads (thread-safe).
        std::lock_guard<std::mutex> lock(output_mutex);

        auto it = formats.find(format_name);
        if (it == formats.end())
        {
            (*output_stream) << "[UNREGISTERED] " << message << "\n";
            return;
        }

        const std::vector<LogToken> &tokens = it->second;
        std::string_view level_colour = format_colours[format_name]; 

        // log through all the tokens
        for (const auto &token : tokens)
        {   
            // switch based on token type
            switch (token.type)
            {
                case TokenType::Literal:
                    (*output_stream) << token.value;
                    break;

                case TokenType::Colour:
                    (*output_stream) << level_colour;
                    break;

                case TokenType::GreyColour:
                    (*output_stream) << Colour::GREY;
                    break;

                case TokenType::ResetColour:
                    (*output_stream) << Colour::RESET;
                    break;

                case TokenType::Padding:
                    if (format_name.length() < max_name_length) 
                    {
                        (*output_stream) << std::string(max_name_length - format_name.length(), ' ');
                    }
                    break;

                case TokenType::Time:
                    print_current_time();
                    break;

                case TokenType::Date:
                    print_current_date();
                    break;

                case TokenType::Timezone:
                    print_current_timezone();
                    break;

                case TokenType::Milliseconds:
                    print_current_milliseconds();
                    break;

                case TokenType::ThreadId:
                    (*output_stream) << std::this_thread::get_id();
                    break;

                case TokenType::LogLevelName:
                    (*output_stream) << format_name;
                    break;

                case TokenType::Message:
                    (*output_stream) << message;
                    break;

                case TokenType::PercentSign:
                    (*output_stream) << '%';
                    break;

                case TokenType::SourceFile: {
                    const char* file = location.file_name();
                    if (file == nullptr || file[0] == '\0') 
                    {
                        (*output_stream) << "UnknownFile";
                    } 
                    else 
                    {
                        (*output_stream) << file;
                    }

                    // yes ik I can use std::cout << ((file == nullptr || file[0] == '\0') ? "UnknownFile" : file); but no one can read that so
                    break;
                }

                case TokenType::SourceLine:
                    if (location.line() == 0) 
                    {
                        (*output_stream) << "unknown_line";
                    }
                    else 
                    {
                        (*output_stream) << location.line();
                    }
                    
                    // can also probably use a ternary operator here but screw you
                    break;

                case TokenType::SourceFunction: {
                    const char* func = location.function_name();
                    if (func == nullptr || func[0] == '\0') 
                    {
                        (*output_stream) << "unknown_method";
                    } 
                    else 
                    {
                        (*output_stream) << func;
                    }

                    // yes ik I can do std::cout << ((func == nullptr || func[0] == '\0') ? "unknown_method" : func); but no one can read that so
                    break;
                }
            }
        }

        (*output_stream) << Colour::RESET << "\n";
    }
};