// SPDX-License-Identifier: MIT
// Copyright (c) 2027 Neo Zetterberg
// See LICENSE.txt in the project root for full license text.

#ifndef CALCULATOR_LINEAR_SOLVER_HPP
#define CALCULATOR_LINEAR_SOLVER_HPP

#include <calculus/mathparser.hpp>

#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace Calculator
{
    struct Linear
    {
        std::map<std::string, double> coeffs;
        double constant = 0.0;

        void add(const Linear& other, double sign);
        void scale(double factor);
    };

    // Walks the expression tree and collects "a*x + b*y + c". Any name that is
    // not a built-in constant is an unknown.
    Linear to_linear(const math_program_t& program, std::size_t index,
                     MathParser::LookupTable& constants);

    // Returns "lhs - rhs" of an equation.
    Linear parse_equation(const std::string& line, MathParser::LookupTable& constants);

    std::map<std::string, double> solve_linear_system(const std::vector<Linear>& equations);
}

#endif /* CALCULATOR_LINEAR_SOLVER_HPP */
