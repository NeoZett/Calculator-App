// SPDX-License-Identifier: MIT
// Copyright (c) 2027 Neo Zetterberg
// See LICENSE.txt in the project root for full license text.

#ifndef CALCULATOR_COMMANDS_HPP
#define CALCULATOR_COMMANDS_HPP

#include <calculus/mathparser.hpp>

#include <cstddef>
#include <istream>
#include <string>

namespace Calculator
{
    void handle_assignment(const std::string& line, std::size_t eq_pos,
                           MathParser::LookupTable& lookup);

    // "int x^2, x, 0 -> 1" is shorthand for "int(x^2, x, 0, 1)".
    // Returns false if the line is not in command form.
    bool handle_calculus_command(const std::string& line, MathParser::LookupTable& lookup);

    void handle_fraction_command(const std::string& expr, MathParser::LookupTable& lookup);
    void handle_stats_command(const std::string& args, MathParser::LookupTable& lookup);
    void handle_regress_command(std::istream& in, MathParser::LookupTable& lookup,
                                bool interactive);
    void handle_solve_command(std::istream& in, MathParser::LookupTable& lookup,
                              bool interactive);
}

#endif /* CALCULATOR_COMMANDS_HPP */
