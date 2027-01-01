// SPDX-License-Identifier: MIT
// Copyright (c) 2027 Neo Zetterberg
// See LICENSE.txt in the project root for full license text.

#include "TextUtils.hpp"

#include <algorithm>
#include <cctype>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace Calculator
{
    std::string trim(const std::string& s)
    {
        const auto is_space = [](unsigned char ch) { return std::isspace(ch) != 0; };
        const auto first = std::find_if_not(s.begin(), s.end(), is_space);
        if (first == s.end())
            return {};

        const auto last = std::find_if_not(s.rbegin(), s.rend(), is_space).base();
        return { first, last };
    }

    std::string strip_quotes(const std::string& text)
    {
        const std::string s = trim(text);
        if (s.size() >= 2 && s.front() == s.back() && (s.front() == '"' || s.front() == '\''))
            return s.substr(1, s.size() - 2);
        return s;
    }

    std::vector<std::string> split_commas(const std::string& s)
    {
        std::vector<std::string> parts;
        if (trim(s).empty())
            return parts;

        int depth = 0;
        std::size_t start = 0;

        for (std::size_t i = 0; i <= s.size(); ++i)
        {
            if (i == s.size() || (s[i] == ',' && depth == 0))
            {
                const std::string piece = trim(s.substr(start, i - start));
                if (piece.empty())
                    throw std::invalid_argument("empty item in comma-separated list");
                parts.push_back(piece);
                start = i + 1;
            }
            else if (s[i] == '(')
                ++depth;
            else if (s[i] == ')')
                --depth;
        }

        return parts;
    }

    bool is_valid_identifier(const std::string& name)
    {
        if (name.empty())
            return false;

        const unsigned char first = static_cast<unsigned char>(name[0]);
        if (!std::isalpha(first) && first != '_')
            return false;

        return std::all_of(name.begin() + 1, name.end(), [](unsigned char ch) {
            return std::isalnum(ch) || ch == '_';
        });
    }

    std::string format(double value)
    {
        if (value == 0.0)
            value = 0.0; // turns -0 into 0

        std::ostringstream out;
        out << std::setprecision(10) << value;
        return out.str();
    }
}
