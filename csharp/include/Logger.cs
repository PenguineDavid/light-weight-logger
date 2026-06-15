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
using System.Collections.Generic;
using System.Diagnostics; // Required for StackFrame and StackTrace
using System.Threading;   // Required for Thread mapping

namespace include
{
    public class Logger
    {
        // C# Naming: Private fields start with an underscore
        private string _timeFormat = "au";
        private int _maxNameLength = 0;

        // C# Naming: Constants/Statics use PascalCase. 'Map' becomes 'Dictionary'.
        private static readonly Dictionary<string, string> Formats = new();

        // Note: ReadOnlySpan<char> cannot be used inside collections on the heap.
        // We use string here, which works perfectly with our original Colour class constants.
        private static readonly Dictionary<string, string> FormatColours = new();

        private void PrintCurrentTime()
        {
            DateTimeOffset now = DateTimeOffset.Now;
            Console.Write(now.ToString("HH:mm:ss"));
        }

        private void PrintCurrentDate()
        {
            DateTimeOffset now = DateTimeOffset.Now;
            if (_timeFormat == "au")
            {
                Console.Write(now.ToString("dd/MM/yyyy"));
                return;
            }
            Console.Write(now.ToString("MM/dd/yyyy"));
        }

        private void PrintCurrentMilliseconds()
        {
            DateTimeOffset now = DateTimeOffset.Now;
            Console.Write($"{now.Millisecond:D3}");
        }

        private static void PrintCurrentTimezone()
        {
            TimeZoneInfo localZone = TimeZoneInfo.Local;
            string tzName = localZone.IsDaylightSavingTime(DateTime.Now)
                ? localZone.DaylightName
                : localZone.StandardName;

            Console.Write(tzName);
        }

        // C# Reference Types: StackFrame replaces Java's StackTraceElement
        private int HandleSpecifier(ref int i, string formatName, string message, string fmt, StackFrame? callerFrame)
        {
            char specifier = fmt[i + 1];

            switch (specifier)
            {
                // === SEMANTIC COLOUR FLAGS ===
                case 'C':
                    if (FormatColours.TryGetValue(formatName, out string? colour)) // Marked string? as nullable
                    {
                        Console.Write(colour);
                    }
                    return i + 2;

                case 'G':
                    Console.Write(Colour.GREY);
                    return i + 2;

                case 'c':
                    Console.Write(Colour.RESET);
                    return i + 2;

                // === DYNAMIC PADDING ===
                case 'S':
                    if (formatName.Length < _maxNameLength)
                    {
                        int paddingNeeded = _maxNameLength - formatName.Length;
                        Console.Write(new string(' ', paddingNeeded));
                    }
                    return i + 2;

                // === METADATA FLAGS ===
                case 'T':
                    PrintCurrentTime();
                    return i + 2;

                case 'D':
                    PrintCurrentDate();
                    return i + 2;

                case 'Z':
                    PrintCurrentTimezone();
                    return i + 2;

                case 'm':
                    if (i + 2 < fmt.Length && fmt[i + 2] == 's')
                    {
                        PrintCurrentMilliseconds();
                        return i + 3;
                    }
                    else
                    {
                        Console.Write(fmt[i]);
                        return i + 1;
                    }

                case 't':
                    Console.Write(Thread.CurrentThread.ManagedThreadId);
                    return i + 2;

                case 'N':
                    Console.Write(formatName);
                    return i + 2;

                case 'M':
                    Console.Write(message);
                    return i + 2;

                case '%':
                    Console.Write('%');
                    return i + 2;

                // === DYNAMIC SOURCE LOCATION RESOLUTION ===
                case 'F':
                    Console.Write(callerFrame?.GetFileName() ?? "UnknownFile.cs");
                    return i + 2;

                case 'L':
                    Console.Write(callerFrame?.GetFileLineNumber().ToString() ?? "0");
                    return i + 2;

                case 'f':
                    Console.Write(callerFrame?.GetMethod()?.Name ?? "unknownMethod");
                    return i + 2;

                default:
                    Console.Write(fmt[i]);
                    return i + 1;
            }
        }

        public void AddFormat(string name, string formatString, string levelColour)
        {
            Formats[name] = formatString; // Clean assignment syntax instead of .put()
            FormatColours[name] = levelColour;
            _maxNameLength = Math.Max(_maxNameLength, name.Length);
        }

        // FIX: Removed 'static' here so an instance method calls an instance method correctly
        public void AddFormat(string name, string formatString)
        {
            AddFormat(name, formatString, Colour.WHITE);
        }

        public void ChangeDateFormat(string format)
        {
            if (format == "au" || format == "us")
            {
                _timeFormat = format; // Cleaned broken code fragment logic
            }
        }

        // Single-pass string loop macro layout parser
        public void Log(string formatName, string message)
        {
            if (!Formats.TryGetValue(formatName, out string? fmt)) // Marked string? as nullable
            {
                Console.WriteLine("[UNREGISTERED] " + message);
                return;
            }

            // WALKING THE STACK: Added ? to safely handle null frames
            StackTrace stackTrace = new StackTrace(true);
            StackFrame? callerFrame = stackTrace.FrameCount > 1 ? stackTrace.GetFrame(1) : null;

            int i = 0;
            while (i < fmt.Length)
            {
                if (fmt[i] == '%' && i + 1 < fmt.Length)
                {
                    i = HandleSpecifier(ref i, formatName, message, fmt, callerFrame);
                }
                else
                {
                    Console.Write(fmt[i]);
                    i++;
                }
            }

            Console.Write(Colour.RESET + "\n");
        }
    }
}
