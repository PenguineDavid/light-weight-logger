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
#include <iomanip>
#include <source_location>
#include <string_view>
#include <thread>
#include <algorithm>

namespace Colour
{
    constexpr std::string_view RESET = "\033[0m";
    constexpr std::string_view BLACK = "\033[30m";
    constexpr std::string_view RED = "\033[31m";
    constexpr std::string_view GREEN = "\033[32m";
    constexpr std::string_view YELLOW = "\033[33m";
    constexpr std::string_view BLUE = "\033[34m";
    constexpr std::string_view MAGENTA = "\033[35m";
    constexpr std::string_view CYAN = "\033[36m";
    constexpr std::string_view WHITE = "\033[37m";
    constexpr std::string_view GREY = "\033[90m";
}

class Logger
{
private:
    std::string time_format = "au";
    std::unordered_map<std::string, std::string> formats;
    std::unordered_map<std::string, std::string_view> format_colours;
    size_t max_name_length = 0;

    void print_current_time()
    {
        auto now = std::chrono::system_clock::now();
        auto in_time_t = std::chrono::system_clock::to_time_t(now);
        std::cout << std::put_time(std::localtime(&in_time_t), "%X"); // HH:MM:SS
    }

    void print_current_date()
    {
        auto now = std::chrono::system_clock::now();
        auto in_time_t = std::chrono::system_clock::to_time_t(now);

        if (time_format == "au")
        {
            std::cout << std::put_time(std::localtime(&in_time_t), "%d/%m/%Y"); // DD/MM/YYYY
            return;
        }
        std::cout << std::put_time(std::localtime(&in_time_t), "%m/%d/%Y"); // YYYY/MM/DD
    }

    void print_current_milliseconds()
    {
        auto now = std::chrono::system_clock::now();
        auto duration = now.time_since_epoch();
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(duration) % 1000;
        std::cout << std::setfill('0') << std::setw(3) << ms.count();
    }

    // NEW: Helper to extract the local system's active time zone name/abbreviation
    void print_current_timezone()
    {
        auto now = std::chrono::system_clock::now();
        auto in_time_t = std::chrono::system_clock::to_time_t(now);
        // Note: Use "%z" instead of "%Z" if you prefer numeric offsets like +1000
        std::cout << std::put_time(std::localtime(&in_time_t), "%Z");
    }

    void handle_specifier(size_t *i, const std::string &format_name, const std::string &message, const std::source_location &location, const std::string &fmt)
    {
        char specifier = fmt[*i + 1];

        switch (specifier)
        {
            // === SEMANTIC COLOR FLAGS ===
            case 'C':
                if (auto it = format_colours.find(format_name); it != format_colours.end())
                {
                    std::cout << it->second;
                }
                (*i)++;
                break;

            case 'G':
                std::cout << Colour::GREY;
                (*i)++;
                break;

            case 'c':
                std::cout << Colour::RESET;
                (*i)++;
                break;

            // === DYNAMIC PADDING ===
            case 'S':
                if (format_name.length() < max_name_length)
                {
                    size_t padding_needed = max_name_length - format_name.length();
                    std::cout << std::string(padding_needed, ' ');
                }
                (*i)++;
                break;

            // === METADATA FLAGS ===
            case 'T':
                print_current_time();
                (*i)++;
                break;

            case 'D':
                print_current_date();
                (*i)++;
                break;

            case 'Z': // %Z: System Time Zone name or abbreviation
                print_current_timezone();
                (*i)++;
                break;

            case 'm':
                if (*i + 2 < fmt.length() && fmt[*i + 2] == 's')
                {
                    print_current_milliseconds();
                    (*i) += 2;
                }
                else
                {
                    std::cout << fmt[*i];
                }
                break;

            case 't':
                std::cout << std::this_thread::get_id();
                (*i)++;
                break;

            case 'N':
                std::cout << format_name;
                (*i)++;
                break;

            case 'M':
                std::cout << message;
                (*i)++;
                break;

            case '%':
                std::cout << '%';
                (*i)++;
                break;

            case 'F': {
                std::string file = location.file_name();
                std::cout << (file.empty() ? "UnknownFile" : file);
                (*i) += 2;
                break;
            }

            case 'L':
            {
                uint_least32_t line = location.line();

                if (line == 0)
                {
                    std::cout << "unknown_line";
                }
                else
                {
                    std::cout << line;
                }

                (*i) += 2; // Fixed: Jump past both '%' and 'L'
                break;
            }

            case 'f': {
                std::string func = location.function_name();
                std::cout << (func.empty() ? "unknown_method" : func);
                (*i) += 2;
                break;
            }

            default:
                std::cout << fmt[*i];
                break;
        }
    }

public:
    void add_format(const std::string &name, const std::string &format_string, std::string_view level_colour = Colour::WHITE)
    {
        formats[name] = format_string;
        format_colours[name] = level_colour;
        max_name_length = std::max(max_name_length, name.length());
    }

    void change_date_format(std::string type)
    {
        if (type == "au" || type == "us")
        {
            time_format = type;
        }
    }

    void log(const std::string &format_name, const std::string &message, const std::source_location location = std::source_location::current())
    {
        auto it = formats.find(format_name);
        if (it == formats.end())
        {
            std::cout << "[UNREGISTERED] " << message << "\n";
            return;
        }

        const std::string &fmt = it->second;

        for (size_t i = 0; i < fmt.length(); ++i)
        {
            if (fmt[i] == '%' && i + 1 < fmt.length())
            {
                handle_specifier(&i, format_name, message, location, fmt);
            }
            else
            {
                std::cout << fmt[i];
            }
        }

        std::cout << Colour::RESET << "\n";
    }
};