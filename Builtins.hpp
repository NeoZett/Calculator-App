// SPDX-License-Identifier: MIT
// Copyright (c) 2027 Neo Zetterberg
// See LICENSE.txt in the project root for full license text.

#ifndef CALCULATOR_BUILTINS_HPP
#define CALCULATOR_BUILTINS_HPP

#include <calculus/mathparser.hpp>

namespace Calculator
{
    void register_builtins(MathParser::LookupTable& lookup);
}

#endif /* CALCULATOR_BUILTINS_HPP */
