// SPDX-License-Identifier: MIT
// Copyright (c) 2027 Neo Zetterberg
// See LICENSE.txt in the project root for full license text.

#ifndef CALCULATOR_TEXT_UTILS_HPP
#define CALCULATOR_TEXT_UTILS_HPP

#include <string>
#include <vector>

namespace Calculator
{
    std::string trim(const std::string& s);
    std::string strip_quotes(const std::string& text);

    // Splits at commas that are not inside parentheses. Empty pieces are kept
    // so that "1,,2" is reported instead of silently becoming two values.
    std::vector<std::string> split_commas(const std::string& s);

    bool is_valid_identifier(const std::string& name);
    std::string format(double value);
}

#endif /* CALCULATOR_TEXT_UTILS_HPP */
