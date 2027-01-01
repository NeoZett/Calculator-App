// SPDX-License-Identifier: MIT
// Copyright (c) 2027 Neo Zetterberg
// See LICENSE.txt in the project root for full license text.

#ifndef CALCULATOR_FILE_RUNNER_HPP
#define CALCULATOR_FILE_RUNNER_HPP

#include <calculus/mathparser.hpp>

#include <functional>
#include <istream>
#include <string>

namespace Calculator
{
    constexpr int max_script_depth = 8;

    using CommandExecutor = std::function<bool(const std::string& line, std::istream& in,
                                                 MathParser::LookupTable& lookup,
                                                 bool interactive, int depth)>;

    void run_file_expression(const std::string& path, MathParser::LookupTable& lookup);

    // Returns false if the script asked to quit.
    bool run_file_script(const std::string& path, MathParser::LookupTable& lookup,
                         int depth, const CommandExecutor& executor);

    // Path and mode are read from `in`, so a script can include another script.
    bool handle_file_command(std::istream& in, MathParser::LookupTable& lookup,
                             bool interactive, int depth, const CommandExecutor& executor);
}

#endif /* CALCULATOR_FILE_RUNNER_HPP */
