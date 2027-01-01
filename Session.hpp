// SPDX-License-Identifier: MIT
// Copyright (c) 2027 Neo Zetterberg
// See LICENSE.txt in the project root for full license text.

#ifndef CALCULATOR_SESSION_HPP
#define CALCULATOR_SESSION_HPP

#include <calculus/mathparser.hpp>

#include <istream>
#include <string>

namespace Calculator
{
    void print_banner();
    void print_help();

    // Returns false when a quit/exit command is encountered.
    bool execute_command(const std::string& raw_line, std::istream& in,
                         MathParser::LookupTable& lookup, bool interactive, int depth = 0);

    int run(MathParser::LookupTable& lookup);
    int run();
}

#endif /* CALCULATOR_SESSION_HPP */
