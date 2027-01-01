// SPDX-License-Identifier: MIT
// Copyright (c) 2027 Neo Zetterberg
// See LICENSE.txt in the project root for full license text.

#include "FileRunner.hpp"
#include "TextUtils.hpp"

#include <calculus/mathlexer.hpp>

#include <fstream>
#include <iostream>
#include <stdexcept>

namespace Calculator
{
    void run_file_expression(const std::string& path, MathParser::LookupTable& lookup)
    {
        MathLexer::Reader::FileReader file;
        if (file.open(path) != MATH_STATUS_OK)
            throw std::runtime_error("could not open file: " + path);

        MathParser::Parser parser(file.get_reader(), lookup);
        if (parser.run() != MATH_STATUS_OK)
            throw std::runtime_error(parser.error());

        std::cout << "  -> " << format(parser.result()) << '\n';
    }

    bool run_file_script(const std::string& path, MathParser::LookupTable& lookup,
                         int depth, const CommandExecutor& executor)
    {
        if (depth >= max_script_depth)
            throw std::runtime_error("scripts are nested too deeply");

        std::ifstream script(path);
        if (!script.is_open())
            throw std::runtime_error("could not open script: " + path);

        std::cout << "  --- Running script: " << path << " ---\n";

        bool keep_going = true;
        std::string line;
        for (int line_no = 1; keep_going && std::getline(script, line); ++line_no)
        {
            if (line_no == 1 && line.rfind("\xEF\xBB\xBF", 0) == 0)
                line.erase(0, 3); // UTF-8 byte order mark

            const std::string cmd = trim(line);
            if (cmd.empty() || cmd.front() == '#')
                continue;

            std::cout << "  [" << line_no << "] > " << cmd << '\n';
            try
            {
                keep_going = executor(cmd, script, lookup, false, depth + 1);
            }
            catch (const std::exception& ex)
            {
                std::cout << "  ! Error (line " << line_no << "): " << ex.what() << '\n';
            }
        }

        std::cout << "  --- Finished script ---\n";
        return keep_going;
    }

    bool handle_file_command(std::istream& in, MathParser::LookupTable& lookup,
                             bool interactive, int depth, const CommandExecutor& executor)
    {
        std::string path;
        std::string choice;

        if (interactive)
            std::cout << "  Path: ";
        if (!std::getline(in, path))
            return true;

        path = strip_quotes(path);
        if (path.empty())
            throw std::invalid_argument("file path cannot be empty");

        if (interactive)
        {
            std::cout << "  Mode:\n"
                << "    [1] Single expression (uses FileReader)\n"
                << "    [2] Command script    (runs each line as a CLI command)\n"
                << "  Choice [1/2]: ";
        }
        if (!std::getline(in, choice))
            return true;

        choice = trim(choice);
        if (choice == "1" || choice == "e" || choice == "expr")
        {
            run_file_expression(path, lookup);
            return true;
        }
        if (choice == "2" || choice == "c" || choice == "cmd" || choice == "script")
            return run_file_script(path, lookup, depth, executor);

        throw std::invalid_argument("invalid mode choice (expected 1 or 2)");
    }
}
