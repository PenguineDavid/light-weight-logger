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
 * along with this library.  If not, see <https://gnu.org>.
 */

using System;
using System.IO;
using System.Runtime.CompilerServices;
using System.Collections.Generic;
using System.Diagnostics;
using System.Threading;
using System.Linq; // Required for timezone character filtering

namespace include
{
    public class Logger
    {
        private enum TokenType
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
        }
        
        private record LogToken(TokenType Type, string Value = ""); // Value used for literal tokens to store the actual text

        private TextWriter _outputStream = Console.Out;
        private readonly object _outputLock = new();

        private string _timeFormat = "au";

        private readonly Dictionary<string, List<LogToken>> Formats = new(); // Dictionary holding the log tokens for a format(key)
        private readonly Dictionary<string, string> FormatColours = new();

        private int _maxNameLength = 0;

        // ==============
        // Helper methods
        // ==============

        private void PrintCurrentTime()
        {
            DateTimeOffset now = DateTimeOffset.Now;
            _outputStream.Write(now.ToString("HH:mm:ss"));
        }

        private void PrintCurrentDate()
        {
            DateTimeOffset now = DateTimeOffset.Now;
            if (_timeFormat == "au")
            {
                _outputStream.Write(now.ToString("dd/MM/yyyy"));
            }
            else
            {
                _outputStream.Write(now.ToString("MM/dd/yyyy"));
            }
        }

        private void PrintCurrentMilliseconds()
        {
            DateTimeOffset now = DateTimeOffset.Now;
            _outputStream.Write(now.ToString("fff")); // Gives exactly 3 digits of ms padding
        }

        private void PrintCurrentTimezone()
        {
            var tz = TimeZoneInfo.Local;
            
            if (OperatingSystem.IsWindows())
            {
                // On Windows, extract the capitals from the long name
                string name = "";
                if (tz.IsDaylightSavingTime(DateTime.Now))
                {
                    name = tz.DaylightName;
                }
                else
                {
                    name = tz.StandardName;
                }

                string abbreviation = new string(name.Where(char.IsUpper).ToArray());
                _outputStream.Write(abbreviation);
            }
            else
            {
                // On Linux, it naturally outputs the clean abbreviation directly
                _outputStream.Write(tz.StandardName);
            }
        }

        // =======================
        // public logger functions
        // =======================

        public void AddFormat(string name, string formatString, string levelColour = Colour.WHITE)
        {
            FormatColours[name] = levelColour;
            _maxNameLength = Math.Max(_maxNameLength, name.Length);

            var compiledTokens = new List<LogToken>();
            var literalBuffer = "";

            // Step through the format string character by character (ONCE at config time)
            for (int i = 0; i < formatString.Length; i++)
            {
                if (formatString[i] == '%' && i + 1 < formatString.Length)
                {
                    // Flush any normal text we collected up to this point
                    if (!string.IsNullOrEmpty(literalBuffer))
                    {
                        compiledTokens.Add(new LogToken(TokenType.Literal, literalBuffer));
                        literalBuffer = "";
                    }

                    char specifier = formatString[i + 1];
                    switch (specifier)
                    {
                        case 'C': compiledTokens.Add(new LogToken(TokenType.Colour)); i++; break;
                        case 'G': compiledTokens.Add(new LogToken(TokenType.GreyColour)); i++; break;
                        case 'c': compiledTokens.Add(new LogToken(TokenType.ResetColour)); i++; break;
                        case 'S': compiledTokens.Add(new LogToken(TokenType.Padding)); i++; break;
                        case 'T': compiledTokens.Add(new LogToken(TokenType.Time)); i++; break;
                        case 'D': compiledTokens.Add(new LogToken(TokenType.Date)); i++; break;
                        case 'Z': compiledTokens.Add(new LogToken(TokenType.Timezone)); i++; break;
                        case 't': compiledTokens.Add(new LogToken(TokenType.ThreadId)); i++; break;
                        case 'N': compiledTokens.Add(new LogToken(TokenType.LogLevelName)); i++; break;
                        case 'M': compiledTokens.Add(new LogToken(TokenType.Message)); i++; break;
                        case '%': compiledTokens.Add(new LogToken(TokenType.PercentSign)); i++; break;
                        case 'F': compiledTokens.Add(new LogToken(TokenType.SourceFile)); i++; break;
                        case 'L': compiledTokens.Add(new LogToken(TokenType.SourceLine)); i++; break;
                        case 'f': compiledTokens.Add(new LogToken(TokenType.SourceFunction)); i++; break;
                        case 'm':
                            if (i + 2 < formatString.Length && formatString[i + 2] == 's')
                            {
                                compiledTokens.Add(new LogToken(TokenType.Milliseconds));
                                i += 2; // Keep this one to jump past 'm' and 's'
                            }
                            else
                            {
                                literalBuffer += '%';
                            }
                            break;
                        default:
                            literalBuffer += formatString[i];
                            break;
                    }
                }
                else
                {
                    literalBuffer += formatString[i];
                }
            }

            // Don't forget to flush out any text hanging around at the very end
            if (!string.IsNullOrEmpty(literalBuffer))
            {
                compiledTokens.Add(new LogToken(TokenType.Literal, literalBuffer));
            }

            // Now store the high-speed tokens into your map instead of the raw string
            Formats[name] = compiledTokens;
        }

        public void SetOutputStream(TextWriter stream)
        {
            if (stream == null)
            {
                throw new ArgumentNullException(nameof(stream), "Output stream cannot be null.");
            }
            
            _outputStream = stream;
        }

        public void ChangeDateFormat(string format)
        {
            if (format == "au" || format == "us")
            {
                _timeFormat = format; 
            }
        }

        // Single-pass string loop macro layout parser
        public void Log(string formatName, string message, 
            [CallerFilePath] string filePath = "", 
            [CallerLineNumber] int lineNumber = 0, 
            [CallerMemberName] string memberName = "")
        {
            // Thread-safe check to verify the format is registered
            if (!Formats.TryGetValue(formatName, out var tokens))
            {
                _outputStream.WriteLine($"[UNREGISTERED] {message}");
                return;
            }

            // Optimized single lookup for level colours
            string levelColour = FormatColours.GetValueOrDefault(formatName, Colour.WHITE);
            DateTimeOffset now = DateTimeOffset.Now;

            // Secure the output stream against thread interleaving
            lock (_outputLock)
            {
                foreach (var token in tokens)
                {
                    switch (token.Type)
                    {
                        case TokenType.Literal: 
                            _outputStream.Write(token.Value); 
                            break;
                        case TokenType.Colour: 
                            _outputStream.Write(levelColour); 
                            break;
                        case TokenType.GreyColour: 
                            _outputStream.Write(Colour.GREY); 
                            break;
                        case TokenType.ResetColour: 
                            _outputStream.Write(Colour.RESET); 
                            break;
                        case TokenType.Padding:
                            if (formatName.Length < _maxNameLength)
                            {
                                _outputStream.Write(new string(' ', _maxNameLength - formatName.Length));
                            }
                            break;
                        case TokenType.Time: 
                            _outputStream.Write(now.ToString("HH:mm:ss"));
                            break;

                        case TokenType.Date:
                            if (_timeFormat == "au")
                            {
                                _outputStream.Write(now.ToString("dd/MM/yyyy"));
                            }
                            else
                            {
                                _outputStream.Write(now.ToString("MM/dd/yyyy"));
                            }
                            break;

                        case TokenType.Timezone:
                            PrintCurrentTimezone();
                            break;
                            
                        case TokenType.Milliseconds:
                            _outputStream.Write(now.ToString("fff"));
                            break;
                            
                        case TokenType.ThreadId:
                            _outputStream.Write(Environment.CurrentManagedThreadId);
                            break;
                            
                        case TokenType.LogLevelName:
                            _outputStream.Write(formatName);
                            break;
                            
                        case TokenType.Message:
                            _outputStream.Write(message);
                            break;
                            
                        case TokenType.PercentSign:
                            _outputStream.Write('%');
                            break;
                            
                            // to anyone who is going to say I should use ternary operators I'm going to stop you there - NO
                        case TokenType.SourceFile:
                            if (string.IsNullOrEmpty(filePath))
                            {
                                _outputStream.Write("UnknownFile");
                            }
                            else
                            {
                                _outputStream.Write(Path.GetFileName(filePath));
                            }
                            break;
                                
                        case TokenType.SourceLine:
                            if (lineNumber == 0)
                            {
                                _outputStream.Write("unknown_line");
                            }
                            else
                            {
                                _outputStream.Write(lineNumber.ToString());
                            }
                            break;

                        case TokenType.SourceFunction:
                            if (string.IsNullOrEmpty(memberName))
                            {
                                _outputStream.Write("unknown_method");
                            }
                            else
                            {
                                _outputStream.Write(memberName);
                            }
                            break;

                    }
                }

                // Safe trailing stream reset and line termination
                _outputStream.Write(Colour.RESET + "\n");
            }
        }
    }
}